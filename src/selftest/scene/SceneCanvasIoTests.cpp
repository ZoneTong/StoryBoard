#include "app/I18n.h"
#include "app/Settings.h"
#include "canvas/CanvasView.h"
#include "io/CustomShapeTemplates.h"
#include "items/CanvasTypes.h"
#include "items/lines/CurveItem.h"
#include "items/lines/LineAbstractItem.h"
#include "items/polygon/PolygonItem.h"
#include "items/shapes/ShapeAbstractItem.h"
#include "items/shapes/ShapeFactory.h"
#include "items/text/TextItem.h"
#include "lineart/LineArtConverter.h"
#include "lineart/LineArtDialog.h"
#include "lineart/LineArtPresets.h"
#include "ops/Alignment.h"
#include "ops/BoolOps.h"
#include "scene/CanvasScene.h"
#include "scene/Commands.h"
#include "selftest/core/SelfTestContext.h"
#include "selftest/core/SelftestEntries.h"
#include "selftest/core/SelftestHelpers.h"
#include "ui/dialogs/ExportDialog.h"
#include "ui/mainwindow/MainWindow.h"
#include "ui/panels/layers/LayerPanel.h"
#include "ui/panels/properties/PropertiesPanel.h"
#include "ui/settings/SettingsDialog.h"

#include <QAction>
#include <QApplication>
#include <QBuffer>
#include <QCheckBox>
#include <QComboBox>
#include <QContextMenuEvent>
#include <QCoreApplication>
#include <QDialogButtonBox>
#include <QDir>
#include <QDockWidget>
#include <QDoubleSpinBox>
#include <QFile>
#include <QFileInfo>
#include <QFont>
#include <QGroupBox>
#include <QImage>
#include <QImageWriter>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QLineF>
#include <QLinearGradient>
#include <QListWidget>
#include <QListWidgetItem>
#include <QMarginsF>
#include <QMenu>
#include <QMenuBar>
#include <QMouseEvent>
#include <QPageLayout>
#include <QPageSize>
#include <QPainter>
#include <QPainterPath>
#include <QPdfWriter>
#include <QPixmap>
#include <QPlainTextEdit>
#include <QPolygonF>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QSet>
#include <QSize>
#include <QSpinBox>
#include <QStandardPaths>
#include <QStringConverter>
#include <QTextStream>
#include <QTimer>
#include <QToolBar>
#include <QToolButton>
#include <QUndoStack>
#include <QWheelEvent>
#include <QWidget>
#include <QWidgetAction>
#include <QtMath>
#include <cstdlib>

namespace {

QString MWText(const char* source)
{
    return QCoreApplication::translate("MainWindow", source);
}

} // namespace


