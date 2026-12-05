#include "app/CanvasSession.h"
#include "app/DocumentController.h"
#include "app/I18n.h"
#include "app/LifecycleLog.h"
#include "app/Settings.h"
#include "app/TestMode.h"
#include "canvas/CanvasView.h"
#include "io/ExportReport.h"
#include "io/ImageCompression.h"
#include "io/ImportExportController.h"
#include "items/CanvasItem.h"
#include "items/CanvasTypes.h"
#include "items/lines/CurveItem.h"
#include "items/properties/ImageFill.h"
#include "items/shapes/ShapeFactory.h"
#include "lineart/LineArtDialog.h"
#include "scene/CanvasScene.h"
#include "ui/mainwindow/MainWindow.h"

#include <QApplication>
#include <QDialog>
#include <QDir>
#include <QDropEvent>
#include <QFileDialog>
#include <QFileInfo>
#include <QImageReader>
#include <QMimeData>
#include <QPixmap>
#include <QStandardPaths>
#include <QStatusBar>
#include <QUndoStack>
#include <QUrl>
#include <utility>

namespace {

QString ImageFilter()
{
    return MainWindow::tr("Image files (*.png *.jpg *.jpeg *.bmp *.gif);;All files (*.*)");
}

bool HasImageSuffix(const QString& path)
{
    static const QStringList SUFFIXES = {QStringLiteral("png"), QStringLiteral("jpg"), QStringLiteral("jpeg"),
                                         QStringLiteral("bmp"), QStringLiteral("gif")};
    return SUFFIXES.contains(QFileInfo(path).suffix().toLower());
}

// 画布 / Excalidraw 场景都按“打开文档”处理：拖 .excalidraw 与拖 .sbcanvas 同一条路径。
bool IsCanvasDropPath(const QString& path)
{
    return path.endsWith(QStringLiteral(".sbcanvas"), Qt::CaseInsensitive) ||
           path.endsWith(QStringLiteral(".excalidraw"), Qt::CaseInsensitive);
}

} // namespace

void ImportExportController::ImportImagesDialog()
{
    QString startDirectory = m_window->m_settings.lastImageDir;
    if (startDirectory.isEmpty()) {
        startDirectory = QStandardPaths::writableLocation(QStandardPaths::PicturesLocation);
    }

    const QStringList files =
        QFileDialog::getOpenFileNames(m_window, MainWindow::tr("Insert images"), startDirectory, ImageFilter());
    if (!files.isEmpty()) {
        ImportImageFiles(files);
    }
}

void ImportExportController::ImportOutlineImageDialog()
{
    QString startDirectory = m_window->m_settings.lastImageDir;
    if (startDirectory.isEmpty()) {
        startDirectory = QStandardPaths::writableLocation(QStandardPaths::PicturesLocation);
    }

    const QString file =
        QFileDialog::getOpenFileName(m_window, MainWindow::tr("Import outline image"), startDirectory, ImageFilter());
    if (file.isEmpty()) {
        return;
    }

    // 选完图片先弹参数：档位和各项数值都在这里，点“确定”才真正描线。
    // 参数只改进程内副本；只有点“保存到配置文件”才覆盖 StoryBoard.ini。
    LineArtDialog dialog(m_window->m_lineArtSettings, m_window);
    if (dialog.exec() != QDialog::Accepted) {
        return;
    }

    dialog.ApplyToSettings(m_window->m_lineArtSettings);
    if (dialog.SaveRequested()) {
        const bool saved = m_window->m_lineArtSettings.SaveLineArt();
        if (saved) {
            // 文件已经是新值了，主设置对象同步一份，避免之后整份保存把旧值写回去。
            m_window->m_settings.CopyLineArtFrom(m_window->m_lineArtSettings);
            m_window->statusBar()->showMessage(MainWindow::tr("Image outline settings saved to the configuration file"),
                                               4000);
        } else {
            m_window->statusBar()->showMessage(
                MainWindow::tr("Could not write the configuration file; the settings apply "
                               "to this session only"),
                5000);
        }
    }
    ImportOutlineImageFile(file, dialog.options());
}

