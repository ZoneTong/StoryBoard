#include "ui/dialogs/ExportDialog.h"

#include "app/I18n.h"
#include "canvas/CanvasView.h"
#include "scene/CanvasScene.h"
#include "scene/SceneConstants.h"
#include "ui/icons/IconFactory.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDateTime>
#include <QDialogButtonBox>
#include <QDir>
#include <QDoubleSpinBox>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QMessageBox>
#include <QPushButton>
#include <QRegularExpression>
#include <QStandardPaths>
#include <QVBoxLayout>
#include <QtMath>

namespace {

// 进程内记住上一次导出弹窗的选择：只活在当前运行期间，退出程序即遗忘，不写配置文件。
struct ExportDialogSessionState {
    bool valid = false;
    int pageScopeIndex = 0;
    int scopeIndex = 0;
    qreal scale = 1.0;
    QString format = QStringLiteral("PNG");
    int layerModeIndex = 0;
    bool fitView = false;
    bool decoration = false;
    QString header;
    QString footer;
    bool pageNumbers = false;
};

ExportDialogSessionState g_exportDialogState;

} // namespace

ExportDialog::ExportDialog(CanvasScene* scene, const QString& startDirectory, QWidget* parent, CanvasView* view,
                           bool fitViewSize, const PageStyle& style)
    : QDialog(parent), m_scene(scene), m_view(view)
{
    setWindowTitle(tr("Export image"));
    setWindowIcon(QIcon(QStringLiteral(":/icons/app.png")));
    setModal(true);
    setMinimumWidth(580);

    auto* rootLayout = new QVBoxLayout(this);
    rootLayout->setContentsMargins(22, 20, 22, 18);
    rootLayout->setSpacing(14);

    auto* title = new QLabel(tr("Export the current canvas"), this);
    title->setObjectName(QStringLiteral("DialogTitle"));
    rootLayout->addWidget(title);

    auto* hint =
        new QLabel(tr("Render the canvas to an image, vector PDF or SVG. The background and items are included "
                      "(grid and selection outlines are not)."),
                   this);
    hint->setObjectName(QStringLiteral("DialogHint"));
    hint->setWordWrap(true);
    rootLayout->addWidget(hint);

    auto* group = new QGroupBox(tr("Output settings"), this);
    auto* form = new QFormLayout(group);
    form->setContentsMargins(16, 18, 16, 16);
    form->setSpacing(10);
    form->setLabelAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    m_form = form;

    // 导出页档位：只有传进多份画布时才露面，单标签窗口保持原来的「当前画布」口径。
    m_pageScopeCombo = new QComboBox(group);
    m_pageScopeCombo->setObjectName(QStringLiteral("ExportPageScopeCombo"));
    m_pageScopeCombo->addItem(tr("Current canvas"), false);
    m_pageScopeCombo->addItem(tr("All open canvases"), true);
    form->addRow(tr("Export pages"), m_pageScopeCombo);
    form->setRowVisible(m_pageScopeCombo, false);

    m_scopeCombo = new QComboBox(group);
    m_scopeCombo->setObjectName(QStringLiteral("ExportScopeCombo"));
    m_scopeCombo->addItem(tr("Canvas area"));
    m_scopeCombo->addItem(tr("All items"));
    form->addRow(tr("Export area"), m_scopeCombo);

    m_scaleSpin = new QDoubleSpinBox(group);
    m_scaleSpin->setObjectName(QStringLiteral("ExportScaleSpin"));
    m_scaleSpin->setRange(0.25, 4.0);
    m_scaleSpin->setSingleStep(0.25);
    m_scaleSpin->setDecimals(2);
    m_scaleSpin->setValue(1.0);
    m_scaleSpin->setSuffix(QStringLiteral(" ×"));
    m_scaleSpin->setFixedHeight(30);
    form->addRow(tr("Output scale"), m_scaleSpin);

    m_formatCombo = new QComboBox(group);
    m_formatCombo->setObjectName(QStringLiteral("ExportFormatCombo"));
    m_formatCombo->addItem(tr("PNG image"), QStringLiteral("PNG"));
    m_formatCombo->addItem(tr("JPEG image"), QStringLiteral("JPEG"));
    m_formatCombo->addItem(tr("PDF document"), QStringLiteral("PDF"));
    m_formatCombo->addItem(tr("SVG vector image"), QStringLiteral("SVG"));
    form->addRow(tr("Output format"), m_formatCombo);

    m_layerModeCombo = new QComboBox(group);
    m_layerModeCombo->setObjectName(QStringLiteral("ExportLayerModeCombo"));
    m_layerModeCombo->addItem(tr("Merge visible layers (one image)"), false);
    m_layerModeCombo->addItem(tr("Each visible layer (one file per layer)"), true);
    form->addRow(tr("Export mode"), m_layerModeCombo);

    auto* fileRow = new QHBoxLayout();
    fileRow->setSpacing(8);
    m_pathEdit = new QLineEdit(group);
    m_pathEdit->setPlaceholderText(tr("Choose the export file path"));
    auto* browseButton = new QPushButton(tr("Browse…"), group);
    fileRow->addWidget(m_pathEdit, 1);
    fileRow->addWidget(browseButton);
    form->addRow(tr("Output file"), fileRow);
    m_pathLabel = qobject_cast<QLabel*>(form->labelForField(fileRow));
    if (m_pathLabel) {
        m_pathLabel->setObjectName(QStringLiteral("ExportPathLabel"));
    }

    // 输出尺寸与它的“自适应尺寸”勾选项同一行：勾上后范围与比例改由当前视图决定，
    // 输出像素正好等于全景视图在屏幕上的像素尺寸。
    auto* sizeRow = new QWidget(group);
    auto* sizeLayout = new QHBoxLayout(sizeRow);
    sizeLayout->setContentsMargins(0, 0, 0, 0);
    sizeLayout->setSpacing(10);
    m_sizeLabel = new QLabel(sizeRow);
    m_sizeLabel->setObjectName(QStringLiteral("DialogHint"));
    m_fitViewCheck = new QCheckBox(tr("Fit to content size"), sizeRow);
    m_fitViewCheck->setObjectName(QStringLiteral("ExportFitViewCheck"));
    m_fitViewCheck->setToolTip(tr("Match the output size to the bounding box of the visible items"));
    m_fitViewCheck->setChecked(m_view != nullptr && fitViewSize);
    // 没有视图（例如示例画布）时不给这个勾选项：那条路径没有选中/视图语境，按默认范围出图。
    m_fitViewCheck->setEnabled(m_view != nullptr);
    sizeLayout->addWidget(m_sizeLabel, 1);
    sizeLayout->addWidget(m_fitViewCheck);
    form->addRow(tr("Output size"), sizeRow);

    // 页眉页脚与页码：只影响出口排版，不改画布内容，因此放在同一张输出设置表里。
    m_decorationCheck = new QCheckBox(tr("Header and footer"), group);
    m_decorationCheck->setObjectName(QStringLiteral("ExportDecorationCheck"));
    m_decorationCheck->setChecked(style.Active());
    m_decorationCheck->setToolTip(tr("Adds a title band above and a footer band below every exported page"));
    form->addRow(tr("Page decoration"), m_decorationCheck);

    m_headerEdit = new QLineEdit(group);
    m_headerEdit->setObjectName(QStringLiteral("ExportHeaderEdit"));
    m_headerEdit->setPlaceholderText(tr("Header text (optional)"));
    m_headerEdit->setText(style.header);
    form->addRow(tr("Header"), m_headerEdit);

    m_footerEdit = new QLineEdit(group);
    m_footerEdit->setObjectName(QStringLiteral("ExportFooterEdit"));
    m_footerEdit->setPlaceholderText(tr("Footer text (optional)"));
    m_footerEdit->setText(style.footer);
    form->addRow(tr("Footer"), m_footerEdit);

    m_pageNumberCheck = new QCheckBox(tr("Show page numbers"), group);
    m_pageNumberCheck->setObjectName(QStringLiteral("ExportPageNumberCheck"));
    m_pageNumberCheck->setChecked(style.pageNumbers);
    form->addRow(tr("Page number"), m_pageNumberCheck);

    rootLayout->addWidget(group);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    buttons->button(QDialogButtonBox::Ok)->setText(tr("Export"));
    buttons->button(QDialogButtonBox::Ok)->setIcon(IconFactory::Make(IconId::EXPORT, QColor(255, 255, 255), 18));
    buttons->button(QDialogButtonBox::Cancel)->setText(tr("Cancel"));
    rootLayout->addWidget(buttons);

    QString directory = startDirectory;
    if (directory.isEmpty()) {
        directory = QStandardPaths::writableLocation(QStandardPaths::PicturesLocation);
    }
    if (directory.isEmpty()) {
        directory = QDir::homePath();
    }
    QDir().mkpath(directory);

    const QString fileName = QStringLiteral("StoryBoard_%1.png")
                                 .arg(QDateTime::currentDateTime().toString(QStringLiteral("yyyyMMdd_HHmmss")));
    m_pathEdit->setText(QDir(directory).filePath(fileName));
    m_pathEdit->setCursorPosition(0);
    m_pathEdit->setToolTip(m_pathEdit->text());

    connect(m_pageScopeCombo, &QComboBox::currentIndexChanged, this, [this]() { ApplyPageScopeState(); });
    connect(m_scopeCombo, &QComboBox::currentIndexChanged, this, [this]() { UpdateEstimatedSize(); });
    connect(m_layerModeCombo, &QComboBox::currentIndexChanged, this, [this]() {
        UpdatePathRowLabel();
        UpdateEstimatedSize();
        ApplyDecorationState();
    });
    connect(m_scaleSpin, &QDoubleSpinBox::valueChanged, this, [this]() { UpdateEstimatedSize(); });
    connect(m_fitViewCheck, &QCheckBox::toggled, this, [this](bool) { ApplyFitViewState(); });
    connect(m_decorationCheck, &QCheckBox::toggled, this, [this](bool) { ApplyDecorationState(); });
    connect(m_formatCombo, &QComboBox::currentIndexChanged, this, [this]() {
        UpdatePathExtension();
        UpdatePathRowLabel();
        UpdateEstimatedSize();
    });
    connect(browseButton, &QPushButton::clicked, this, &ExportDialog::BrowseForFile);
    connect(buttons, &QDialogButtonBox::accepted, this, &ExportDialog::ValidateAndAccept);
    connect(buttons, &QDialogButtonBox::rejected, this, &QDialog::reject);
    // 不论确认还是取消，关闭时都把当前选择记进进程内缓存，下次打开原样带回。
    connect(this, &QDialog::finished, this, [this](int) { RememberOptions(); });

    ApplyRememberedOptions();
    ApplyFitViewState();
    ApplyDecorationState();
}

