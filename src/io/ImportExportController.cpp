#include "io/ImportExportController.h"

#include "app/AnimationPlaybackService.h"
#include "app/CanvasSession.h"
#include "app/CanvasTabsController.h"
#include "app/DocumentController.h"
#include "app/I18n.h"
#include "app/Settings.h"
#include "app/TestMode.h"
#include "canvas/CanvasView.h"
#include "io/BatchPageExport.h"
#include "io/ExportReport.h"
#include "io/ExportWriter.h"
#include "io/ImageCompression.h"
#include "items/CanvasItem.h"
#include "items/lines/CurveItem.h"
#include "items/properties/ImageFill.h"
#include "items/shapes/ShapeAbstractItem.h"
#include "items/shapes/ShapeFactory.h"
#include "lineart/LineArtDialog.h"
#include "scene/CanvasScene.h"
#include "scene/SceneConstants.h"
#include "ui/dialogs/ExportDialog.h"
#include "ui/mainwindow/MainWindow.h"

#include <QApplication>
#include <QDesktopServices>
#include <QDialog>
#include <QDir>
#include <QDropEvent>
#include <QFileDialog>
#include <QFileInfo>
#include <QImage>
#include <QImageReader>
#include <QMessageBox>
#include <QMimeData>
#include <QPixmap>
#include <QPushButton>
#include <QRectF>
#include <QStandardPaths>
#include <QStatusBar>
#include <QUrl>
#include <QtMath>

ImportExportController::ImportExportController(MainWindow* window) : m_window(window) {}

void ImportExportController::ExportCanvas()
{
    // 导出永远写撰写态：推进中/暂停都先停止（导出是唯一会顺手停播的只读例外）。
    if (m_window->Animation()) {
        m_window->Animation()->Stop();
    }
    // 停在动画模式的某一帧时，图元位置就是那一帧的姿态；导出要按 Eval(0) 摆回撰写态，
    // 再用守卫在任意分支返回时摆回原帧，屏幕上不会跳走。
    struct PoseGuard {
        CanvasScene* scene = nullptr;
        qreal resumeTime = 0.0;
        bool active = false;
        ~PoseGuard()
        {
            if (active && scene) {
                scene->ApplyPoseAt(resumeTime);
            }
        }
    };
    PoseGuard pose;
    if (m_window->IsAnimationMode() && m_window->m_scene && m_window->m_scene->HasAnimation()) {
        pose.scene = m_window->m_scene;
        pose.resumeTime = pose.scene->AnimationTime();
        pose.active = true;
        pose.scene->ApplyPoseAt(0.0);
    }
    m_window->m_view->FinishCurrentStroke();
    QString startDirectory = m_window->m_settings.lastExportDir;
    if (startDirectory.isEmpty()) {
        startDirectory = QStandardPaths::writableLocation(QStandardPaths::PicturesLocation);
    }

    PageStyle style;
    style.header = m_window->m_settings.exportHeaderText;
    style.footer = m_window->m_settings.exportFooterText;
    style.pageNumbers = m_window->m_settings.exportPageNumbers;
    ExportDialog dialog(m_window->m_scene, startDirectory, m_window, m_window->m_view,
                        m_window->m_settings.exportFitViewSize, style, m_window->m_settings.exportDecoration);
    // 把全部打开的画布交给弹窗，多于一份时才开放「全部打开的画布」这一档。
    QList<CanvasScene*> scenes;
    QStringList pageNames;
    for (CanvasSession* session : m_window->Tabs()->Sessions()) {
        scenes.append(session->Scene());
        pageNames.append(session->DisplayName());
    }
    dialog.SetPageSources(scenes, pageNames);
    const int dialogResult = dialog.exec();

    const ExportDialog::Options options = dialog.options();
    // 「自适应尺寸」是纯偏好，取消导出也应该记住，所以先落盘再判断是否继续导出。
    if (m_window->m_settings.exportFitViewSize != options.fitViewSize) {
        m_window->m_settings.exportFitViewSize = options.fitViewSize;
        m_window->m_settings.Save();
    }
    // 页眉页脚同样是纯偏好：取消导出也照样记住开关；关掉时不动已存的文字与页码，
    // 否则用户下次打开就会发现之前打的标题被清空了。
    if (m_window->m_settings.exportDecoration != options.decoration) {
        m_window->m_settings.exportDecoration = options.decoration;
        m_window->m_settings.Save();
    }
    if (options.decoration && (m_window->m_settings.exportHeaderText != options.style.header ||
                               m_window->m_settings.exportFooterText != options.style.footer ||
                               m_window->m_settings.exportPageNumbers != options.style.pageNumbers)) {
        m_window->m_settings.exportHeaderText = options.style.header;
        m_window->m_settings.exportFooterText = options.style.footer;
        m_window->m_settings.exportPageNumbers = options.style.pageNumbers;
        m_window->m_settings.Save();
    }
    if (dialogResult != QDialog::Accepted) {
        return;
    }

    m_window->m_settings.lastExportDir = QFileInfo(options.filePath).absolutePath();
    m_window->m_settings.Save();

    // 全部画布：按标签顺序整本落盘（PDF 一个文档多页 / 图片一页一个文件）。
    if (options.allCanvases) {
        BatchPageExport exporter(m_window, options);
        exporter.Run();
        return;
    }

    if (options.separateLayers) {
        ExportVisibleLayers(options.filePaths, options.layerIds, options.area, options.scale, options.format,
                            options.fitViewSize);
        return;
    }

    // 单页导出也带页眉页脚；逐图层导出的每张都是独立插图，不算页，因此不写页码。
    ExportToFile(options.filePath, options.area, options.scale, options.format, true, -1, options.style);
}