void ImportExportController::ImportOutlineImageFile(const QString& file, const LineArtConverter::Options& options)
{
    if (file.isEmpty()) {
        return;
    }

    if (m_window->m_view->mode() != ToolMode::EDIT) {
        m_window->SetToolMode(ToolMode::EDIT);
    }

    if (!m_window->m_scene->IsActiveLayerWritable()) {
        m_window->statusBar()->showMessage(
            MainWindow::tr("The current layer is locked or hidden; the image outline cannot be imported. Unlock "
                           "or switch layers in the layer panel first."),
            5000);
        return;
    }

    QImageReader reader(file);
    reader.setAutoTransform(true);
    const QImage image = reader.read();
    if (image.isNull()) {
        ReportExportWarning(m_window, MainWindow::tr("Import outline image"),
                            MainWindow::tr("Could not read the image:\n%1").arg(QDir::toNativeSeparators(file)));
        return;
    }

    const LineArtConverter::Result traced = LineArtConverter::Extract(image, options);
    if (!traced.ok || traced.outlines.isEmpty()) {
        ReportExportWarning(m_window, MainWindow::tr("Import outline image"),
                            traced.error.isEmpty() ? MainWindow::tr("No color blocks were found in the image.")
                                                   : UiText(traced.error));
        return;
    }

    // 和插入图片一致：等比缩到画布的 60% 以内，居中放到当前视图中心。
    const QSizeF processed(traced.imageSize.width(), traced.imageSize.height());
    qreal scale = qMin(1.0, qMin(m_window->m_scene->CanvasSize().width() * 0.6 / processed.width(),
                                 m_window->m_scene->CanvasSize().height() * 0.6 / processed.height()));
    if (!(scale > 0.0)) {
        scale = 1.0;
    }

    const QPointF viewCenter = m_window->m_view->mapToScene(m_window->m_view->viewport()->rect().center());
    const QSizeF placed(processed.width() * scale, processed.height() * scale);
    const QPointF topLeft = viewCenter - QPointF(placed.width() / 2.0, placed.height() / 2.0);

    QList<CanvasItem*> items;
    items.reserve(traced.outlines.size());
    for (const LineArtConverter::Outline& outline : traced.outlines) {
        if (outline.points.size() < 4) {
            continue;
        }

        QVector<QPointF> scenePoints;
        scenePoints.reserve(outline.points.size());
        for (const QPointF& point : outline.points) {
            scenePoints.append(topLeft + QPointF(point.x() * scale, point.y() * scale));
        }

        // 不再做额外平滑：轮廓已经按像素级 RDP 简化过，再平滑会把方角磨圆；
        // 折线模式让路径按直线段绘制，方角保持方正。
        auto* stroke = new CurveItem();
        stroke->SetStrokePoints(scenePoints, outline.color, options.strokeWidth, 0.0, true);
        stroke->SetStrokeSource(CurveSource::LINE_ART);
        items.append(stroke);
    }

    if (items.isEmpty()) {
        ReportExportWarning(m_window, MainWindow::tr("Import outline image"),
                            MainWindow::tr("No color blocks were found in the image."));
        return;
    }

    const QString imageName = QFileInfo(file).fileName();
    const QString insertText = MainWindow::tr("Import outline image");
    // 来源标注：线稿化出的每一笔都记下来源图片名。
    const QString remark = MainWindow::tr("Line art: %1").arg(imageName);
    for (CanvasItem* item : std::as_const(items)) {
        item->SetRemark(remark);
    }
    CanvasScene* scene = m_window->m_scene;
    QUndoStack* undoStack = scene->UndoStack();
    // 多笔轮廓默认合成一个组，组名取源图片文件名；插入与建组合成一条撤销记录。
    const bool groupable = items.size() >= 2;
    if (groupable && undoStack) {
        undoStack->beginMacro(insertText);
    }
    scene->AddItemsWithUndo(items, insertText);
    for (CanvasItem* item : std::as_const(items)) {
        item->setSelected(true);
    }

    int groupId = 0;
    if (groupable) {
        GroupFailureReason reason = GroupFailureReason::NONE;
        groupId = scene->AssignNewGroupWithUndo(items, &reason, imageName, insertText);
        if (groupId == 0) {
            m_window->statusBar()->showMessage(GroupFailureReasonText(reason), 5000);
        }
    }
    if (groupable && undoStack) {
        undoStack->endMacro();
    }

    m_window->m_settings.lastImageDir = QFileInfo(file).absolutePath();
    m_window->m_settings.Save();

    // 线稿图元自身不知道来自哪张图片，这里把源文件名和本次组号写进编辑日志。
    LifecycleLog::LogEdit(scene->LogUid(), scene->LogLabel(), QStringLiteral("Import outline image"),
                          QStringLiteral("name=\"%1\" items=%2 group=\"%3\"")
                              .arg(imageName)
                              .arg(items.size())
                              .arg(groupId > 0 ? scene->GroupName(groupId) : QString()));

    m_window->statusBar()->showMessage(MainWindow::tr("%1 stroke(s) created from the image outlines").arg(items.size()),
                                       5000);
    // 色块数量上限已放开：有多少块就描多少块，不再提示“只转换了前 N 个”。
}