void ExportDialog::SetPageSources(const QList<CanvasScene*>& scenes, const QStringList& names)
{
    m_batchScenes = scenes;
    m_batchNames = names;
    if (m_batchScenes.size() > 1) {
        m_pageScopeCombo->setItemText(1, tr("All open canvases (%1)").arg(m_batchScenes.size()));
        m_form->setRowVisible(m_pageScopeCombo, true);
    } else {
        m_form->setRowVisible(m_pageScopeCombo, false);
        m_pageScopeCombo->setCurrentIndex(0);
    }
    ApplyPageScopeState();
}

void ExportDialog::ApplyRememberedOptions()
{
    if (!g_exportDialogState.valid) {
        return;
    }
    m_pageScopeCombo->setCurrentIndex(g_exportDialogState.pageScopeIndex);
    m_scopeCombo->setCurrentIndex(g_exportDialogState.scopeIndex);
    m_scaleSpin->setValue(g_exportDialogState.scale);
    const int formatIndex = m_formatCombo->findData(g_exportDialogState.format);
    if (formatIndex >= 0) {
        m_formatCombo->setCurrentIndex(formatIndex);
    }
    m_layerModeCombo->setCurrentIndex(g_exportDialogState.layerModeIndex);
    if (m_fitViewCheck->isEnabled()) {
        m_fitViewCheck->setChecked(g_exportDialogState.fitView);
    }
    m_decorationCheck->setChecked(g_exportDialogState.decoration);
    m_headerEdit->setText(g_exportDialogState.header);
    m_footerEdit->setText(g_exportDialogState.footer);
    m_pageNumberCheck->setChecked(g_exportDialogState.pageNumbers);
}

