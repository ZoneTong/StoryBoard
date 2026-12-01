#include "app/Settings.h"
#include "canvas/CanvasView.h"
#include "io/ExportWriter.h"
#include "io/ImportExportController.h"
#include "items/shapes/ShapeAbstractItem.h"
#include "items/shapes/ShapeFactory.h"
#include "items/text/TextItem.h"
#include "scene/CanvasScene.h"
#include "selftest/core/SelfTestContext.h"
#include "selftest/core/SelftestEntries.h"
#include "ui/dialogs/ExportDialog.h"
#include "ui/mainwindow/MainWindow.h"

#include <QApplication>
#include <QByteArray>
#include <QCheckBox>
#include <QColor>
#include <QComboBox>
#include <QCoreApplication>
#include <QDir>
#include <QDoubleSpinBox>
#include <QFile>
#include <QFileInfo>
#include <QFont>
#include <QImage>
#include <QLabel>
#include <QLineEdit>
#include <QSizeF>
#include <QStringList>

namespace {

void AddRect(CanvasScene& scene, const QPointF& pos, const QSizeF& size, const QColor& color)
{
    auto* item = ShapeFactory::Create(ShapeType::RECTANGLE);
    item->SetStyle(color, color, 4.0);
    item->setPos(pos);
    item->SetContentSize(size);
    scene.AttachItem(item);
}

bool PathsFollowPageOrder(const QStringList& paths, const QStringList& nameHints)
{
    if (paths.size() != nameHints.size()) {
        return false;
    }
    for (int i = 0; i < paths.size(); ++i) {
        const QString file = QFileInfo(paths.at(i)).fileName();
        if (!file.contains(QStringLiteral("_%1").arg(i + 1, 2, 10, QLatin1Char('0'))) ||
            !file.contains(nameHints.at(i))) {
            return false;
        }
    }
    return true;
}

} // namespace