void selftest::RunSceneCanvasIoTests(Context& ctx)
{
    CanvasScene scene;
    QUndoStack undo;
    undo.setUndoLimit(100);
    scene.SetUndoStack(&undo);
    scene.ApplyCanvasSize(QSizeF(800, 600));
    scene.SetShowGrid(true);
    ctx.Check(qFuzzyCompare(scene.CanvasSize().width(), 800.0) && qFuzzyCompare(scene.CanvasSize().height(), 600.0),
              QStringLiteral("set board size"), GeometryText(QPointF(), scene.CanvasSize()));

    const QImage defaultImage = scene.RenderImage(scene.CanvasRect(), 1.0);
    ctx.Check(defaultImage.pixelColor(5, 5).alpha() == 0,
              QStringLiteral("The default background layer is fully transparent"));

    CanvasBackground background;
    background.type = BackgroundType::COLOR;
    background.color = QColor(QStringLiteral("#FEF3C7"));
    scene.ReplaceCanvasBackground(background);
    ctx.Check(scene.canvasBackground().type == BackgroundType::COLOR &&
                  scene.canvasBackground().color == background.color,
              QStringLiteral("Set background color"));
    ctx.Check(undo.canUndo(), QStringLiteral("A background replacement lands one undo record"));

    undo.undo();
    ctx.Check(scene.canvasBackground().type == BackgroundType::NONE, QStringLiteral("undo the background replacement"));
    undo.redo();
    ctx.Check(scene.canvasBackground().color == background.color, QStringLiteral("redo the background replacement"));

    auto* stroke = new CurveItem();
    stroke->BeginStroke(QPointF(90, 120), QColor(QStringLiteral("#EF4444")), 6.0);
    for (int i = 1; i <= 60; ++i) {
        const qreal x = 90.0 + i * 7.0;
        const qreal y = 220.0 + qSin(i * 0.32) * 80.0;
        stroke->AppendScenePoint(QPointF(x, y));
    }
    stroke->EndStroke();
    stroke->SetStrokePattern(Qt::DashLine);
    ctx.Check(!stroke->IsEmpty(), QStringLiteral("build a freehand curve"));
    scene.AddItemsWithUndo({stroke}, QStringLiteral("Add curve"));
    ctx.Check(scene.CanvasItemCount() == 1, QStringLiteral("The curve joins the scene"));
    ctx.Check(undo.canUndo(), QStringLiteral("Adding a curve lands one undo record"));

    const QPointF strokePos = stroke->pos();
    const QSizeF strokeSize = stroke->ContentSize();

    undo.undo();
    ctx.Check(scene.CanvasItemCount() == 0, QStringLiteral("undo adding the curve"));
    undo.redo();
    ctx.Check(scene.CanvasItemCount() == 1, QStringLiteral("redo adding the curve"));
    ctx.Check(stroke->pos() == strokePos && stroke->ContentSize() == strokeSize,
              QStringLiteral("The curve geometry matches after redo"),
              GeometryText(stroke->pos(), stroke->ContentSize()));

    ItemPlacement beforeMove{stroke, stroke->pos(), stroke->ContentSize()};
    stroke->setPos(stroke->pos() + QPointF(45.0, 30.0));
    ItemPlacement afterMove{stroke, stroke->pos(), stroke->ContentSize()};
    scene.PushGeometry({beforeMove}, {afterMove}, QStringLiteral("Move item"));
    undo.undo();
    ctx.Check(stroke->pos() == strokePos, QStringLiteral("undo the move"));
    undo.redo();
    ctx.Check(stroke->pos() == strokePos + QPointF(45.0, 30.0), QStringLiteral("redo the move"));

    {
        // 连续方向键微调会并入同一条 nudge 记录：撤销必须回到起点、重做回到终点，
        // 合并时漏掉 after（或把 before 换成中间态）都会让撤销停在原地。
        const QPointF nudgeStart = stroke->pos();
        stroke->setFlag(QGraphicsItem::ItemIsSelectable, true);
        stroke->setSelected(true);
        scene.SetMode(ToolMode::EDIT);
        scene.NudgeSelected(QPointF(10.0, 0.0));
        scene.NudgeSelected(QPointF(10.0, 0.0));
        const QPointF nudgeEnd = stroke->pos();
        ctx.Check(nudgeEnd == nudgeStart + QPointF(20.0, 0.0), QStringLiteral("Repeated nudges accumulate"),
                  QStringLiteral("%1,%2").arg(nudgeEnd.x()).arg(nudgeEnd.y()));
        undo.undo();
        ctx.Check(stroke->pos() == nudgeStart, QStringLiteral("One undo returns the nudges to the start"),
                  QStringLiteral("%1,%2").arg(stroke->pos().x()).arg(stroke->pos().y()));
        undo.redo();
        ctx.Check(stroke->pos() == nudgeEnd, QStringLiteral("Redo returns them to the end"),
                  QStringLiteral("%1,%2").arg(stroke->pos().x()).arg(stroke->pos().y()));
    }

    ItemPlacement beforeResize{stroke, stroke->pos(), stroke->ContentSize()};
    stroke->SetContentSize(stroke->ContentSize() * 1.35);
    ItemPlacement afterResize{stroke, stroke->pos(), stroke->ContentSize()};
    scene.PushGeometry({beforeResize}, {afterResize}, QStringLiteral("Resize item"));
    const QSizeF resized = stroke->ContentSize();
    undo.undo();
    ctx.Check(stroke->ContentSize() == strokeSize, QStringLiteral("undo the resize"));
    undo.redo();
    ctx.Check(stroke->ContentSize() == resized, QStringLiteral("redo the resize"));

    const QPixmap shot = MakeShotImage(320, 200, QStringLiteral("SHOT 01"), QColor(QStringLiteral("#60A5FA")),
                                       QColor(QStringLiteral("#1D4ED8")));
    auto* imageItem = ShapeFactory::Create(ShapeType::RECTANGLE);
    imageItem->SetStyle(QColor(Qt::transparent), QColor(Qt::transparent), 1.0);
    imageItem->SetFillStyle(FillStyle::NONE);
    imageItem->SetFillImage(shot, ImageFill::Mode::STRETCH);
    imageItem->SetContentSize(QSizeF(320, 200));
    imageItem->setPos(QPointF(400, 260));
    scene.AddItemsWithUndo({imageItem}, QStringLiteral("Insert images"));
    ctx.Check(scene.CanvasItemCount() == 2, QStringLiteral("insert an image item"));

    // 透明度是所有图元共有属性：曲线与图片都要随画布一起保存和恢复。
    stroke->SetItemOpacity(0.35);
    imageItem->SetItemOpacity(0.6);

    const QJsonObject root = scene.ToJson();
    const QByteArray jsonBytes = QJsonDocument(root).toJson(QJsonDocument::Indented);
    ctx.Check(jsonBytes.contains("StoryBoard") && jsonBytes.contains("\"freehand\"") &&
                  jsonBytes.contains("\"shape\"") && jsonBytes.contains("\"images\""),
              QStringLiteral("The canvas serialises to JSON"));
    ctx.Check(!scene.CanvasUid().isEmpty() &&
                  root.value(QStringLiteral("canvas")).toObject().value(QStringLiteral("uid")).toString() ==
                      scene.CanvasUid(),
              QStringLiteral("The canvas writes a persistent uid"));

    CanvasScene loaded;
    QUndoStack loadedUndo;
    loaded.SetUndoStack(&loadedUndo);
    QString loadError;
    ctx.Check(loaded.FromJson(root, &loadError), QStringLiteral("deserialise the canvas"), loadError);
    ctx.Check(loaded.CanvasItemCount() == 2, QStringLiteral("Item count matches"));
    ctx.Check(loaded.CanvasUid() == scene.CanvasUid(),
              QStringLiteral("The uid survives a reload so logs continue after a rename"));
    ctx.Check(loaded.canvasBackground().type == BackgroundType::COLOR &&
                  loaded.canvasBackground().color == background.color,
              QStringLiteral("The canvas background is restored"));

    LineAbstractItem* loadedStroke = nullptr;
    ShapeAbstractItem* loadedImage = nullptr;
    const QList<CanvasItem*> loadedItems = loaded.CanvasItems();
    for (CanvasItem* item : loadedItems) {
        if (dynamic_cast<LineAbstractItem*>(item)) {
            loadedStroke = static_cast<LineAbstractItem*>(item);
        } else if (item->Kind() == QStringLiteral("shape")) {
            if (static_cast<ShapeAbstractItem*>(item)->HasFillImage()) {
                loadedImage = static_cast<ShapeAbstractItem*>(item);
            }
        }
    }
    ctx.Check(loadedStroke != nullptr, QStringLiteral("The canvas holds the curve"));
    if (loadedStroke) {
        ctx.Check(loadedStroke->StrokeColor() == QColor(QStringLiteral("#EF4444")) &&
                      loadedStroke->strokePattern() == Qt::DashLine,
                  QStringLiteral("The curve color and stroke pattern restore"),
                  QString::number(static_cast<int>(loadedStroke->strokePattern())));
        ctx.Check(qAbs(loadedStroke->ContentSize().width() - resized.width()) < 0.5 &&
                      qAbs(loadedStroke->ContentSize().height() - resized.height()) < 0.5,
                  QStringLiteral("The curve scale restores"));
    }
    ctx.Check(loadedImage != nullptr && !loadedImage->FillImage().isNull(),
              QStringLiteral("The image content restores"));
    ctx.Check(loadedStroke && qAbs(loadedStroke->ItemOpacity() - 0.35) < 0.01 && loadedImage &&
                  qAbs(loadedImage->ItemOpacity() - 0.6) < 0.01,
              QStringLiteral("Curve and image opacity restore with the canvas"),
              QStringLiteral("stroke=%1 image=%2")
                  .arg(loadedStroke ? loadedStroke->ItemOpacity() : -1.0)
                  .arg(loadedImage ? loadedImage->ItemOpacity() : -1.0));

    const QImage rendered = loaded.RenderImage(loaded.CanvasRect(), 1.0);
    ctx.Check(rendered.size() == QSize(800, 600), QStringLiteral("The exported image has the right size"));
    ctx.Check(!rendered.isNull() && rendered.pixelColor(8, 8) == background.color,
              QStringLiteral("The export includes the background color"));

    const QString jpegPath = QDir(ctx.workDirectory).filePath(QStringLiteral("selftest.jpg"));
    QImageWriter jpegWriter(jpegPath, "JPEG");
    jpegWriter.setQuality(90);
    ctx.Check(jpegWriter.write(rendered), QStringLiteral("Export JPEG"), jpegWriter.errorString());

    const QString pdfPath = QDir(ctx.workDirectory).filePath(QStringLiteral("selftest.pdf"));
    bool pdfOk = false;
    {
        QPdfWriter pdfWriter(pdfPath);
        pdfWriter.setResolution(96);
        pdfWriter.setTitle(QStringLiteral("StoryBoard self-test"));
        pdfWriter.setCreator(QStringLiteral("StoryBoard"));
        pdfWriter.setPageMargins(QMarginsF(0.0, 0.0, 0.0, 0.0), QPageLayout::Point);
        const qreal widthPoints = rendered.width() * 72.0 / 96.0;
        const qreal heightPoints = rendered.height() * 72.0 / 96.0;
        pdfWriter.setPageSize(QPageSize(QSizeF(widthPoints, heightPoints), QPageSize::Point,
                                        QStringLiteral("StoryBoard"), QPageSize::ExactMatch));
        QPainter pdfPainter(&pdfWriter);
        if (pdfPainter.isActive()) {
            pdfPainter.drawImage(QRectF(0.0, 0.0, pdfWriter.width(), pdfWriter.height()), rendered);
            pdfPainter.end();
            pdfOk = true;
        }
    }
    ctx.Check(pdfOk && QFileInfo(pdfPath).size() > 0, QStringLiteral("Export PDF"));

    CanvasScene imageBackgroundScene;
    QPixmap backgroundPixmap(64, 48);
    backgroundPixmap.fill(QColor(QStringLiteral("#10B981")));
    CanvasBackground imageBackground;
    imageBackground.type = BackgroundType::IMAGE;
    imageBackground.image = backgroundPixmap;
    imageBackground.mode = BackgroundMode::TILE;
    imageBackgroundScene.ReplaceCanvasBackground(imageBackground);

    CanvasScene imageBackgroundLoaded;
    QString imageBackgroundError;
    ctx.Check(imageBackgroundLoaded.FromJson(imageBackgroundScene.ToJson(), &imageBackgroundError),
              QStringLiteral("The background image serialises"), imageBackgroundError);
    ctx.Check(imageBackgroundLoaded.canvasBackground().type == BackgroundType::IMAGE &&
                  !imageBackgroundLoaded.canvasBackground().image.isNull() &&
                  imageBackgroundLoaded.canvasBackground().mode == BackgroundMode::TILE,
              QStringLiteral("deserialise the background image and fill mode"));

    const QString canvasPath = QDir(ctx.workDirectory).filePath(QStringLiteral("selftest.sbcanvas"));
    {
        QFile file(canvasPath);
        if (file.open(QIODevice::WriteOnly)) {
            file.write(jsonBytes);
        }
    }
    CanvasScene reloaded;
    QUndoStack reloadedUndo;
    reloaded.SetUndoStack(&reloadedUndo);
    QFile canvasFile(canvasPath);
    ctx.Check(canvasFile.open(QIODevice::ReadOnly), QStringLiteral("read the canvas file"));
    const QJsonDocument reloadedDocument = QJsonDocument::fromJson(canvasFile.readAll());
    ctx.Check(reloadedDocument.isObject(), QStringLiteral("The canvas file is valid JSON"));
    ctx.Check(reloaded.FromJson(reloadedDocument.object()), QStringLiteral("load the canvas from the file"));
    ctx.Check(reloaded.CanvasItemCount() == 2, QStringLiteral("Item count matches after the file load"));

    reloaded.SetMode(ToolMode::EDIT);
    const QList<CanvasItem*> reloadedItems = reloaded.CanvasItems();
    if (!reloadedItems.isEmpty()) {
        reloadedItems.constFirst()->setSelected(true);
        reloaded.DeleteSelected();
        ctx.Check(reloaded.CanvasItemCount() == 1, MWText("Delete selected items"));
        reloadedUndo.undo();
        ctx.Check(reloaded.CanvasItemCount() == 2, QStringLiteral("undo the delete"));
        reloadedUndo.redo();
        ctx.Check(reloaded.CanvasItemCount() == 1, QStringLiteral("redo the delete"));
    }

    scene.SetCanvasSizeWithUndo(QSizeF(1000, 700));
    ctx.Check(qFuzzyCompare(scene.CanvasSize().width(), 1000.0), QStringLiteral("resize the board"));
    undo.undo();
    ctx.Check(qFuzzyCompare(scene.CanvasSize().width(), 800.0), QStringLiteral("undo the board resize"));

    // 透明背景在屏幕视图上画白 / 浅灰棋盘格，离屏导出图仍保持纯透明。
    {
        CanvasScene checkerScene;
        checkerScene.ApplyCanvasSize(QSizeF(200, 120));
        checkerScene.SetShowGrid(false);

        const QImage checkerExport = checkerScene.RenderImage(checkerScene.CanvasRect(), 1.0);
        ctx.Check(checkerExport.pixelColor(5, 5).alpha() == 0,
                  QStringLiteral("The checkerboard stays out of offscreen exports"));

        CanvasView checkerView(&checkerScene);
        checkerView.resize(260, 180);
        checkerView.SetMode(ToolMode::VIEW);
        checkerView.show();
        QApplication::processEvents();
        checkerView.viewport()->repaint();
        QApplication::processEvents();

        const QImage viewImage = checkerView.viewport()->grab().toImage();
        // 棋盘格按固定 64px 铺格（长度单位基准），不再按画布等分：
        // 首行 / 首列各取前 16 个格心采样，格数与步长任一不符都会失配。
        const QRectF checkerCanvas = checkerScene.CanvasRect();
        constexpr qreal TILE_WIDTH = 64.0;
        constexpr qreal TILE_HEIGHT = 64.0;
        const int sampleCount =
            qMin(16, qMin(qFloor(checkerCanvas.width() / TILE_WIDTH), qFloor(checkerCanvas.height() / TILE_HEIGHT)));
        int mismatchedCells = 0;
        for (int index = 0; index < sampleCount; ++index) {
            const bool expectWhite = (index % 2) == 0;
            const QPoint columnPoint = checkerView.mapFromScene(
                QPointF(checkerCanvas.left() + TILE_WIDTH * (index + 0.5), checkerCanvas.top() + TILE_HEIGHT * 0.5));
            const QPoint rowPoint = checkerView.mapFromScene(
                QPointF(checkerCanvas.left() + TILE_WIDTH * 0.5, checkerCanvas.top() + TILE_HEIGHT * (index + 0.5)));
            for (const QColor& cellPixel : {viewImage.pixelColor(columnPoint), viewImage.pixelColor(rowPoint)}) {
                const bool isWhite = cellPixel.red() > 245 && cellPixel.green() > 245 && cellPixel.blue() > 245;
                const bool isGray = cellPixel.red() < 235 && cellPixel.blue() < 245;
                if (!(expectWhite ? isWhite : isGray)) {
                    ++mismatchedCells;
                }
            }
        }
        ctx.Check(mismatchedCells == 0,
                  QStringLiteral("A transparent background splits the canvas into 16×16 cells of checkerboard"),
                  QStringLiteral("tile=%1x%2 mismatched=%3").arg(TILE_WIDTH).arg(TILE_HEIGHT).arg(mismatchedCells));
    }

    // ---------------------------------------------------------------
}