void ExportDialog::RememberOptions()
{
    g_exportDialogState.valid = true;
    // 只在当前弹窗真的允许改这项时更新；被批量 / 无视图 / 逐图层临时禁用的控件不覆盖上次选择。
    if (m_batchScenes.size() > 1) {
        g_exportDialogState.pageScopeIndex = m_pageScopeCombo->currentIndex();
    }
    g_exportDialogState.scopeIndex = m_scopeCombo->currentIndex();
    g_exportDialogState.scale = m_scaleSpin->value();
    g_exportDialogState.format = SelectedFormat();
    if (m_layerModeCombo->isEnabled()) {
        g_exportDialogState.layerModeIndex = m_layerModeCombo->currentIndex();
    }
    if (m_fitViewCheck->isEnabled()) {
        g_exportDialogState.fitView = FitViewSelected();
    }
    if (m_decorationCheck->isEnabled()) {
        g_exportDialogState.decoration = DecorationSelected();
        g_exportDialogState.header = m_headerEdit->text();
        g_exportDialogState.footer = m_footerEdit->text();
        g_exportDialogState.pageNumbers = m_pageNumberCheck->isChecked();
    }
}

void ExportDialog::ClearRememberedOptions()
{
    g_exportDialogState = ExportDialogSessionState();
}

