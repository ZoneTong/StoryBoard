#include "app/I18n.h"
#include "app/LogService.h"
#include "app/Settings.h"
#include "canvas/CanvasView.h"
#include "io/CustomShapeTemplates.h"
#include "io/ImportExportController.h"
#include "items/CanvasTypes.h"
#include "items/lines/CurveItem.h"
#include "items/polygon/PolygonItem.h"
#include "items/shapes/ShapeAbstractItem.h"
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


void selftest::RunLineArtConverterTests(Context& ctx)
{
    // 需求：导入图片线稿化 —— 图片里的各色块轮廓要描成曲线图元，线宽固定为 1。
    QImage artwork(240, 160, QImage::Format_RGB32);
    artwork.fill(Qt::white);
    {
        QPainter painter(&artwork);
        painter.setRenderHint(QPainter::Antialiasing, true);
        painter.fillRect(QRectF(24.0, 24.0, 80.0, 56.0), QColor(QStringLiteral("#EF4444")));
        painter.setPen(Qt::NoPen);
        painter.setBrush(QColor(QStringLiteral("#2563EB")));
        painter.drawEllipse(QPointF(168.0, 78.0), 28.0, 28.0);
        painter.setBrush(Qt::NoBrush);
        painter.setPen(QPen(QColor(QStringLiteral("#0F766E")), 5.0));
        QPainterPath wave;
        wave.moveTo(30.0, 128.0);
        wave.cubicTo(70.0, 100.0, 110.0, 150.0, 210.0, 118.0);
        painter.drawPath(wave);
    }

    const LineArtConverter::Result traced = LineArtConverter::Extract(artwork);
    ctx.Check(traced.ok, QStringLiteral("Outline extraction from an image succeeds"), traced.error);
    ctx.Check(traced.outlines.size() >= 3 && traced.outlines.size() <= 8,
              QStringLiteral("Tracing draws one outline per colour patch"),
              QStringLiteral("outlines=%1 regions=%2").arg(traced.outlines.size()).arg(traced.regionCount));

    bool closedLoops = !traced.outlines.isEmpty();
    bool insideImage = closedLoops;
    bool redBlockFound = false;
    for (const LineArtConverter::Outline& outline : traced.outlines) {
        if (outline.points.size() < 4 || outline.points.constFirst() != outline.points.constLast()) {
            closedLoops = false;
        }
        for (const QPointF& point : outline.points) {
            if (point.x() < -1.0 || point.y() < -1.0 || point.x() > artwork.width() + 1.0 ||
                point.y() > artwork.height() + 1.0) {
                insideImage = false;
            }
        }
        if (outline.color.red() > 200 && outline.color.green() < 130 && outline.color.blue() < 130) {
            redBlockFound = true;
        }
    }
    ctx.Check(closedLoops, QStringLiteral("Every outline is a closed loop"));
    ctx.Check(insideImage, QStringLiteral("Outlines stay inside the image"));
    ctx.Check(redBlockFound, QStringLiteral("The curve takes the patch colour"));

    CanvasScene lineArtScene;
    QUndoStack lineArtUndo;
    lineArtUndo.setUndoLimit(30);
    lineArtScene.SetUndoStack(&lineArtUndo);
    lineArtScene.ApplyCanvasSize(QSizeF(240.0, 160.0));
    QList<CanvasItem*> lineArtItems;
    for (const LineArtConverter::Outline& outline : traced.outlines) {
        auto* stroke = new CurveItem();
        stroke->SetStrokePoints(outline.points, outline.color, LineArtConverter::Options().strokeWidth, 0.0, true);
        lineArtItems.append(stroke);
    }
    ctx.Check(!lineArtItems.isEmpty(), QStringLiteral("Outlines become curve items"));
    if (!lineArtItems.isEmpty()) {
        lineArtScene.AddItemsWithUndo(lineArtItems, QStringLiteral("Import outline image"));
        ctx.Check(lineArtScene.CanvasItemCount() == lineArtItems.size(), QStringLiteral("The curves join the canvas"));
        ctx.Check(lineArtUndo.count() == 1, QStringLiteral("The whole trace lands one undo record"));

        int thinStrokes = 0;
        for (CanvasItem* item : lineArtItems) {
            if (auto* stroke = dynamic_cast<CurveItem*>(item); stroke && qFuzzyCompare(stroke->StrokeWidth(), 1.0)) {
                ++thinStrokes;
            }
        }
        ctx.Check(thinStrokes == lineArtItems.size(), QStringLiteral("Every curve is 1 px wide"),
                  QStringLiteral("thin=%1 total=%2").arg(thinStrokes).arg(lineArtItems.size()));

        int linearStrokes = 0;
        for (CanvasItem* item : lineArtItems) {
            if (auto* stroke = dynamic_cast<CurveItem*>(item); stroke && stroke->IsPolyline()) {
                ++linearStrokes;
            }
        }
        ctx.Check(linearStrokes == lineArtItems.size(),
                  QStringLiteral("Outlines draw as polylines, corners stay square"));

        bool linearPersisted = false;
        if (auto* firstStroke = dynamic_cast<CurveItem*>(lineArtItems.constFirst())) {
            CurveItem reloadedStroke;
            reloadedStroke.FromJson(firstStroke->ToJson());
            linearPersisted = reloadedStroke.IsPolyline() && qFuzzyCompare(reloadedStroke.StrokeWidth(), 1.0);
        }
        ctx.Check(linearPersisted, QStringLiteral("Polyline outlines save and restore"));

        const QImage rendered = lineArtScene.RenderImage(QRectF(0.0, 0.0, 240.0, 160.0), 2.0);
        int inkPixels = 0;
        for (int y = 0; y < rendered.height(); ++y) {
            for (int x = 0; x < rendered.width(); ++x) {
                if (rendered.pixelColor(x, y).alpha() > 0) {
                    ++inkPixels;
                }
            }
        }
        ctx.Check(inkPixels > 1000, QStringLiteral("The curves are visible on the canvas"),
                  QStringLiteral("ink=%1").arg(inkPixels));

        const QString lineArtPath = QDir(ctx.workDirectory).filePath(QStringLiteral("lineart.png"));
        ctx.Check(rendered.save(lineArtPath), QStringLiteral("The traced render saves as PNG"), lineArtPath);
    }
    lineArtScene.SetUndoStack(nullptr);

    // 纯色图片没有可描的色块，应当明确报告而不是生成空图元。
    QImage flat(64, 64, QImage::Format_RGB32);
    flat.fill(Qt::white);
    const LineArtConverter::Result flatResult = LineArtConverter::Extract(flat);
    ctx.Check(!flatResult.ok && !flatResult.error.isEmpty(), QStringLiteral("A solid image yields no empty trace"),
              flatResult.error);

    // 相邻且颜色接近的两块，应该在合并参数打开时并成一条轮廓；参数为 0 时各自一条。
    QImage twin(320, 200, QImage::Format_RGB32);
    twin.fill(Qt::white);
    {
        QPainter painter(&twin);
        painter.setPen(Qt::NoPen);
        painter.fillRect(QRect(40, 40, 120, 120), QColor(200, 120, 60));
        painter.fillRect(QRect(160, 40, 120, 120), QColor(212, 132, 72));
    }
    LineArtConverter::Options splitOptions;
    splitOptions.adjacentMergeDistance = 0.0;
    // 关掉颜色聚类，让两块近似色先各自成为独立色块，才能单独验证相邻合并这一步。
    splitOptions.paletteMergeDistance = 0.0;
    const LineArtConverter::Result splitResult = LineArtConverter::Extract(twin, splitOptions);
    LineArtConverter::Options mergeOptions;
    mergeOptions.adjacentMergeDistance = 48.0;
    const LineArtConverter::Result mergeResult = LineArtConverter::Extract(twin, mergeOptions);
    ctx.Check(splitResult.ok && splitResult.outlines.size() == 2,
              QStringLiteral("With merging off, two close colours get separate outlines"),
              QStringLiteral("outlines=%1").arg(splitResult.outlines.size()));
    ctx.Check(mergeResult.ok && mergeResult.outlines.size() == 1,
              QStringLiteral("Adjacent close colours merge into one outline"),
              QStringLiteral("outlines=%1 regions=%2").arg(mergeResult.outlines.size()).arg(mergeResult.regionCount));
    if (mergeResult.outlines.size() == 1 && splitResult.outlines.size() == 2) {
        qreal splitSpan = 0.0;
        for (const LineArtConverter::Outline& outline : splitResult.outlines) {
            qreal maxX = 0.0;
            for (const QPointF& point : outline.points) {
                maxX = qMax(maxX, point.x());
            }
            splitSpan += maxX;
        }
        qreal mergedMaxX = 0.0;
        for (const QPointF& point : mergeResult.outlines.constFirst().points) {
            mergedMaxX = qMax(mergedMaxX, point.x());
        }
        ctx.Check(mergedMaxX > splitSpan / 2.0, QStringLiteral("The merged outline covers both patches"),
                  QStringLiteral("mergedMaxX=%1").arg(mergedMaxX));
    }

    // 颜色差得远的相邻色块不能被合并，否则真实边界会消失。
    QImage farTwin(320, 200, QImage::Format_RGB32);
    farTwin.fill(Qt::white);
    {
        QPainter painter(&farTwin);
        painter.setPen(Qt::NoPen);
        painter.fillRect(QRect(40, 40, 120, 120), QColor(200, 120, 60));
        painter.fillRect(QRect(160, 40, 120, 120), QColor(60, 90, 200));
    }
    const LineArtConverter::Result farResult = LineArtConverter::Extract(farTwin, mergeOptions);
    ctx.Check(farResult.ok && farResult.outlines.size() == 2, QStringLiteral("Distant colours never merge"),
              QStringLiteral("outlines=%1").arg(farResult.outlines.size()));

    // 渐变底色的图：色块很多，结果必须有界，不能把画布塞满。
    QImage gradient(400, 300, QImage::Format_RGB32);
    {
        QPainter painter(&gradient);
        QLinearGradient back(0.0, 0.0, 0.0, 300.0);
        back.setColorAt(0.0, QColor(QStringLiteral("#1E293B")));
        back.setColorAt(1.0, QColor(QStringLiteral("#64748B")));
        painter.fillRect(gradient.rect(), back);
        painter.setPen(Qt::NoPen);
        painter.setBrush(QColor(Qt::white));
        painter.drawEllipse(QPointF(140.0, 140.0), 60.0, 60.0);
        painter.setBrush(QColor(QStringLiteral("#F59E0B")));
        painter.drawRoundedRect(QRectF(230.0, 90.0, 120.0, 90.0), 12.0, 12.0);
    }
    // 色块数量上限已放开：旧上限是 1200 块，超过的也要全部描出来。
    QImage manyBlocks(640, 480, QImage::Format_RGB32);
    manyBlocks.fill(Qt::white);
    {
        QPainter painter(&manyBlocks);
        painter.setPen(Qt::NoPen);
        const QColor palette[] = {QColor(220, 60, 60), QColor(60, 90, 200), QColor(40, 160, 90), QColor(210, 180, 50)};
        for (int row = 0; row < 30; ++row) {
            for (int col = 0; col < 40; ++col) {
                painter.fillRect(QRect(col * 16 + 1, row * 16 + 1, 13, 13), palette[(row + col) % 4]);
            }
        }
    }
    const LineArtConverter::Result manyResult = LineArtConverter::Extract(manyBlocks);
    ctx.Check(manyResult.ok && !manyResult.truncated && manyResult.outlines.size() >= 1200,
              QStringLiteral("Beyond 1200 patches nothing is truncated"),
              QStringLiteral("outlines=%1 regions=%2 truncated=%3")
                  .arg(manyResult.outlines.size())
                  .arg(manyResult.regionCount)
                  .arg(manyResult.truncated ? 1 : 0));

    const LineArtConverter::Result gradientResult = LineArtConverter::Extract(gradient);
    ctx.Check(gradientResult.ok && !gradientResult.truncated && !gradientResult.outlines.isEmpty(),
              QStringLiteral("A gradient image is no longer truncated by count"),
              QStringLiteral("outlines=%1 regions=%2 truncated=%3")
                  .arg(gradientResult.outlines.size())
                  .arg(gradientResult.regionCount)
                  .arg(gradientResult.truncated ? 1 : 0));
    {
        CanvasScene gradientScene;
        gradientScene.ApplyCanvasSize(QSizeF(400.0, 300.0));
        QList<CanvasItem*> gradientItems;
        for (const LineArtConverter::Outline& outline : gradientResult.outlines) {
            auto* stroke = new CurveItem();
            stroke->SetStrokePoints(outline.points, outline.color, LineArtConverter::Options().strokeWidth, 0.0, true);
            gradientItems.append(stroke);
        }
        gradientScene.AddItemsWithUndo(gradientItems, QStringLiteral("Import outline image"));
        const QImage rendered = gradientScene.RenderImage(QRectF(0.0, 0.0, 400.0, 300.0), 1.5);
        rendered.save(QDir(ctx.workDirectory).filePath(QStringLiteral("lineart-gradient.png")));
    }

    // 导入图片线稿化：多笔轮廓默认合成一个组，组名与日志都记住源图片文件名。
    {
        QImage source(240, 160, QImage::Format_RGB32);
        source.fill(Qt::white);
        {
            QPainter painter(&source);
            painter.setPen(Qt::NoPen);
            painter.fillRect(QRect(24, 24, 80, 56), QColor(220, 60, 60));
            painter.fillRect(QRect(136, 72, 72, 64), QColor(60, 90, 200));
        }
        const QString sourcePath = QDir(ctx.workDirectory).filePath(QStringLiteral("outline-group-source.png"));
        ctx.Check(source.save(sourcePath), QStringLiteral("The grouping test can write its source image"), sourcePath);

        MainWindow window;
        CanvasScene* scene = window.Scene();
        const int countBefore = scene->CanvasItemCount();
        QUndoStack* undoStack = scene->UndoStack();
        const int undoBefore = undoStack ? undoStack->count() : 0;
        QSet<int> groupsBefore;
        for (int groupId : scene->GroupIds()) {
            groupsBefore.insert(groupId);
        }

        LogService::SetLevel(LogLevel::LOG_EVENT);
        const QString outlineLog =
            QDir(LogService::LogDirectory()).filePath(QStringLiteral("canvases/canvas-%1.log").arg(scene->LogUid()));
        QFile::remove(outlineLog);
        ImportExportController importer(&window);
        importer.ImportOutlineImageFile(sourcePath, LineArtConverter::Options());
        QApplication::processEvents();

        const int added = scene->CanvasItemCount() - countBefore;
        QList<int> newGroups;
        for (int groupId : scene->GroupIds()) {
            if (!groupsBefore.contains(groupId)) {
                newGroups.append(groupId);
            }
        }
        ctx.Check(added >= 2, QStringLiteral("Importing a trace creates several curve items"),
                  QStringLiteral("items=%1").arg(added));
        ctx.Check(newGroups.size() == 1, QStringLiteral("It creates exactly one group"),
                  QStringLiteral("groups=%1").arg(newGroups.size()));
        const int groupId = newGroups.size() == 1 ? newGroups.constFirst() : 0;
        ctx.Check(groupId > 0 && scene->GroupName(groupId) == QFileInfo(sourcePath).fileName() &&
                      scene->AllLeafItems(groupId).size() == added,
                  QStringLiteral("The group takes the file name and holds every outline"),
                  groupId > 0 ? scene->GroupName(groupId) : QStringLiteral("no group"));

        QString logText;
        if (QFile logFile(outlineLog); logFile.open(QIODevice::ReadOnly | QIODevice::Text)) {
            logText = QString::fromUtf8(logFile.readAll());
        }
        ctx.Check(logText.contains(QStringLiteral("Import outline image")) &&
                      logText.contains(QFileInfo(sourcePath).fileName()) &&
                      logText.contains(QStringLiteral("items=%1").arg(added)),
                  QStringLiteral("The log records the source file name"), logText);
        ctx.Check(undoStack && undoStack->count() == undoBefore + 1,
                  QStringLiteral("Import and grouping land one record"));
        if (undoStack) {
            undoStack->undo();
        }
        ctx.Check(scene->CanvasItemCount() == countBefore && newGroups.size() == 1 &&
                      !scene->GroupIds().contains(newGroups.constFirst()),
                  QStringLiteral("One undo removes both the curves and the new group"));
        QFile::remove(outlineLog);
        LogService::SetLevel(LogLevel::LOG_WARNING);
    }
}