void selftest::RunBatchExportTests(Context& ctx)
{
    ExportDialog::ClearRememberedOptions();

    // 两页同尺寸画布，各自一张矩形；第二页用带分隔符的名字验证文件名清洗。
    CanvasScene firstScene;
    firstScene.ApplyCanvasSize(QSizeF(384.0, 256.0));
    AddRect(firstScene, QPointF(16.0, 16.0), QSizeF(64.0, 64.0), QColor(QStringLiteral("#DC2626")));
    // 引一段文字，验证矢量档里文字仍是文字（不是被压成位图）。
    QFont captionFont(QStringLiteral("Microsoft YaHei UI"));
    captionFont.setPointSize(18);
    auto* caption = new TextItem();
    caption->SetTextFormat(QStringLiteral("Cover title"), captionFont, QColor(QStringLiteral("#111827")));
    caption->setPos(QPointF(16.0, 150.0));
    firstScene.AddItemsWithUndo({caption}, QStringLiteral("Add text"));

    CanvasScene secondScene;
    secondScene.ApplyCanvasSize(QSizeF(384.0, 256.0));
    AddRect(secondScene, QPointF(200.0, 120.0), QSizeF(120.0, 80.0), QColor(QStringLiteral("#2563EB")));

    const QStringList pageNames = {QStringLiteral("Page one"), QStringLiteral("Page two/draft")};
    const QString exportDir = QDir(ctx.workDirectory).filePath(QStringLiteral("batch-export"));
    QDir().mkpath(exportDir);

    // 自适应尺寸只在有视图时开放，因此给第一页挂一个离屏视图，和主窗口的语境一致。
    CanvasView view(&firstScene);
    view.resize(900, 620);
    view.show();
    QApplication::processEvents();
    view.FitAll();

    ExportDialog dialog(&firstScene, exportDir, nullptr, &view);
    dialog.SetPageSources(QList<CanvasScene*>{&firstScene, &secondScene}, pageNames);
    auto* pageScope = dialog.findChild<QComboBox*>(QStringLiteral("ExportPageScopeCombo"));
    auto* layerMode = dialog.findChild<QComboBox*>(QStringLiteral("ExportLayerModeCombo"));
    ctx.Check(pageScope && pageScope->count() == 2 && pageScope->isVisibleTo(&dialog),
              QStringLiteral("With several canvases the export dialog offers the page option"),
              QStringLiteral("count=%1").arg(pageScope ? pageScope->count() : -1));

    // 默认仍按当前画布：批量字段不参与，路径与逐层口径保持旧行为。
    ExportDialog singleDialog(&firstScene, exportDir);
    ctx.Check(singleDialog.options().pages.isEmpty() && !singleDialog.options().allCanvases,
              QStringLiteral("A single canvas disables the batch export"));

    const ExportDialog::Options perCanvas = dialog.options();
    ctx.Check(!perCanvas.allCanvases && perCanvas.pages.isEmpty() && perCanvas.filePaths.size() == 1,
              QStringLiteral("The default scope stays the current canvas"));

    if (pageScope) {
        pageScope->setCurrentIndex(1);
    }
    const ExportDialog::Options batch = dialog.options();
    ctx.Check(batch.allCanvases && batch.pages.size() == 2,
              QStringLiteral("Choosing all canvases yields two pages in tab order"),
              QStringLiteral("pages=%1").arg(batch.pages.size()));
    ctx.Check(batch.pages.size() == 2 && batch.pages.at(0).scene == &firstScene &&
                  batch.pages.at(1).scene == &secondScene,
              QStringLiteral("Page order matches the tab order"));
    ctx.Check(layerMode && !layerMode->isEnabled(),
              QStringLiteral("Per-layer mode is disabled during the batch export"));
    ctx.Check(
        batch.pages.size() == 2 &&
            PathsFollowPageOrder(QStringList{batch.pages.at(0).path, batch.pages.at(1).path},
                                 QStringList{QStringLiteral("_01_Page one"), QStringLiteral("_02_Page two_draft")}),
        QStringLiteral("Image files are named by number plus canvas name, sanitised"),
        batch.pages.isEmpty() ? QString() : batch.pages.at(1).path);

    // 页面范围沿用单页口径：不勾自适应时取画布矩形。
    ctx.Check(batch.pages.size() == 2 && batch.pages.at(0).area == firstScene.CanvasRect() &&
                  batch.pages.at(0).scale == 1.0,
              QStringLiteral("Each page exports its own canvas bound"));

    // 渲染：每页只含本画布内容，颜色互不串页。
    const QImage firstImage =
        ExportWriter::RenderPage(batch.pages.at(0).scene, batch.pages.at(0).area, batch.pages.at(0).scale);
    const QImage secondImage =
        ExportWriter::RenderPage(batch.pages.at(1).scene, batch.pages.at(1).area, batch.pages.at(1).scale);
    ctx.Check(!firstImage.isNull() && !secondImage.isNull() && firstImage.size() == secondImage.size(),
              QStringLiteral("Both pages render independently at the same size"),
              QStringLiteral("%1x%2 / %3x%4")
                  .arg(firstImage.width())
                  .arg(firstImage.height())
                  .arg(secondImage.width())
                  .arg(secondImage.height()));
    ctx.Check(firstImage.pixelColor(48, 48) == QColor(QStringLiteral("#DC2626")) &&
                  secondImage.pixelColor(16, 16) != QColor(QStringLiteral("#DC2626")),
              QStringLiteral("Each canvas contributes its own content, no bleed"));

    // 落盘：图片序列一页一个文件，PDF 一个文档多页且比单页大。
    QString error;
    const bool sequenceOk =
        ExportWriter::WriteImage(batch.pages.at(0).path, firstImage, QStringLiteral("PNG"), &error) &&
        ExportWriter::WriteImage(batch.pages.at(1).path, secondImage, QStringLiteral("PNG"), &error);
    ctx.Check(sequenceOk && QFileInfo::exists(batch.pages.at(0).path) && QFileInfo::exists(batch.pages.at(1).path) &&
                  QFileInfo(batch.pages.at(0).path).size() > 0,
              QStringLiteral("The image series is written page by page"), error);

    // 矢量 PDF：一个文档多页，且页对象数与页数一致；矩形场景不该出现位图对象。
    const QString multiPdf = QDir(exportDir).filePath(QStringLiteral("bundle.pdf"));
    QList<ExportWriter::VectorPage> vectorPages;
    vectorPages.append(ExportWriter::VectorPage{&firstScene, batch.pages.at(0).area, 1.0, -1});
    vectorPages.append(ExportWriter::VectorPage{&secondScene, batch.pages.at(1).area, 1.0, -1});
    const bool multiOk =
        ExportWriter::WriteVectorPdf(multiPdf, vectorPages, QStringLiteral("StoryBoard Canvas"), &error);
    QByteArray pdfBytes;
    if (QFile file(multiPdf); file.open(QIODevice::ReadOnly)) {
        pdfBytes = file.readAll();
    }
    // "/Type /Pages" 也含 "/Type /Page" 前缀，所以页数 = 出现次数 - 1。
    const int pageObjects = pdfBytes.count("/Type /Page") - 1;
    ctx.Check(multiOk && pageObjects == 2, QStringLiteral("The multi-page vector PDF really has two pages"),
              QStringLiteral("pages=%1 size=%2").arg(pageObjects).arg(QFileInfo(multiPdf).size()));
    ctx.Check(pdfBytes.count("/Subtype /Image") == 0,
              QStringLiteral("A rectangle scene yields no bitmap objects, proving the vector path"),
              QStringLiteral("images=%1").arg(pdfBytes.count("/Subtype /Image")));

    // SVG：单页矢量，内容里应有路径/矩形而没有位图。
    const QString svgPath = QDir(exportDir).filePath(QStringLiteral("bundle_01.svg"));
    const bool svgOk = ExportWriter::WriteSvg(svgPath, &firstScene, batch.pages.at(0).area, 1.0, -1, &error);
    QString svgText;
    if (QFile file(svgPath); file.open(QIODevice::ReadOnly)) {
        svgText = QString::fromUtf8(file.readAll());
    }
    ctx.Check(svgOk && svgText.contains(QStringLiteral("<svg")) && svgText.contains(QStringLiteral("<path")) &&
                  !svgText.contains(QStringLiteral("<image")),
              QStringLiteral("SVG exports purely vector content"), error);

    // PDF 档位下批量只出一个文档：每页路径都指向同一个文件。
    auto* formatCombo = dialog.findChild<QComboBox*>(QStringLiteral("ExportFormatCombo"));
    ctx.Check(formatCombo && formatCombo->findData(QStringLiteral("SVG")) >= 0,
              QStringLiteral("The format list carries the SVG vector option"));
    if (formatCombo) {
        formatCombo->setCurrentIndex(formatCombo->findData(QStringLiteral("PDF")));
    }
    const ExportDialog::Options pdfBatch = dialog.options();
    ctx.Check(pdfBatch.allCanvases && pdfBatch.pages.size() == 2 &&
                  pdfBatch.pages.at(0).path == pdfBatch.pages.at(1).path &&
                  pdfBatch.pages.at(0).path.endsWith(QStringLiteral(".pdf")),
              QStringLiteral("In PDF the batch merges into one document"),
              pdfBatch.pages.isEmpty() ? QString() : pdfBatch.pages.at(0).path);

    // SVG 是单页格式，批量时一页一个文件，文件名与图片序列同一口径。
    if (formatCombo) {
        formatCombo->setCurrentIndex(formatCombo->findData(QStringLiteral("SVG")));
    }
    const ExportDialog::Options svgBatch = dialog.options();
    ctx.Check(svgBatch.allCanvases && svgBatch.pages.size() == 2 &&
                  svgBatch.pages.at(0).path != svgBatch.pages.at(1).path &&
                  svgBatch.pages.at(0).path.endsWith(QStringLiteral(".svg")),
              QStringLiteral("In SVG the batch writes one vector file per page"));

    // 切到 SVG 这类逐页格式时，标签列保持短文本，长限定语只在悬浮提示里，不能撑宽表单。
    QLabel* pathLabel = dialog.findChild<QLabel*>(QStringLiteral("ExportPathLabel"));
    ctx.Check(pathLabel && pathLabel->text() == QCoreApplication::translate("ExportDialog", "Output file") &&
                  !pathLabel->toolTip().isEmpty(),
              QStringLiteral("Switching to SVG keeps the short output label, the qualifier lives in the tooltip"),
              pathLabel ? pathLabel->text() + QStringLiteral(" / ") + pathLabel->toolTip() : QString());

    // 自适应尺寸：批量时每页取各自可见图元包围框，不是所有画布的并集。
    auto* fitCheck = dialog.findChild<QCheckBox*>(QStringLiteral("ExportFitViewCheck"));
    if (fitCheck) {
        fitCheck->setChecked(true);
    }
    const ExportDialog::Options fitBatch = dialog.options();
    ctx.Check(
        fitBatch.pages.size() == 2 && fitBatch.pages.at(0).area != fitBatch.pages.at(1).area &&
            fitBatch.pages.at(0).area.width() < firstScene.CanvasRect().width(),
        QStringLiteral("Adaptive size follows each page bound"),
        fitBatch.pages.isEmpty()
            ? QString()
            : QStringLiteral("%1 vs %2").arg(fitBatch.pages.at(0).area.width()).arg(fitBatch.pages.at(1).area.width()));

    // 多页 PDF 共用最大页尺寸时，小页内容不能被放大去填充；同尺寸图元必须保持同一物理尺寸。
    {
        const QSizeF inner(900.0, 640.0);
        const QRectF smallPage = ExportWriter::VectorPageContentRect(inner, QSizeF(400.0, 300.0));
        ctx.Check(qAbs(smallPage.width() - 400.0) < 0.01 && qAbs(smallPage.height() - 300.0) < 0.01 &&
                      qAbs(smallPage.center().x() - 450.0) < 0.01 && qAbs(smallPage.center().y() - 320.0) < 0.01,
                  QStringLiteral("A small page stays centred at its scale, never blown up to the largest"),
                  QStringLiteral("%1x%2 @ %3,%4")
                      .arg(smallPage.width())
                      .arg(smallPage.height())
                      .arg(smallPage.center().x())
                      .arg(smallPage.center().y()));
    }

    // 同一个进程里再开弹窗，应带回上次关闭时的页档、格式与比例；这里不读写任何设置文件。
    {
        if (fitCheck) {
            fitCheck->setChecked(false);
        }
        auto* formatCombo = dialog.findChild<QComboBox*>(QStringLiteral("ExportFormatCombo"));
        auto* scaleSpin = dialog.findChild<QDoubleSpinBox*>(QStringLiteral("ExportScaleSpin"));
        if (formatCombo) {
            formatCombo->setCurrentIndex(formatCombo->findData(QStringLiteral("PDF")));
        }
        if (scaleSpin) {
            scaleSpin->setValue(2.0);
        }
        dialog.accept();

        ExportDialog reopened(&firstScene, exportDir, nullptr, &view);
        reopened.SetPageSources(QList<CanvasScene*>{&firstScene, &secondScene}, pageNames);
        const ExportDialog::Options restored = reopened.options();
        const QComboBox* reopenedScope = reopened.findChild<QComboBox*>(QStringLiteral("ExportPageScopeCombo"));
        const QComboBox* reopenedFormat = reopened.findChild<QComboBox*>(QStringLiteral("ExportFormatCombo"));
        const QDoubleSpinBox* reopenedScale = reopened.findChild<QDoubleSpinBox*>(QStringLiteral("ExportScaleSpin"));
        ctx.Check(
            reopenedScope && reopenedScope->currentIndex() == 1 && reopenedFormat &&
                reopenedFormat->currentData().toString() == QStringLiteral("PDF") && reopenedScale &&
                qAbs(reopenedScale->value() - 2.0) < 0.001,
            QStringLiteral("Reopening the dialog in the same session brings back the page scope, format and scale"));
        ctx.Check(restored.allCanvases && restored.format == QStringLiteral("PDF") &&
                      restored.filePath.endsWith(QStringLiteral(".pdf")) && qAbs(restored.scale - 2.0) < 0.001,
                  QStringLiteral("Restoring the format syncs the path suffix and the export options"),
                  restored.filePath);
    }
    ExportDialog::ClearRememberedOptions();

    // 自适应尺寸 / 页眉页脚 / 页码计入设置文件：写进 ini 读回后，弹窗按存下的开关与文字回填。
    {
        const QString optionsConfig = QDir(ctx.workDirectory).filePath(QStringLiteral("export-options-config.ini"));
        QFile::remove(optionsConfig);
        qputenv("STORYBOARD_CONFIG", optionsConfig.toLocal8Bit());

        AppSettings seededOptions;
        seededOptions.exportFitViewSize = true;
        seededOptions.exportDecoration = true;
        seededOptions.exportHeaderText = QStringLiteral("plan note");
        seededOptions.exportFooterText = QStringLiteral("StoryBoard");
        seededOptions.exportPageNumbers = true;
        const bool optionsSaved = seededOptions.Save();
        AppSettings reloadedOptions;
        reloadedOptions.Load();
        ctx.Check(optionsSaved && reloadedOptions.exportFitViewSize && reloadedOptions.exportDecoration &&
                      reloadedOptions.exportPageNumbers &&
                      reloadedOptions.exportHeaderText == QStringLiteral("plan note") &&
                      reloadedOptions.exportFooterText == QStringLiteral("StoryBoard"),
                  QStringLiteral("Adaptive size, header/footer and page numbers persist and read back"));

        PageStyle storedStyle;
        storedStyle.header = reloadedOptions.exportHeaderText;
        storedStyle.footer = reloadedOptions.exportFooterText;
        storedStyle.pageNumbers = reloadedOptions.exportPageNumbers;
        ExportDialog storedDialog(&firstScene, exportDir, nullptr, &view, reloadedOptions.exportFitViewSize,
                                  storedStyle, reloadedOptions.exportDecoration);
        auto* storedFitCheck = storedDialog.findChild<QCheckBox*>(QStringLiteral("ExportFitViewCheck"));
        auto* storedDecorationCheck = storedDialog.findChild<QCheckBox*>(QStringLiteral("ExportDecorationCheck"));
        auto* storedHeaderEdit = storedDialog.findChild<QLineEdit*>(QStringLiteral("ExportHeaderEdit"));
        const ExportDialog::Options storedOptions = storedDialog.options();
        ctx.Check(storedFitCheck && storedFitCheck->isChecked() && storedDecorationCheck &&
                      storedDecorationCheck->isChecked() && storedHeaderEdit &&
                      storedHeaderEdit->text() == QStringLiteral("plan note") && storedOptions.fitViewSize &&
                      storedOptions.decoration && storedOptions.style.pageNumbers,
                  QStringLiteral("The dialog restores those from the settings file"));

        // 开关关掉时只记开关：Options 里不带文字，调用方据此跳过覆盖，已存的页眉页脚不会被清空。
        ExportDialog offDialog(&firstScene, exportDir, nullptr, &view, false, storedStyle, false);
        auto* offDecorationCheck = offDialog.findChild<QCheckBox*>(QStringLiteral("ExportDecorationCheck"));
        const ExportDialog::Options offOptions = offDialog.options();
        ctx.Check(offDecorationCheck && !offDecorationCheck->isChecked() && !offOptions.decoration &&
                      offOptions.style.header.isEmpty() && offOptions.style.footer.isEmpty(),
                  QStringLiteral("With the footer off the options carry no text and never overwrite stored text"));
        qunsetenv("STORYBOARD_CONFIG");
    }

    // 单页导出入口（改为走 ExportWriter 之后）仍能写出图片与 PDF，避免批量改动把旧路径改坏。
    {
        MainWindow window;
        const QString entryPng = QDir(exportDir).filePath(QStringLiteral("entry.png"));
        const QString entryPdf = QDir(exportDir).filePath(QStringLiteral("entry.pdf"));
        const QString entrySvg = QDir(exportDir).filePath(QStringLiteral("entry.svg"));
        ImportExportController exporter(&window);
        const bool pngOk =
            exporter.ExportToFile(entryPng, window.Scene()->CanvasRect(), 1.0, QStringLiteral("PNG"), false);
        const bool pdfOk =
            exporter.ExportToFile(entryPdf, window.Scene()->CanvasRect(), 1.0, QStringLiteral("PDF"), false);
        const bool svgOk =
            exporter.ExportToFile(entrySvg, window.Scene()->CanvasRect(), 1.0, QStringLiteral("SVG"), false);
        ctx.Check(pngOk && pdfOk && svgOk && QFileInfo(entryPng).size() > 0 && QFileInfo(entryPdf).size() > 0 &&
                      QFileInfo(entrySvg).size() > 0,
                  QStringLiteral("The single-page entry keeps writing PNG / vector PDF / SVG"));
    }
}