bool ExportDialog::BatchExportSelected() const
{
    return m_pageScopeCombo && m_pageScopeCombo->currentData().toBool() && m_batchScenes.size() > 1;
}

int ExportDialog::BatchPageCount() const
{
    return BatchExportSelected() ? static_cast<int>(m_batchScenes.size()) : 0;
}

void ExportDialog::ApplyPageScopeState()
{
    const bool batch = BatchExportSelected();
    // 批量导出按画布分页，逐图层拆分的口径对不上，切过去时先回到合并模式并禁用。
    if (batch) {
        m_layerModeCombo->setCurrentIndex(0);
    }
    m_layerModeCombo->setEnabled(!batch);
    UpdatePathRowLabel();
    UpdateEstimatedSize();
}

void ExportDialog::UpdatePathRowLabel()
{
    if (!m_pathLabel) {
        return;
    }
    // 标签列宽度不能随格式 / 页数变化：长限定语只放在悬浮提示里，标签本身始终用短文本。
    m_pathLabel->setText(tr("Output file"));
    m_pathLabel->setToolTip(QString());
    if (BatchExportSelected()) {
        if (SelectedFormat() == QStringLiteral("PDF")) {
            m_pathEdit->setToolTip(tr("All pages are merged into one PDF document"));
        } else {
            m_pathLabel->setToolTip(tr("Output file (base name for each page)"));
            m_pathEdit->setToolTip(tr("Each page gets its own file, numbered from _01"));
        }
        return;
    }
    m_pathEdit->setToolTip(SeparateLayersSelected() ? tr("Base path: each visible layer gets its own file")
                                                    : m_pathEdit->text());
}

QRectF ExportDialog::PageArea(const CanvasScene* scene) const
{
    if (!scene) {
        return QRectF();
    }
    if (FitViewSelected()) {
        // 自适应尺寸取本页可见图元并集的最小包围框，外留 2px 余量，空画布回退到画布矩形。
        const QRectF content = scene->ContentRect();
        if (content.isEmpty()) {
            return scene->CanvasRect();
        }
        const qreal pad = scene_constants::EXPORT_FIT_PADDING;
        return content.adjusted(-pad, -pad, pad, pad);
    }
    if (m_scopeCombo->currentIndex() == 1) {
        QRectF content = scene->ContentRect();
        if (content.isEmpty()) {
            content = scene->CanvasRect();
        }
        return content.adjusted(-24.0, -24.0, 24.0, 24.0);
    }
    return scene->CanvasRect();
}