void ImportExportController::ImportImageFiles(const QStringList& files)
{
    if (files.isEmpty()) {
        return;
    }

    if (m_window->m_view->mode() != ToolMode::EDIT) {
        m_window->SetToolMode(ToolMode::EDIT);
    }

    if (!m_window->m_scene->IsActiveLayerWritable()) {
        m_window->statusBar()->showMessage(
            MainWindow::tr("The current layer is locked or hidden; images cannot be "
                           "inserted. Unlock or switch layers in the layer panel first."),
            5000);
        return;
    }

    const QPointF viewCenter = m_window->m_view->mapToScene(m_window->m_view->viewport()->rect().center());
    const QSizeF maxSize(m_window->m_scene->CanvasSize().width() * 0.6, m_window->m_scene->CanvasSize().height() * 0.6);

    QList<CanvasItem*> items;
    QStringList failed;
    int offsetIndex = 0;

    for (const QString& file : files) {
        QImageReader reader(file);
        reader.setAutoTransform(true);
        const QImage image = reader.read();
        if (image.isNull()) {
            failed.append(file);
            continue;
        }

        const QPixmap pixmap = QPixmap::fromImage(image);
        if (pixmap.isNull()) {
            failed.append(file);
            continue;
        }

        qreal scaleFactor = 1.0;
        if (pixmap.width() > 0 && pixmap.height() > 0) {
            scaleFactor = qMin(1.0, qMin(maxSize.width() / pixmap.width(), maxSize.height() / pixmap.height()));
        }
        QSizeF size(pixmap.width() * scaleFactor, pixmap.height() * scaleFactor);
        size.setWidth(qMax<qreal>(16.0, size.width()));
        size.setHeight(qMax<qreal>(16.0, size.height()));

        // 需求 14：插入图片生成的是矩形图元，图片只作为它的背景（在填充样式之下）。
        // 填充与描线都是透明无色，图片本身承担视觉；不再产生图片类型图元。
        // 需求 16：只保留显示尺寸 2 倍的像素，原图有多大不再直接搬进画布。
        auto* item = ShapeFactory::Create(ShapeType::RECTANGLE);
        item->SetFillImage(ImageCompression::FitForDisplay(pixmap, size), ImageFill::Mode::STRETCH);
        item->SetStyle(QColor(Qt::transparent), QColor(Qt::transparent), 1.0);
        item->SetFillStyle(FillStyle::NONE);
        item->SetName(QFileInfo(file).fileName());
        item->SetRemark(MainWindow::tr("Import: %1").arg(QFileInfo(file).fileName()));
        item->SetContentSize(size);
        item->setPos(viewCenter - QPointF(size.width() / 2.0, size.height() / 2.0) +
                     QPointF(offsetIndex * 26.0, offsetIndex * 26.0));
        items.append(item);
        ++offsetIndex;
    }

    if (items.isEmpty()) {
        ReportExportWarning(m_window, MainWindow::tr("Insert images"), MainWindow::tr("No usable image files."));
        return;
    }

    m_window->m_scene->AddItemsWithUndo(items, MainWindow::tr("Insert images"));
    for (CanvasItem* item : items) {
        item->setSelected(true);
    }

    m_window->m_settings.lastImageDir = QFileInfo(files.constFirst()).absolutePath();
    m_window->m_settings.Save();

    m_window->statusBar()->showMessage(MainWindow::tr("%1 image(s) inserted").arg(items.size()), 4000);
    if (!failed.isEmpty()) {
        ReportExportWarning(m_window, MainWindow::tr("Some images were not inserted"),
                            MainWindow::tr("The following files could not be read:\n%1")
                                .arg(QDir::toNativeSeparators(failed.join(QLatin1Char('\n')))));
    }
}

bool ImportExportController::AcceptsDropUrls(const QMimeData* mimeData) const
{
    if (!mimeData || !mimeData->hasUrls()) {
        return false;
    }
    for (const QUrl& url : mimeData->urls()) {
        if (!url.isLocalFile()) {
            continue;
        }
        const QString path = url.toLocalFile();
        if (HasImageSuffix(path) || IsCanvasDropPath(path)) {
            return true;
        }
    }
    return false;
}

void ImportExportController::HandleDrop(QDropEvent* event)
{
    QStringList images;
    QString canvasPath;

    for (const QUrl& url : event->mimeData()->urls()) {
        if (!url.isLocalFile()) {
            continue;
        }
        const QString path = url.toLocalFile();
        if (IsCanvasDropPath(path)) {
            canvasPath = path;
        } else if (HasImageSuffix(path)) {
            images.append(path);
        }
    }

    if (!canvasPath.isEmpty() && images.isEmpty()) {
        if (m_window->m_document->LoadCanvasFile(canvasPath, true)) {
            event->acceptProposedAction();
        }
        return;
    }

    if (!images.isEmpty()) {
        ImportImageFiles(images);
        event->acceptProposedAction();
    }
}