void ImportExportController::ExportVisibleLayers(const QStringList& paths, const QList<int>& layerIds,
                                                 const QRectF& baseArea, qreal scale, const QString& format,
                                                 bool fitLayerSize)
{
    if (paths.isEmpty()) {
        ReportExportWarning(m_window, MainWindow::tr("Export image"), MainWindow::tr("No visible layers to export."));
        return;
    }

    QStringList exported;
    for (int i = 0; i < paths.size(); ++i) {
        const int layerId = i < layerIds.size() ? layerIds.at(i) : -1;
        // 自适应尺寸 + 逐层导出：每张图只取本图层可见图元的包围框，不是全部图层的并集；
        // 与合并模式一致外留 2px，避免贴边像素被抗锯齿削掉一丝。
        QRectF area = baseArea;
        if (fitLayerSize && layerId >= 0) {
            const QRectF layerRect = m_window->m_scene->LayerContentRect(layerId);
            if (layerRect.isEmpty()) {
                continue;
            }
            const qreal pad = scene_constants::EXPORT_FIT_PADDING;
            area = layerRect.adjusted(-pad, -pad, pad, pad);
        }
        if (!ExportToFile(paths.at(i), area, scale, format, false, layerId)) {
            return;
        }
        exported.append(paths.at(i));
    }

    const QString folder = QFileInfo(paths.constFirst()).absolutePath();
    m_window->statusBar()->showMessage(MainWindow::tr("Exported %1 visible layer file(s)").arg(exported.size()), 5000);
    QMessageBox box(m_window);
    box.setIcon(QMessageBox::Information);
    box.setWindowTitle(MainWindow::tr("Export complete"));
    box.setText(MainWindow::tr("The visible layers were exported successfully."));
    box.setInformativeText(
        MainWindow::tr("%1 file(s) in\n%2").arg(exported.size()).arg(QDir::toNativeSeparators(folder)));
    QPushButton* openFolderButton = box.addButton(MainWindow::tr("Open folder"), QMessageBox::ActionRole);
    box.addButton(MainWindow::tr("Done"), QMessageBox::RejectRole);
    box.exec();
    if (box.clickedButton() == openFolderButton) {
        QDesktopServices::openUrl(QUrl::fromLocalFile(folder));
    }
}

bool ImportExportController::ExportToFile(const QString& path, const QRectF& area, qreal scale, const QString& format,
                                          bool showCompletion, int layerId, const PageStyle& style)
{
    QString errorMessage;
    bool success = false;
    if (format == QStringLiteral("PDF") || format == QStringLiteral("SVG")) {
        // 矢量档直接画路径与文字，不做位图中间层；PDF 一页、SVG 一图。
        if (format == QStringLiteral("SVG")) {
            success = ExportWriter::WriteSvg(path, m_window->m_scene, area, scale, layerId, &errorMessage, style);
        } else {
            ExportWriter::VectorPage page;
            page.scene = m_window->m_scene;
            page.area = area;
            page.scale = scale;
            page.layerId = layerId;
            success = ExportWriter::WriteVectorPdf(path, QList<ExportWriter::VectorPage>{page},
                                                   MainWindow::tr("StoryBoard Canvas"), &errorMessage, style);
        }
    } else {
        QApplication::setOverrideCursor(Qt::WaitCursor);
        const QImage rawImage = layerId >= 0 ? m_window->m_scene->RenderLayerImage(area, scale, layerId)
                                             : m_window->m_scene->RenderImage(area, scale);
        QApplication::restoreOverrideCursor();

        if (rawImage.isNull()) {
            ReportExportWarning(m_window, MainWindow::tr("Export image"),
                                MainWindow::tr("Rendering the canvas failed: nothing to export."));
            return false;
        }
        // PNG 保留透明背景；JPEG 不支持透明，先合成白底。
        const QImage image = format == QStringLiteral("PNG") ? rawImage : ExportWriter::OnWhite(rawImage);
        success = ExportWriter::WriteImage(path, image, format, &errorMessage, style);
    }

    if (!success) {
        ReportExportWarning(
            m_window, MainWindow::tr("Export failed"),
            MainWindow::tr("Could not export the canvas:\n%1\n\n%2").arg(QDir::toNativeSeparators(path), errorMessage));
        return false;
    }

    m_window->m_settings.lastExportDir = QFileInfo(path).absolutePath();
    m_window->m_settings.Save();
    m_window->statusBar()->showMessage(MainWindow::tr("Canvas exported: %1").arg(QFileInfo(path).fileName()), 5000);

    if (!showCompletion) {
        return true;
    }

    QMessageBox box(m_window);
    box.setIcon(QMessageBox::Information);
    box.setWindowTitle(MainWindow::tr("Export complete"));
    box.setText(MainWindow::tr("The canvas was exported successfully."));
    box.setInformativeText(QDir::toNativeSeparators(path));
    QPushButton* openFileButton = box.addButton(MainWindow::tr("Open file"), QMessageBox::AcceptRole);
    QPushButton* openFolderButton = box.addButton(MainWindow::tr("Open folder"), QMessageBox::ActionRole);
    box.addButton(MainWindow::tr("Done"), QMessageBox::RejectRole);
    box.exec();

    if (box.clickedButton() == openFileButton) {
        QDesktopServices::openUrl(QUrl::fromLocalFile(path));
    } else if (box.clickedButton() == openFolderButton) {
        QDesktopServices::openUrl(QUrl::fromLocalFile(QFileInfo(path).absolutePath()));
    }

    return true;
}