QStringList ExportDialog::BatchOutputPaths() const
{
    const QString basePath = m_pathEdit->text().trimmed();
    const int count = BatchPageCount();
    if (basePath.isEmpty() || count <= 0) {
        return QStringList();
    }
    // PDF 是单文档多页，图片则一页一个文件，文件名在基础名后加两位以上序号。
    if (SelectedFormat() == QStringLiteral("PDF")) {
        return QStringList{basePath};
    }

    const QFileInfo baseInfo(basePath);
    const QString baseName =
        baseInfo.completeBaseName().isEmpty() ? QStringLiteral("StoryBoard") : baseInfo.completeBaseName();
    const QString suffix = FormatSuffix(SelectedFormat());
    const QDir directory(baseInfo.absolutePath());
    const int width = qMax(2, static_cast<int>(QString::number(count).size()));

    QStringList paths;
    for (int i = 0; i < count; ++i) {
        const QString number = QString::number(i + 1).rightJustified(width, QLatin1Char('0'));
        // 序号在前保证按文件名排序就是页面顺序，画布名在后便于接收方认出每页。
        const QString name = m_batchNames.value(i).trimmed();
        const QString pageName = name.isEmpty() ? QString() : QStringLiteral("_") + SafeFileComponent(name, QString());
        paths.append(directory.filePath(QStringLiteral("%1_%2%3.%4").arg(baseName, number, pageName, suffix)));
    }
    return paths;
}

void ExportDialog::ApplyFitViewState()
{
    // 勾上后范围与比例都由画布内容接管，这两个控件留在原位但不再起作用。
    const bool fitView = FitViewSelected();
    m_scopeCombo->setEnabled(!fitView);
    m_scaleSpin->setEnabled(!fitView);
    UpdateEstimatedSize();
}

QRectF ExportDialog::SelectedArea() const
{
    if (m_scopeCombo->currentIndex() == 1) {
        QRectF content = m_scene->ContentRect();
        if (content.isEmpty()) {
            content = m_scene->CanvasRect();
        }
        return content.adjusted(-24.0, -24.0, 24.0, 24.0);
    }
    return m_scene->CanvasRect();
}

bool ExportDialog::FitViewSelected() const
{
    return m_view != nullptr && m_fitViewCheck && m_fitViewCheck->isChecked();
}

QRectF ExportDialog::ExportArea() const
{
    if (!FitViewSelected()) {
        return SelectedArea();
    }
    // 自适应尺寸取图层上可见图元并集的最小包围框，外留 2px 余量（贴边会被抗锯齿削掉一丝），
    // 空画布才回退到画布矩形。
    if (!m_scene) {
        return QRectF();
    }
    const QRectF content = m_scene->ContentRect();
    if (content.isEmpty()) {
        return m_scene->CanvasRect();
    }
    const qreal pad = scene_constants::EXPORT_FIT_PADDING;
    return content.adjusted(-pad, -pad, pad, pad);
}

qreal ExportDialog::ExportScale() const
{
    // 包围框按场景单位取，比例固定 1：输出像素数就等于包围框的宽高。
    return FitViewSelected() ? 1.0 : m_scaleSpin->value();
}

QString ExportDialog::SelectedFormat() const
{
    return m_formatCombo->currentData().toString();
}

QString ExportDialog::FileFilter() const
{
    const QString format = SelectedFormat();
    if (format == QStringLiteral("JPEG")) {
        return tr("JPEG images (*.jpg *.jpeg)");
    }
    if (format == QStringLiteral("PDF")) {
        return tr("PDF documents (*.pdf)");
    }
    if (format == QStringLiteral("SVG")) {
        return tr("SVG images (*.svg)");
    }
    return tr("PNG images (*.png)");
}

bool ExportDialog::SeparateLayersSelected() const
{
    return m_layerModeCombo && m_layerModeCombo->currentData().toBool();
}

