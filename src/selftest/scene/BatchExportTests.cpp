#include "canvas/CanvasView.h"
#include "io/ExportWriter.h"
#include "io/ImportExportController.h"
#include "items/shapes/ShapeAbstractItem.h"
#include "items/shapes/ShapeFactory.h"
#include "scene/CanvasScene.h"
#include "selftest/core/SelfTestContext.h"
#include "selftest/core/SelftestEntries.h"
#include "ui/dialogs/ExportDialog.h"
#include "ui/mainwindow/MainWindow.h"

#include <QApplication>
#include <QCheckBox>
#include <QColor>
#include <QComboBox>
#include <QDir>
#include <QFileInfo>
#include <QImage>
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
    // 两页同尺寸画布，各自一张矩形；第二页用带分隔符的名字验证文件名清洗。
    CanvasScene firstScene;
    firstScene.ApplyCanvasSize(QSizeF(384.0, 256.0));
    AddRect(firstScene, QPointF(16.0, 16.0), QSizeF(64.0, 64.0), QColor(QStringLiteral("#DC2626")));

    CanvasScene secondScene;
    secondScene.ApplyCanvasSize(QSizeF(384.0, 256.0));
    AddRect(secondScene, QPointF(200.0, 120.0), QSizeF(120.0, 80.0), QColor(QStringLiteral("#2563EB")));

    const QStringList pageNames = {QStringLiteral("第一页"), QStringLiteral("第二页/草稿")};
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
              QStringLiteral("多画布时导出弹窗出现“导出页”档位"),
              QStringLiteral("count=%1").arg(pageScope ? pageScope->count() : -1));

    // 默认仍按当前画布：批量字段不参与，路径与逐层口径保持旧行为。
    ExportDialog singleDialog(&firstScene, exportDir);
    ctx.Check(singleDialog.options().pages.isEmpty() && !singleDialog.options().allCanvases,
              QStringLiteral("只有一份画布时不开放批量导出"));

    const ExportDialog::Options perCanvas = dialog.options();
    ctx.Check(!perCanvas.allCanvases && perCanvas.pages.isEmpty() && perCanvas.filePaths.size() == 1,
              QStringLiteral("默认导出口径仍是当前画布"));

    if (pageScope) {
        pageScope->setCurrentIndex(1);
    }
    const ExportDialog::Options batch = dialog.options();
    ctx.Check(batch.allCanvases && batch.pages.size() == 2, QStringLiteral("切到全部画布后按标签顺序生成两页"),
              QStringLiteral("pages=%1").arg(batch.pages.size()));
    ctx.Check(batch.pages.size() == 2 && batch.pages.at(0).scene == &firstScene &&
                  batch.pages.at(1).scene == &secondScene,
              QStringLiteral("页顺序与画布标签顺序一致"));
    ctx.Check(layerMode && !layerMode->isEnabled(), QStringLiteral("批量导出时逐图层模式被禁用"));
    ctx.Check(batch.pages.size() == 2 &&
                  PathsFollowPageOrder(QStringList{batch.pages.at(0).path, batch.pages.at(1).path},
                                       QStringList{QStringLiteral("_01_第一页"), QStringLiteral("_02_第二页_草稿")}),
              QStringLiteral("图片序列按序号 + 画布名命名，分隔符被清洗"),
              batch.pages.isEmpty() ? QString() : batch.pages.at(1).path);

    // 页面范围沿用单页口径：不勾自适应时取画布矩形。
    ctx.Check(batch.pages.size() == 2 && batch.pages.at(0).area == firstScene.CanvasRect() &&
                  batch.pages.at(0).scale == 1.0,
              QStringLiteral("批量导出每页取各自画布范围"));

    // 渲染：每页只含本画布内容，颜色互不串页。
    const QImage firstImage =
        ExportWriter::RenderPage(batch.pages.at(0).scene, batch.pages.at(0).area, batch.pages.at(0).scale);
    const QImage secondImage =
        ExportWriter::RenderPage(batch.pages.at(1).scene, batch.pages.at(1).area, batch.pages.at(1).scale);
    ctx.Check(!firstImage.isNull() && !secondImage.isNull() && firstImage.size() == secondImage.size(),
              QStringLiteral("两页独立渲染且尺寸一致"),
              QStringLiteral("%1x%2 / %3x%4")
                  .arg(firstImage.width())
                  .arg(firstImage.height())
                  .arg(secondImage.width())
                  .arg(secondImage.height()));
    ctx.Check(firstImage.pixelColor(48, 48) == QColor(QStringLiteral("#DC2626")) &&
                  secondImage.pixelColor(16, 16) != QColor(QStringLiteral("#DC2626")),
              QStringLiteral("批量渲染按画布分别取内容，不串页"));

    // 落盘：图片序列一页一个文件，PDF 一个文档多页且比单页大。
    QString error;
    const bool sequenceOk =
        ExportWriter::WriteImage(batch.pages.at(0).path, firstImage, QStringLiteral("PNG"), &error) &&
        ExportWriter::WriteImage(batch.pages.at(1).path, secondImage, QStringLiteral("PNG"), &error);
    ctx.Check(sequenceOk && QFileInfo::exists(batch.pages.at(0).path) && QFileInfo::exists(batch.pages.at(1).path) &&
                  QFileInfo(batch.pages.at(0).path).size() > 0,
              QStringLiteral("图片序列按页写盘"), error);

    const QString multiPdf = QDir(exportDir).filePath(QStringLiteral("成套.pdf"));
    const QString singlePdf = QDir(exportDir).filePath(QStringLiteral("单页.pdf"));
    const bool multiOk = ExportWriter::WritePdf(
        multiPdf, QList<QImage>{ExportWriter::OnWhite(firstImage), ExportWriter::OnWhite(secondImage)},
        QStringLiteral("StoryBoard Canvas"), &error);
    const bool singleOk = ExportWriter::WritePdf(singlePdf, QList<QImage>{ExportWriter::OnWhite(firstImage)},
                                                 QStringLiteral("StoryBoard Canvas"), &error);
    ctx.Check(multiOk && QFileInfo(multiPdf).size() > 0, QStringLiteral("多页 PDF 写出成功"), error);
    ctx.Check(multiOk && singleOk && QFileInfo(multiPdf).size() > QFileInfo(singlePdf).size(),
              QStringLiteral("多页 PDF 比单页大，确认页数真的累加"),
              QStringLiteral("multi=%1 single=%2").arg(QFileInfo(multiPdf).size()).arg(QFileInfo(singlePdf).size()));

    // PDF 档位下批量只出一个文档：每页路径都指向同一个文件。
    auto* formatCombo = dialog.findChild<QComboBox*>(QStringLiteral("ExportFormatCombo"));
    if (formatCombo) {
        formatCombo->setCurrentIndex(formatCombo->findData(QStringLiteral("PDF")));
    }
    const ExportDialog::Options pdfBatch = dialog.options();
    ctx.Check(pdfBatch.allCanvases && pdfBatch.pages.size() == 2 &&
                  pdfBatch.pages.at(0).path == pdfBatch.pages.at(1).path &&
                  pdfBatch.pages.at(0).path.endsWith(QStringLiteral(".pdf")),
              QStringLiteral("PDF 档位下批量导出合并成一个文档"),
              pdfBatch.pages.isEmpty() ? QString() : pdfBatch.pages.at(0).path);

    // 自适应尺寸：批量时每页取各自可见图元包围框，不是所有画布的并集。
    auto* fitCheck = dialog.findChild<QCheckBox*>(QStringLiteral("ExportFitViewCheck"));
    if (fitCheck) {
        fitCheck->setChecked(true);
    }
    const ExportDialog::Options fitBatch = dialog.options();
    ctx.Check(
        fitBatch.pages.size() == 2 && fitBatch.pages.at(0).area != fitBatch.pages.at(1).area &&
            fitBatch.pages.at(0).area.width() < firstScene.CanvasRect().width(),
        QStringLiteral("自适应尺寸按每页各自的内容包围框"),
        fitBatch.pages.isEmpty()
            ? QString()
            : QStringLiteral("%1 vs %2").arg(fitBatch.pages.at(0).area.width()).arg(fitBatch.pages.at(1).area.width()));

    // 单页导出入口（改为走 ExportWriter 之后）仍能写出图片与 PDF，避免批量改动把旧路径改坏。
    {
        MainWindow window;
        const QString entryPng = QDir(exportDir).filePath(QStringLiteral("entry.png"));
        const QString entryPdf = QDir(exportDir).filePath(QStringLiteral("entry.pdf"));
        ImportExportController exporter(&window);
        const bool pngOk =
            exporter.ExportToFile(entryPng, window.Scene()->CanvasRect(), 1.0, QStringLiteral("PNG"), false);
        const bool pdfOk =
            exporter.ExportToFile(entryPdf, window.Scene()->CanvasRect(), 1.0, QStringLiteral("PDF"), false);
        ctx.Check(pngOk && pdfOk && QFileInfo(entryPng).size() > 0 && QFileInfo(entryPdf).size() > 0,
                  QStringLiteral("单页导出入口仍按原口径落盘"));
    }
}