QString ExportDialog::FormatSuffix(const QString& format)
{
    return format == QStringLiteral("JPEG") ? QStringLiteral("jpg") : format.toLower();
}

QString ExportDialog::LayerFileComponent(const QString& name, int layerId)
{
    return SafeFileComponent(name, QStringLiteral("Layer%1").arg(layerId));
}

QString ExportDialog::SafeFileComponent(const QString& name, const QString& fallback)
{
    QString clean = name.trimmed();
    clean.replace(QRegularExpression(QStringLiteral("[<>:\"/\\\\|?*\\x00-\\x1F]")), QStringLiteral("_"));
    clean = clean.simplified();
    while (!clean.isEmpty() && (clean.endsWith(QLatin1Char('.')) || clean.endsWith(QLatin1Char(' ')))) {
        clean.chop(1);
    }
    clean = clean.left(40);
    return clean.isEmpty() ? fallback : clean;
}

QStringList ExportDialog::OutputFilePaths() const
{
    const QString basePath = m_pathEdit->text().trimmed();
    if (basePath.isEmpty()) {
        return QStringList();
    }

    if (!SeparateLayersSelected()) {
        return QStringList{basePath};
    }

    QStringList paths;
    if (!m_scene) {
        return paths;
    }

    const QFileInfo baseInfo(basePath);
    const QString baseName =
        baseInfo.completeBaseName().isEmpty() ? QStringLiteral("StoryBoard") : baseInfo.completeBaseName();
    const QString suffix = FormatSuffix(SelectedFormat());
    const QDir directory(baseInfo.absolutePath());

    for (const CanvasLayer& layer : m_scene->Layers()) {
        if (!layer.visible) {
            continue;
        }
        paths.append(directory.filePath(QStringLiteral("%1_L%2_%3.%4")
                                            .arg(baseName)
                                            .arg(layer.id)
                                            .arg(LayerFileComponent(layer.name, layer.id), suffix)));
    }
    return paths;
}

QStringList ExportDialog::TargetPaths() const
{
    if (BatchExportSelected()) {
        return BatchOutputPaths();
    }
    if (SeparateLayersSelected()) {
        return OutputFilePaths();
    }
    const QString basePath = m_pathEdit->text().trimmed();
    return basePath.isEmpty() ? QStringList() : QStringList{basePath};
}

ExportDialog::Options ExportDialog::options() const
{
    Options result;
    if (DecorationSelected()) {
        result.style.header = m_headerEdit->text();
        result.style.footer = m_footerEdit->text();
        result.style.pageNumbers = m_pageNumberCheck->isChecked();
    }
    result.area = ExportArea();
    result.scale = ExportScale();
    result.format = SelectedFormat();
    result.separateLayers = SeparateLayersSelected();
    result.fitViewSize = FitViewSelected();
    result.filePath = m_pathEdit->text().trimmed();
    result.filePaths = OutputFilePaths();
    if (result.separateLayers && m_scene) {
        for (const CanvasLayer& layer : m_scene->Layers()) {
            if (layer.visible) {
                result.layerIds.append(layer.id);
            }
        }
    }

    // 批量导出：每页的路径、范围与比例在这里定死，调用方只按顺序渲染落盘。
    result.allCanvases = BatchExportSelected();
    if (result.allCanvases) {
        const QStringList pagePaths = BatchOutputPaths();
        const bool singleDocument = result.format == QStringLiteral("PDF");
        for (int i = 0; i < BatchPageCount(); ++i) {
            Page page;
            page.scene = m_batchScenes.at(i);
            page.name = m_batchNames.value(i);
            page.area = PageArea(page.scene);
            page.scale = result.scale;
            page.path = singleDocument ? result.filePath : pagePaths.value(i);
            result.pages.append(page);
        }
    }
    return result;
}

bool ExportDialog::DecorationSelected() const
{
    return m_decorationCheck != nullptr && m_decorationCheck->isChecked();
}

void ExportDialog::ApplyDecorationState()
{
    // 逐图层导出的每张是独立插图，不算页：整块装饰停用，避免勾了却看不到效果。
    const bool available = !SeparateLayersSelected();
    m_decorationCheck->setEnabled(available);
    if (QLabel* label = qobject_cast<QLabel*>(m_form->labelForField(m_decorationCheck))) {
        label->setEnabled(available);
    }
    const bool enabled = available && DecorationSelected();
    for (QLineEdit* edit : {m_headerEdit, m_footerEdit}) {
        edit->setEnabled(enabled);
        if (QLabel* label = qobject_cast<QLabel*>(m_form->labelForField(edit))) {
            label->setEnabled(enabled);
        }
    }
    m_pageNumberCheck->setEnabled(enabled);
    if (QLabel* label = qobject_cast<QLabel*>(m_form->labelForField(m_pageNumberCheck))) {
        label->setEnabled(enabled);
    }
}

void ExportDialog::UpdateEstimatedSize()
{
    if (BatchExportSelected()) {
        // 各页尺寸可能不同：给出页数，像素数取最大那页，便于判断会不会超限。
        constexpr int MAX_SIDE = 12000;
        int maxWidth = 1;
        int maxHeight = 1;
        for (const CanvasScene* scene : m_batchScenes) {
            const QRectF pageArea = PageArea(scene);
            const qreal pageScale = ExportScale();
            int width = qMax(1, qCeil(pageArea.width() * pageScale));
            int height = qMax(1, qCeil(pageArea.height() * pageScale));
            if (width > MAX_SIDE || height > MAX_SIDE) {
                const qreal factor = qMin(static_cast<qreal>(MAX_SIDE) / width, static_cast<qreal>(MAX_SIDE) / height);
                width = qMax(1, qCeil(width * factor));
                height = qMax(1, qCeil(height * factor));
            }
            maxWidth = qMax(maxWidth, width);
            maxHeight = qMax(maxHeight, height);
        }
        m_sizeLabel->setText(tr("%1 pages · up to %2 × %3 px").arg(BatchPageCount()).arg(maxWidth).arg(maxHeight));
        return;
    }

    if (FitViewSelected() && SeparateLayersSelected()) {
        // 逐层 + 自适应：每张图尺寸不同，这里不给单一像素数，只说明口径。
        QString perLayer = tr("Fit to each layer size");
        int count = 0;
        if (m_scene) {
            for (const CanvasLayer& layer : m_scene->Layers()) {
                if (layer.visible) {
                    ++count;
                }
            }
        }
        m_sizeLabel->setText(perLayer + tr(" · %1 files").arg(count));
        return;
    }
    const QRectF area = ExportArea();
    const qreal scale = ExportScale();
    int width = qMax(1, qCeil(area.width() * scale));
    int height = qMax(1, qCeil(area.height() * scale));
    constexpr int MAX_SIDE = 12000;
    if (width > MAX_SIDE || height > MAX_SIDE) {
        const qreal factor = qMin(static_cast<qreal>(MAX_SIDE) / width, static_cast<qreal>(MAX_SIDE) / height);
        width = qMax(1, qCeil(width * factor));
        height = qMax(1, qCeil(height * factor));
    }
    QString text = QStringLiteral("%1 × %2 px").arg(width).arg(height);
    if (SeparateLayersSelected()) {
        int count = 0;
        if (m_scene) {
            for (const CanvasLayer& layer : m_scene->Layers()) {
                if (layer.visible) {
                    ++count;
                }
            }
        }
        text += tr(" · %1 files").arg(count);
    }
    m_sizeLabel->setText(text);
}

void ExportDialog::UpdatePathExtension()
{
    const QString format = SelectedFormat();
    const QString suffix = format == QStringLiteral("JPEG") ? QStringLiteral("jpg") : format.toLower();

    QString path = m_pathEdit->text().trimmed();
    if (path.isEmpty()) {
        return;
    }

    const QFileInfo info(path);
    const QString currentSuffix = info.suffix().toLower();
    const bool imageSuffix = currentSuffix == QStringLiteral("png") || currentSuffix == QStringLiteral("jpg") ||
                             currentSuffix == QStringLiteral("jpeg") || currentSuffix == QStringLiteral("bmp") ||
                             currentSuffix == QStringLiteral("pdf") || currentSuffix == QStringLiteral("svg");
    if (!imageSuffix) {
        m_pathEdit->setText(path + QLatin1Char('.') + suffix);
        m_pathEdit->setCursorPosition(0);
        return;
    }

    if (currentSuffix != suffix && !(format == QStringLiteral("JPEG") && currentSuffix == QStringLiteral("jpeg"))) {
        path.chop(currentSuffix.size());
        m_pathEdit->setText(path + suffix);
        m_pathEdit->setCursorPosition(0);
    }
}

void ExportDialog::BrowseForFile()
{
    const QString current = m_pathEdit->text().trimmed();
    const QString directory = current.isEmpty() ? QString() : QFileInfo(current).absolutePath();
    QString path = QFileDialog::getSaveFileName(this, tr("Export image"), directory, FileFilter());
    if (path.isEmpty()) {
        return;
    }
    QFileInfo info(path);
    if (info.suffix().isEmpty()) {
        const QString suffix =
            SelectedFormat() == QStringLiteral("JPEG") ? QStringLiteral("jpg") : SelectedFormat().toLower();
        path += QLatin1Char('.') + suffix;
    }
    m_pathEdit->setText(path);
    m_pathEdit->setCursorPosition(0);
    m_pathEdit->setToolTip(path);
}

void ExportDialog::ValidateAndAccept()
{
    QString path = m_pathEdit->text().trimmed();
    if (path.isEmpty()) {
        QMessageBox::warning(this, tr("Export image"), tr("Choose an export path first."));
        return;
    }

    const QString expectedSuffix =
        SelectedFormat() == QStringLiteral("JPEG") ? QStringLiteral("jpg") : SelectedFormat().toLower();
    QFileInfo info(path);
    const QString currentSuffix = info.suffix().toLower();
    const bool suffixMatches = currentSuffix == expectedSuffix ||
                               (SelectedFormat() == QStringLiteral("JPEG") && currentSuffix == QStringLiteral("jpeg"));
    if (!suffixMatches) {
        if (currentSuffix.isEmpty()) {
            path += QLatin1Char('.') + expectedSuffix;
        } else {
            path.chop(currentSuffix.size());
            path += expectedSuffix;
        }
        m_pathEdit->setText(path);
        m_pathEdit->setCursorPosition(0);
        m_pathEdit->setToolTip(path);
        info = QFileInfo(path);
    }

    if (!QDir().mkpath(info.absolutePath())) {
        QMessageBox::warning(this, tr("Export image"),
                             tr("Could not create the output folder:\n%1").arg(info.absolutePath()));
        return;
    }

    if (SeparateLayersSelected() && OutputFilePaths().isEmpty()) {
        QMessageBox::warning(this, tr("Export image"), tr("No visible layers to export."));
        return;
    }

    const QStringList targets = TargetPaths();
    if (targets.isEmpty()) {
        QMessageBox::warning(this, tr("Export image"), tr("Choose an export path first."));
        return;
    }

    QStringList existing;
    for (const QString& outputPath : targets) {
        if (QFileInfo::exists(outputPath)) {
            existing.append(QDir::toNativeSeparators(outputPath));
        }
    }
    if (targets.size() == 1) {
        if (!existing.isEmpty()) {
            const QMessageBox::StandardButton answer = QMessageBox::question(
                this, tr("Overwrite file"), tr("The file already exists. Overwrite it?\n%1").arg(existing.constFirst()),
                QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
            if (answer != QMessageBox::Yes) {
                return;
            }
        }
    } else if (!existing.isEmpty()) {
        QStringList preview = existing.mid(0, 5);
        if (existing.size() > preview.size()) {
            preview.append(QStringLiteral("…"));
        }
        const QMessageBox::StandardButton answer = QMessageBox::question(
            this, tr("Overwrite files"),
            tr("Some output files already exist. Overwrite them?\n%1").arg(preview.join(QStringLiteral("\n"))),
            QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
        if (answer != QMessageBox::Yes) {
            return;
        }
    }

    accept();
}
