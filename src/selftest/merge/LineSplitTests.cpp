#include "canvas/CanvasView.h"
#include "items/CanvasItem.h"
#include "items/CanvasTypes.h"
#include "items/geometry/ShapePathBuilder.h"
#include "items/lines/ArcItem.h"
#include "items/lines/CurveItem.h"
#include "items/lines/SineItem.h"
#include "items/lines/StraightLineItem.h"
#include "items/polygon/PolygonItem.h"
#include "items/shapes/ShapeAbstractItem.h"
#include "items/shapes/ShapeFactory.h"
#include "ops/LineSplitOps.h"
#include "ops/LineSplitPieces.h"
#include "ops/MergeRegions.h"
#include "ops/PathRegions.h"
#include "scene/CanvasScene.h"
#include "selftest/core/SelfTestContext.h"
#include "selftest/core/SelftestEntries.h"
#include "selftest/core/SelftestHelpers.h"
#include "ui/mainwindow/MainWindow.h"
#include "ui/panels/properties/PropertiesPanel.h"

#include <QAction>
#include <QApplication>
#include <QPainterPath>
#include <QPointF>
#include <QToolButton>
#include <QUndoStack>
#include <QVector>
#include <QtMath>
#include <algorithm>
#include <limits>

namespace {

// 场景内所有图元的数量（切刀保留，碎片与被切图元都会被计数）。
int ItemCount(const CanvasScene& scene)
{
    return scene.CanvasItemCount();
}

} // namespace

void selftest::RunLineSplitTests(Context& ctx)
{
    // 参与者规则：≥1 个填充图元 + 恰好 1 条线类切刀。
    {
        CanvasScene scene;
        scene.ApplyCanvasSize(QSizeF(800.0, 600.0));
        scene.SetMode(ToolMode::EDIT);
        QUndoStack undo;
        scene.SetUndoStack(&undo);

        auto* rect = ShapeFactory::Create(ShapeType::RECTANGLE);
        rect->SetContentSize(QSizeF(180.0, 120.0));
        scene.AddItemsWithUndo({rect}, QStringLiteral("Add rect"));

        scene.clearSelection();
        rect->setSelected(true);
        ctx.Check(!LineSplitOps::Supports(&scene), QStringLiteral("No split without a knife"));

        // 切刀是曲线族的直线：两端落在画布内，水平横穿矩形中部。
        auto* knife = new StraightLineItem();
        knife->SetEndpoints(QPointF(100.0, 210.0), QPointF(300.0, 210.0), QColor(QStringLiteral("#1E293B")), 2.0);
        scene.AddItemsWithUndo({knife}, QStringLiteral("Add knife"));

        scene.clearSelection();
        rect->setSelected(true);
        knife->setSelected(true);
        ctx.Check(LineSplitOps::Supports(&scene), QStringLiteral("A fill item plus a straight knife enables it"));

        auto* secondRect = ShapeFactory::Create(ShapeType::RECTANGLE);
        secondRect->SetContentSize(QSizeF(80.0, 80.0));
        scene.AddItemsWithUndo({secondRect}, QStringLiteral("Add second rect"));
        scene.clearSelection();
        rect->setSelected(true);
        secondRect->setSelected(true);
        ctx.Check(!LineSplitOps::Supports(&scene), QStringLiteral("A fill item without a knife does not"));
        secondRect->setSelected(false);
    }

    // 直线切矩形：上下两块多边形，切刀保留，一次撤销还原。
    {
        CanvasScene scene;
        scene.ApplyCanvasSize(QSizeF(800.0, 600.0));
        scene.SetMode(ToolMode::EDIT);
        QUndoStack undo;
        scene.SetUndoStack(&undo);

        auto* rect = ShapeFactory::Create(ShapeType::RECTANGLE);
        rect->SetContentSize(QSizeF(180.0, 120.0));
        rect->setPos(QPointF(110.0, 150.0));
        rect->SetFill(QColor(QStringLiteral("#2563EB")), FillStyle::SOLID);
        scene.AddItemsWithUndo({rect}, QStringLiteral("Add rect"));
        auto* knife = new StraightLineItem();
        knife->SetEndpoints(QPointF(100.0, 210.0), QPointF(300.0, 210.0), QColor(QStringLiteral("#1E293B")), 2.0);
        scene.AddItemsWithUndo({knife}, QStringLiteral("Add knife"));

        scene.clearSelection();
        rect->setSelected(true);
        knife->setSelected(true);
        const int before = ItemCount(scene);
        ctx.Check(LineSplitOps::Apply(&scene, QStringLiteral("Split along line")),
                  QStringLiteral("A straight knife splits the rectangle"));
        const int after = ItemCount(scene);
        ctx.Check(after == before + 1, QStringLiteral("The knife stays and two pieces appear"),
                  QStringLiteral("before=%1 after=%2").arg(before).arg(after));

        // 碎片样式沿用被切图元，且刚好两块、互不重叠。
        QList<PolygonItem*> fragments;
        int knifeCount = 0;
        for (CanvasItem* item : scene.CanvasItems()) {
            if (auto* composite = dynamic_cast<PolygonItem*>(item)) {
                fragments.append(composite);
            } else if (dynamic_cast<StraightLineItem*>(item)) {
                ++knifeCount;
            }
        }
        ctx.Check(fragments.size() == 2 && knifeCount == 1,
                  QStringLiteral("The rectangle splits in two and the knife remains"),
                  QStringLiteral("fragments=%1 knives=%2").arg(fragments.size()).arg(knifeCount));
        qreal areaSum = 0.0;
        bool stylesOk = fragments.size() == 2;
        for (const PolygonItem* fragment : fragments) {
            const PolygonItem::Layer& layer = fragment->Layers().constFirst();
            stylesOk = stylesOk && layer.fill == QColor(QStringLiteral("#2563EB")) &&
                       layer.role == PolygonItem::LayerRole::FILLED_AREA && fragment->fillStyle() == FillStyle::SOLID;
            const QRectF bounds = layer.path.boundingRect();
            areaSum += bounds.width() * bounds.height();
        }
        ctx.Check(stylesOk, QStringLiteral("Pieces keep the fill color and style"));
        // 包围盒面积按切刀带厚度各让出一条：容差覆盖刀带宽度 × 边长。
        ctx.Check(qAbs(areaSum - 180.0 * 120.0) < 600.0,
                  QStringLiteral("The piece areas add up to the original (knife band counted)"),
                  QStringLiteral("area=%1").arg(areaSum));
        ctx.Check(fragments.at(0)->isSelected() && fragments.at(1)->isSelected(),
                  QStringLiteral("The pieces end up selected"));

        // 需求 11：碎片轮廓按闭合子路径描边，收尾边不能缺。
        bool closureOk = fragments.size() == 2;
        for (const PolygonItem* fragment : fragments) {
            const QPainterPath& piece = fragment->Layers().constFirst().path;
            const QPainterPath closed = PolygonItem::ClosedSubpaths(piece);
            closureOk = closureOk && closed.elementCount() >= piece.elementCount();
            // 闭合后的路径终点回到子路径起点：首元素与最后一个绘制元素重合。
            const QPointF first = closed.elementAt(0);
            const QPointF last = closed.elementAt(closed.elementCount() - 1);
            closureOk = closureOk && qFuzzyCompare(first.x(), last.x()) && qFuzzyCompare(first.y(), last.y());
        }
        ctx.Check(closureOk, QStringLiteral("Every sub-path of a piece closes explicitly"));

        // 需求 12：选中填充图元 + 切刀时，编辑图元面板也展开分割按钮（6 项都可见）。
        {
            MainWindow window;
            window.show();
            QApplication::processEvents();
            window.InsertShape(ShapeType::RECTANGLE);
            window.InsertCurve(LineGlyph::STRAIGHT);
            CanvasScene* mainScene = window.findChild<CanvasScene*>();
            QList<CanvasItem*> items = mainScene->CanvasItems();
            mainScene->clearSelection();
            for (CanvasItem* item : items) {
                item->setSelected(true);
            }
            mainScene->update();
            if (auto* dockPanel = window.findChild<PropertiesPanel*>()) {
                dockPanel->Refresh();
                QApplication::processEvents();
                const QList<QToolButton*> morphButtons =
                    dockPanel->findChildren<QToolButton*>(QStringLiteral("ItemMorphButton"));
                int visibleMorph = 0;
                for (const QToolButton* button : morphButtons) {
                    if (button->isVisible()) {
                        ++visibleMorph;
                    }
                }
                // 矩形 + 直线只有分割可用：6 颗按钮里只有最后一颗（分割）可见。
                ctx.Check(morphButtons.size() == 6 && visibleMorph == 1 && morphButtons.last()->isVisible(),
                          QStringLiteral("Selecting a fill item and a knife exposes the split button"),
                          QStringLiteral("total=%1 visible=%2").arg(morphButtons.size()).arg(visibleMorph));
            } else {
                ctx.Check(false, QStringLiteral("The item edit panel exists"));
            }
        }

        undo.undo();
        ctx.Check(ItemCount(scene) == before, QStringLiteral("One undo restores the rectangle and the knife"));
        undo.redo();
        ctx.Check(ItemCount(scene) == after, QStringLiteral("Redo restores the split"));
    }

    // 需求 23：真机流程复现——画笔曲线 + 矩形双选时，分割动作必须使能。
    {
        MainWindow window;
        window.show();
        QApplication::processEvents();
        window.InsertShape(ShapeType::RECTANGLE);
        CanvasView* view = window.View();
        // 画一条横穿矩形本体的画笔曲线（起终点在矩形两侧之外）。
        const QRectF rectBounds = window.Scene()->CanvasItems().constFirst()->SceneContentRect();
        const QPointF crossStart = rectBounds.center() + QPointF(-rectBounds.width(), 0.0);
        view->SetMode(ToolMode::BRUSH);
        // 拖拽点按场景坐标换算：窗口适配缩放很小（约 0.22），直接用视图像素偏移会
        // 把抖动放大成几十个场景单位，曲线跑到矩形上沿去，后面的点选必然被它抢走。
        const QPoint brushStart = view->mapFromScene(crossStart);
        SendMouseEvent(view->viewport(), QEvent::MouseButtonPress, brushStart, Qt::LeftButton, Qt::LeftButton);
        // 折线/曲线的判定看屏幕像素上的起伏，抖动幅度必须按场景尺寸给足，
        // 否则面板缩窄导致适配缩放变化时，同一段抖动会被判成直线而不是画笔曲线。
        const qreal jitter = qMax(20.0, rectBounds.height() * 0.3);
        for (int i = 1; i <= 8; ++i) {
            const QPointF scenePoint(crossStart.x() + i * (rectBounds.width() / 4.0),
                                     crossStart.y() + (i % 2 == 0 ? jitter : -jitter));
            SendMouseEvent(view->viewport(), QEvent::MouseMove, view->mapFromScene(scenePoint), Qt::NoButton,
                           Qt::LeftButton);
        }
        const QPoint brushEnd =
            view->mapFromScene(QPointF(crossStart.x() + rectBounds.width() * 2.0, crossStart.y() + 6.0));
        SendMouseEvent(view->viewport(), QEvent::MouseButtonRelease, brushEnd, Qt::LeftButton, Qt::NoButton);
        QApplication::processEvents();
        view->SetMode(ToolMode::EDIT);
        QApplication::processEvents();

        CanvasScene* mainScene = window.findChild<CanvasScene*>();
        mainScene->clearSelection();
        QApplication::processEvents();
        // 按真机操作路径选择：先点选矩形（取角落，避开横穿曲线的命中容差带），
        // 再 Ctrl+点选画笔曲线的顶点，两个图元必须同时处于选中状态。
        const QPoint rectClick = view->mapFromScene(QPointF(rectBounds.left() + 12.0, rectBounds.top() + 12.0));
        SendMouseEvent(view->viewport(), QEvent::MouseButtonPress, rectClick, Qt::LeftButton, Qt::LeftButton);
        SendMouseEvent(view->viewport(), QEvent::MouseButtonRelease, rectClick, Qt::LeftButton, Qt::NoButton);
        QApplication::processEvents();
        {
            const QList<CanvasItem*> selected = mainScene->SelectedCanvasItems();
            ctx.Check(selected.size() == 1 && dynamic_cast<ShapeAbstractItem*>(selected.value(0)) != nullptr,
                      QStringLiteral("Clicking inside the rectangle selects only it"),
                      QStringLiteral("size=%1").arg(selected.size()));
        }
        // Ctrl+点选落在曲线自己的采样点上：缩放很小，按几何估算的点容易偏出命中带。
        CurveItem* curveItem = nullptr;
        for (CanvasItem* item : mainScene->CanvasItems()) {
            if (auto* curve = dynamic_cast<CurveItem*>(item)) {
                curveItem = curve;
            }
        }
        const QVector<QPointF> strokePoints = curveItem ? curveItem->StrokePoints() : QVector<QPointF>();
        // StrokePoints 是图元本地坐标，必须经 mapToScene 折算，否则会偏出图元本体。
        const QPointF curveScenePos =
            strokePoints.isEmpty() ? crossStart : curveItem->mapToScene(strokePoints.at(strokePoints.size() / 2));
        const QPoint curveClick = view->mapFromScene(curveScenePos);
        QStringList hitTypes;
        for (QGraphicsItem* graphicsItem : mainScene->items(view->mapToScene(curveClick))) {
            if (auto* canvasItem = qgraphicsitem_cast<CanvasItem*>(graphicsItem)) {
                hitTypes.append(QString::fromLatin1(canvasItem->metaObject()->className()));
            }
        }
        SendMouseEvent(view->viewport(), QEvent::MouseButtonPress, curveClick, Qt::LeftButton, Qt::LeftButton,
                       Qt::ControlModifier);
        QApplication::processEvents();
        {
            const QList<CanvasItem*> pressed = mainScene->SelectedCanvasItems();
            QGraphicsItem* grabber = mainScene->mouseGrabberItem();
            ctx.Check(pressed.size() == 2, QStringLiteral("Ctrl press selects the rectangle and the curve together"),
                      QStringLiteral("grabber=%1 pressed=%2 click=%3,%4 hits=%5")
                          .arg(grabber && grabber->toGraphicsObject()
                                   ? QString::fromLatin1(grabber->toGraphicsObject()->metaObject()->className())
                                   : QStringLiteral("-"))
                          .arg(pressed.size())
                          .arg(curveClick.x())
                          .arg(curveClick.y())
                          .arg(hitTypes.join(QLatin1Char(' '))));
        }
        SendMouseEvent(view->viewport(), QEvent::MouseButtonRelease, curveClick, Qt::LeftButton, Qt::NoButton,
                       Qt::ControlModifier);
        QApplication::processEvents();
        {
            const QList<CanvasItem*> selected = mainScene->SelectedCanvasItems();
            const bool hasShape = std::any_of(selected.cbegin(), selected.cend(), [](CanvasItem* item) {
                return dynamic_cast<ShapeAbstractItem*>(item) != nullptr;
            });
            const bool hasCurve = std::any_of(selected.cbegin(), selected.cend(), [](CanvasItem* item) {
                return dynamic_cast<CurveItem*>(item) != nullptr;
            });
            QString detail = QStringLiteral("size=%1 types=").arg(selected.size());
            for (CanvasItem* item : selected) {
                detail += QString::fromLatin1(item->metaObject()->className()) + QLatin1Char(' ');
            }
            ctx.Check(selected.size() == 2 && hasShape && hasCurve, QStringLiteral("On release both stay selected"),
                      detail);
        }
        ctx.Check(LineSplitOps::Supports(mainScene),
                  QStringLiteral("A rectangle plus brush curve enables the split check"),
                  QStringLiteral("items=%1").arg(mainScene->CanvasItemCount()));
        QAction* splitAction = nullptr;
        for (QAction* action : window.findChildren<QAction*>()) {
            if (action->property("lineSplitAction").toBool()) {
                splitAction = action;
            }
        }
        ctx.Check(splitAction && splitAction->isEnabled(),
                  QStringLiteral("The split action enables after the pair selection"),
                  splitAction ? QStringLiteral("enabled=%1").arg(splitAction->isEnabled()) : QStringLiteral("missing"));
        // 再验证整条链路能真正执行切分：画笔曲线必须穿过矩形本体。
        ctx.Check(LineSplitOps::Apply(mainScene, QStringLiteral("Split along line")),
                  QStringLiteral("A brush curve splits the rectangle"));
    }

    // 曲线切椭圆：中心线延伸后同样分成两块。
    {
        CanvasScene scene;
        scene.ApplyCanvasSize(QSizeF(800.0, 600.0));
        scene.SetMode(ToolMode::EDIT);
        QUndoStack undo;
        scene.SetUndoStack(&undo);

        auto* ellipse = ShapeFactory::Create(ShapeType::ELLIPSE);
        ellipse->SetContentSize(QSizeF(160.0, 120.0));
        ellipse->setPos(QPointF(120.0, 180.0));
        scene.AddItemsWithUndo({ellipse}, QStringLiteral("Add ellipse"));
        auto* curve = new CurveItem();
        curve->SetStrokePoints({QPointF(100.0, 240.0), QPointF(280.0, 240.0)}, QColor(QStringLiteral("#334155")), 3.0);
        scene.AddItemsWithUndo({curve}, QStringLiteral("Add curve"));

        scene.clearSelection();
        ellipse->setSelected(true);
        curve->setSelected(true);
        ctx.Check(LineSplitOps::Supports(&scene), QStringLiteral("A curve works as a knife"));
        ctx.Check(LineSplitOps::Apply(&scene, QStringLiteral("Split along line")),
                  QStringLiteral("A curve splits the ellipse"));

        int fragments = 0;
        for (CanvasItem* item : scene.CanvasItems()) {
            if (dynamic_cast<PolygonItem*>(item)) {
                ++fragments;
            }
        }
        ctx.Check(fragments == 2, QStringLiteral("The ellipse splits in two"),
                  QStringLiteral("fragments=%1").arg(fragments));
    }

    // 需求 21：弯曲曲线按完整轨迹切分，切口贴合曲线走向而不是端点连线。
    {
        CanvasScene scene;
        scene.ApplyCanvasSize(QSizeF(800.0, 600.0));
        scene.SetMode(ToolMode::EDIT);
        QUndoStack undo;
        scene.SetUndoStack(&undo);

        auto* rect = ShapeFactory::Create(ShapeType::RECTANGLE);
        rect->SetContentSize(QSizeF(200.0, 200.0));
        rect->setPos(QPointF(110.0, 150.0));
        scene.AddItemsWithUndo({rect}, QStringLiteral("Add rect"));
        // 下凹的曲线：从矩形左缘进入、中部下探到 y≈300、右缘出去；
        // 端点连线（y≈200 的水平线）与轨迹明显不同。
        auto* curve = new CurveItem();
        curve->SetStrokePoints({QPointF(80.0, 200.0), QPointF(200.0, 300.0), QPointF(320.0, 200.0)},
                               QColor(QStringLiteral("#334155")), 4.0);
        scene.AddItemsWithUndo({curve}, QStringLiteral("Add curve"));

        scene.clearSelection();
        rect->setSelected(true);
        curve->setSelected(true);
        ctx.Check(LineSplitOps::Supports(&scene), QStringLiteral("A bent curve works as a knife"));
        ctx.Check(LineSplitOps::Apply(&scene, QStringLiteral("Split along line")),
                  QStringLiteral("A bent curve splits the rectangle along its path"));

        int fragments = 0;
        bool upperFound = false;
        bool lowerFound = false;
        for (CanvasItem* item : scene.CanvasItems()) {
            if (auto* fragment = dynamic_cast<PolygonItem*>(item)) {
                ++fragments;
                const QPainterPath painted =
                    fragment->mapToScene(fragment->MapLayerPath(fragment->Layers().constFirst().path));
                upperFound = upperFound || painted.contains(QPointF(200.0, 160.0));
                lowerFound = lowerFound || painted.contains(QPointF(200.0, 340.0));
            }
        }
        ctx.Check(fragments == 2, QStringLiteral("The rectangle splits in two"),
                  QStringLiteral("fragments=%1").arg(fragments));
        ctx.Check(upperFound && lowerFound,
                  QStringLiteral("The cut follows the curve path (upper and lower pieces sit along it)"),
                  QStringLiteral("upper=%1 lower=%2").arg(upperFound).arg(lowerFound));
    }

    // 需求 29：弧线由椭圆类派生几何、由曲线类派生行为，无填充区域归类为线条
    // ——与矩形双选时分割可用，并按弧线轨迹（而非端点连线）切分。
    {
        CanvasScene scene;
        scene.ApplyCanvasSize(QSizeF(800.0, 600.0));
        scene.SetMode(ToolMode::EDIT);
        QUndoStack undo;
        scene.SetUndoStack(&undo);

        auto* rect = ShapeFactory::Create(ShapeType::RECTANGLE);
        rect->SetContentSize(QSizeF(128.0, 128.0));
        rect->setPos(QPointF(500.0, 500.0));
        scene.AddItemsWithUndo({rect}, QStringLiteral("Add rect"));
        // 半椭圆弧：两端落在矩形左右两缘之外，弧底从矩形下部横穿。
        auto* arc = new ArcItem();
        arc->SetArcGeometry(QPointF(430.0, 550.0), QSizeF(268.0, 40.0), 0.0, 180.0, QColor(QStringLiteral("#1E293B")),
                            2.0);
        scene.AddItemsWithUndo({arc}, QStringLiteral("Add arc"));

        scene.clearSelection();
        rect->setSelected(true);
        arc->setSelected(true);
        ctx.Check(LineSplitOps::Supports(&scene), QStringLiteral("A rectangle plus arc enables the split check"));
        ctx.Check(LineSplitOps::Apply(&scene, QStringLiteral("Split along line")),
                  QStringLiteral("An arc splits the rectangle along its path"));

        int fragments = 0;
        for (CanvasItem* item : scene.CanvasItems()) {
            if (dynamic_cast<PolygonItem*>(item)) {
                ++fragments;
            }
        }
        ctx.Check(fragments == 2, QStringLiteral("The rectangle splits in two"),
                  QStringLiteral("fragments=%1").arg(fragments));
    }

    // 正弦波是曲线族里的一员：与矩形双选时同样按轨迹切分。
    {
        CanvasScene scene;
        scene.ApplyCanvasSize(QSizeF(1536.0, 1024.0));
        QUndoStack undo;
        scene.SetUndoStack(&undo);
        // 判定与切分都要求编辑模式（isItemEditable 只看模式与图层状态）。
        scene.SetMode(ToolMode::EDIT);
        auto* sine = new SineItem();
        sine->SetWaveGeometry(QPointF(300.0, 200.0), QSizeF(128.0, 40.0), QColor(QStringLiteral("#111827")), 4.0);
        scene.AddItemsWithUndo({sine}, QStringLiteral("Add sine"));

        auto* rect = ShapeFactory::Create(ShapeType::RECTANGLE);
        rect->SetContentSize(QSizeF(80.0, 60.0));
        rect->setPos(QPointF(320.0, 190.0));
        scene.AddItemsWithUndo({rect}, QStringLiteral("Add rect"));
        scene.clearSelection();
        rect->setSelected(true);
        sine->setSelected(true);
        ctx.Check(LineSplitOps::Supports(&scene), QStringLiteral("A sine wave works as a knife"));
    }

    // 需求 21：曲线刀线未穿过填充图形（整条落在内部）时不切分。
    {
        CanvasScene scene;
        scene.ApplyCanvasSize(QSizeF(800.0, 600.0));
        scene.SetMode(ToolMode::EDIT);
        QUndoStack undo;
        scene.SetUndoStack(&undo);

        auto* rect = ShapeFactory::Create(ShapeType::RECTANGLE);
        rect->SetContentSize(QSizeF(200.0, 200.0));
        rect->setPos(QPointF(110.0, 150.0));
        scene.AddItemsWithUndo({rect}, QStringLiteral("Add rect"));
        auto* curve = new CurveItem();
        curve->SetStrokePoints({QPointF(150.0, 200.0), QPointF(200.0, 260.0), QPointF(250.0, 200.0)},
                               QColor(QStringLiteral("#334155")), 4.0);
        scene.AddItemsWithUndo({curve}, QStringLiteral("Add curve"));

        scene.clearSelection();
        rect->setSelected(true);
        curve->setSelected(true);
        ctx.Check(!LineSplitOps::Apply(&scene, QStringLiteral("Split along line")),
                  QStringLiteral("An inner curve does not split a fill shape"));
        bool originalKept = false;
        for (CanvasItem* item : scene.CanvasItems()) {
            if (auto* shape = dynamic_cast<ShapeAbstractItem*>(item)) {
                originalKept = originalKept || shape == rect;
            }
        }
        ctx.Check(originalKept, QStringLiteral("The original stays when nothing is cut"));
    }

    // 刀线没碰到填充图形：不入栈、场景不变。
    {
        CanvasScene scene;
        scene.ApplyCanvasSize(QSizeF(800.0, 600.0));
        scene.SetMode(ToolMode::EDIT);
        QUndoStack undo;
        scene.SetUndoStack(&undo);

        auto* rect = ShapeFactory::Create(ShapeType::RECTANGLE);
        rect->SetContentSize(QSizeF(120.0, 90.0));
        rect->setPos(QPointF(110.0, 150.0));
        scene.AddItemsWithUndo({rect}, QStringLiteral("Add rect"));
        auto* knife = new StraightLineItem();
        knife->SetEndpoints(QPointF(90.0, 300.0), QPointF(250.0, 300.0), QColor(QStringLiteral("#1E293B")), 2.0);
        scene.AddItemsWithUndo({knife}, QStringLiteral("Add knife"));

        scene.clearSelection();
        rect->setSelected(true);
        knife->setSelected(true);
        const int before = ItemCount(scene);
        const int undoCount = undo.count();
        ctx.Check(!LineSplitOps::Apply(&scene, QStringLiteral("Split along line")),
                  QStringLiteral("A knife that misses the fill shape reports failure"));
        ctx.Check(ItemCount(scene) == before && undo.count() == undoCount,
                  QStringLiteral("An empty cut leaves no items and no records"),
                  QStringLiteral("items=%1 undo=%2").arg(ItemCount(scene)).arg(undo.count()));
    }

    // 需求 25：左花括号分割波形旗帜时出现多余的奇怪色块。复现两种真机摆放：
    // A. 括号比旗面高、尖端探出旗面左缘；B. 按默认插入尺寸 42×128 与旗面
    // 128×86 中心层叠（真机默认插入即此摆放）。统计每块碎片的包围盒。
    const struct Arrangement {
        const char* label;
        QRectF flagRect;
        QRectF braceRect;
    } arrangements[] = {
        {"A-tip-outside", QRectF(300.0, 260.0, 128.0, 86.0), QRectF(280.0, 220.0, 110.0, 170.0)},
        {"B-default-cascade", QRectF(722.0, 487.0, 128.0, 86.0), QRectF(747.0, 448.0, 42.0, 128.0)},
    };
    for (const Arrangement& arrangement : arrangements) {
        CanvasScene scene;
        scene.ApplyCanvasSize(QSizeF(1536.0, 1024.0));
        scene.SetMode(ToolMode::EDIT);
        QUndoStack undo;
        scene.SetUndoStack(&undo);

        auto* flag = ShapeFactory::Create(ShapeType::FLAG_WAVE);
        flag->SetContentSize(arrangement.flagRect.size());
        flag->setPos(arrangement.flagRect.topLeft());
        scene.AddItemsWithUndo({flag}, QStringLiteral("Add flag"));

        auto* brace = new CurveItem();
        {
            const QPainterPath braceShape = ShapePathBuilder::BracePath(
                QRectF(0.0, 0.0, arrangement.braceRect.width(), arrangement.braceRect.height()));
            QVector<QPointF> points;
            points.reserve(49);
            for (int i = 0; i <= 48; ++i) {
                points.append(arrangement.braceRect.topLeft() + braceShape.pointAtPercent(qreal(i) / qreal(48)));
            }
            brace->SetStrokePoints(points, QColor(QStringLiteral("#334155")), 4.0);
        }
        scene.AddItemsWithUndo({brace}, QStringLiteral("Add brace"));

        scene.clearSelection();
        flag->setSelected(true);
        brace->setSelected(true);
        ctx.Check(LineSplitOps::Supports(&scene), QStringLiteral("A wave flag plus brace enables the split"));
        ctx.Check(LineSplitOps::Apply(&scene, QStringLiteral("Split along line")),
                  QStringLiteral("A brace splits the wave flag"));

        // 需求 25：布尔减法在条带与波面近切线处会留下面积趋近 0 的退化碎屑，
        // 之前单独成图元渲染成孤立的“奇怪色块”。修复后所有碎片都是真实碎块。
        int fragments = 0;
        qreal minArea = std::numeric_limits<qreal>::max();
        QString geometry;
        for (CanvasItem* item : scene.CanvasItems()) {
            if (auto* fragment = dynamic_cast<PolygonItem*>(item)) {
                ++fragments;
                const QPainterPath painted =
                    fragment->mapToScene(fragment->MapLayerPath(fragment->Layers().constFirst().path));
                const qreal fillArea = PathRegions::Area(painted);
                minArea = qMin(minArea, fillArea);
                const QRectF bounds = painted.boundingRect().normalized();
                geometry += QStringLiteral("[area=%1 bbox=%2x%3]")
                                .arg(QString::number(fillArea, 'f', 1))
                                .arg(QString::number(bounds.width(), 'f', 1))
                                .arg(QString::number(bounds.height(), 'f', 1));
            }
        }
        ctx.Check(fragments >= 2, QStringLiteral("Req 25-%1: the brace cuts real pieces").arg(arrangement.label),
                  QStringLiteral("fragments=%1 minArea=%2 %3").arg(fragments).arg(minArea, 0, 'f', 1).arg(geometry));
        ctx.Check(minArea >= 16.0, QStringLiteral("Req 25-%1: no degenerate slivers remain").arg(arrangement.label),
                  QStringLiteral("minArea=%1").arg(minArea, 0, 'f', 1));
    }

    // §5.4：线条分割以原始连续块数与刀线相交判定是否替换；切后填充不得超出原始填充区。
    {
        auto rectPath = [](qreal x, qreal y, qreal w, qreal h) {
            QPainterPath path;
            path.addRect(QRectF(x, y, w, h));
            return path;
        };
        // 原始图元本身由两块互不相连区域组成：记录原始块数，刀线未相交时不误判为被切开。
        const QPainterPath composite = rectPath(0, 0, 40, 40).united(rectPath(100, 0, 40, 40));
        const int originalBlocks = PathRegions::SplitDisjoint(composite).size();
        ctx.Check(originalBlocks == 2, QStringLiteral("A multi-block composite records its original block count"),
                  QStringLiteral("blocks=%1").arg(originalBlocks));

        // 切后碎片落在原始填充区内：允许掩膜校验通过。
        const QPainterPath target = rectPath(0, 0, 100, 100);
        const QPainterPath leftPiece = rectPath(0, 0, 40, 100);
        const QPainterPath rightPiece = rectPath(60, 0, 40, 100);
        const QPainterPath splitFill = leftPiece.united(rightPiece);
        ctx.Check(MergeRegions::FillWithinMask(splitFill, target),
                  QStringLiteral("Split results stay inside the original fill area"));
    }

    // 需求 26：线条也能被线条切——先选为底、后选当刀；刀本身不被消耗。
    {
        CanvasScene scene;
        scene.ApplyCanvasSize(QSizeF(800.0, 600.0));
        scene.SetMode(ToolMode::EDIT);
        QUndoStack undo;
        scene.SetUndoStack(&undo);

        auto* base = new StraightLineItem();
        base->SetEndpoints(QPointF(100.0, 200.0), QPointF(500.0, 200.0), QColor(QStringLiteral("#1E293B")), 2.0);
        scene.AddItemsWithUndo({base}, QStringLiteral("Add line"));
        auto* knife = new StraightLineItem();
        knife->SetEndpoints(QPointF(300.0, 120.0), QPointF(300.0, 280.0), QColor(QStringLiteral("#0F172A")), 2.0);
        scene.AddItemsWithUndo({knife}, QStringLiteral("Add knife"));

        scene.clearSelection();
        base->setSelected(true);
        knife->setSelected(true);
        ctx.Check(LineSplitOps::Supports(&scene), QStringLiteral("A line selected last works as the knife"));

        // 渲染口径的中心线（内容尺寸缩放后的实际笔迹），与分割用的几何同一条链。
        const QVector<QPointF> baseCenterline = LineSplitPieces::ScenePolyline(base);
        const qreal baseY = baseCenterline.constFirst().y();
        const qreal knifeX = LineSplitPieces::ScenePolyline(knife).constFirst().x();
        const int before = ItemCount(scene);
        const int undoCount = undo.count();
        ctx.Check(LineSplitOps::Apply(&scene, QStringLiteral("Split along line")),
                  QStringLiteral("A line knife cuts another line"));

        int straights = 0;
        QVector<QPointF> ends;
        QVector<QPointF> starts;
        bool knifeKept = false;
        bool baseKept = false;
        QString geometry;
        for (CanvasItem* item : scene.CanvasItems()) {
            auto* line = dynamic_cast<StraightLineItem*>(item);
            if (!line) {
                continue;
            }
            ++straights;
            knifeKept = knifeKept || line == knife;
            baseKept = baseKept || line == base;
            if (line == knife) {
                continue; // 刀本身不参与端点统计
            }
            const QVector<QPointF> centerline = LineSplitPieces::ScenePolyline(line);
            if (centerline.size() < 2) {
                continue;
            }
            starts.append(centerline.constFirst());
            ends.append(centerline.constLast());
            geometry += QStringLiteral("[%1,%2-%3,%4]")
                            .arg(centerline.constFirst().x(), 0, 'f', 1)
                            .arg(centerline.constFirst().y(), 0, 'f', 1)
                            .arg(centerline.constLast().x(), 0, 'f', 1)
                            .arg(centerline.constLast().y(), 0, 'f', 1);
        }
        ctx.Check(!baseKept && knifeKept && straights == 3,
                  QStringLiteral("The cut line becomes two segments and the knife stays"), geometry);

        // 两段的收尾在切口处相接，且落在刀线上；外端仍是原来的两个端点。
        int meetingEnds = 0;
        int outerEnds = 0;
        for (const QPointF& point : ends + starts) {
            if (qAbs(point.x() - knifeX) <= 1.0) {
                ++meetingEnds;
            }
            if (qAbs(point.x() - baseCenterline.constFirst().x()) <= 1.0 ||
                qAbs(point.x() - baseCenterline.constLast().x()) <= 1.0) {
                ++outerEnds;
            }
        }
        ctx.Check(meetingEnds == 2, QStringLiteral("Both segments end at the crossing point"), geometry);
        ctx.Check(outerEnds == 2 && qAbs(baseY - ends.constLast().y()) <= 2.0,
                  QStringLiteral("The outer ends keep the original line position"), geometry);
        ctx.Check(ItemCount(scene) == before + 1 && undo.count() == undoCount + 1,
                  QStringLiteral("One undo record covers the whole line cut"),
                  QStringLiteral("items=%1 undo=%2").arg(ItemCount(scene)).arg(undo.count()));

        // 反选顺序：先选刀、后选被切线，刀的角色随之互换。
        undo.undo();
        scene.clearSelection();
        knife->setSelected(true);
        base->setSelected(true);
        ctx.Check(LineSplitOps::Apply(&scene, QStringLiteral("Split along line")),
                  QStringLiteral("The later selection always becomes the knife"));
        int cutLines = 0;
        bool horizontalKept = false;
        for (CanvasItem* item : scene.CanvasItems()) {
            auto* line = dynamic_cast<StraightLineItem*>(item);
            if (!line) {
                continue;
            }
            ++cutLines;
            const QVector<QPointF> centerline = LineSplitPieces::ScenePolyline(line);
            if (centerline.size() < 2) {
                continue;
            }
            horizontalKept = horizontalKept || qAbs(centerline.constFirst().x() - 100.0) <= 2.0 ||
                             qAbs(centerline.constLast().x() - 500.0) <= 2.0;
        }
        ctx.Check(cutLines == 3 && horizontalKept,
                  QStringLiteral("Reversing the order cuts the other line and keeps the long one"),
                  QString::number(cutLines));
        undo.undo();
        ctx.Check(ItemCount(scene) == before, QStringLiteral("Undo restores both original lines"));
    }

    // 需求 26：手绘曲线同样可以被直线刀切断，刀保持完整。
    {
        CanvasScene scene;
        scene.ApplyCanvasSize(QSizeF(800.0, 600.0));
        scene.SetMode(ToolMode::EDIT);
        QUndoStack undo;
        scene.SetUndoStack(&undo);

        auto* curve = new CurveItem();
        curve->SetStrokePoints({QPointF(100.0, 300.0), QPointF(200.0, 320.0), QPointF(300.0, 300.0),
                                QPointF(400.0, 280.0), QPointF(500.0, 300.0)},
                               QColor(QStringLiteral("#1E293B")), 3.0, 0.0);
        scene.AddItemsWithUndo({curve}, QStringLiteral("Add curve"));
        auto* knife = new StraightLineItem();
        knife->SetEndpoints(QPointF(300.0, 200.0), QPointF(300.0, 400.0), QColor(QStringLiteral("#0F172A")), 2.0);
        scene.AddItemsWithUndo({knife}, QStringLiteral("Add knife"));

        scene.clearSelection();
        curve->setSelected(true);
        knife->setSelected(true);
        ctx.Check(LineSplitOps::Supports(&scene), QStringLiteral("A curve is a valid cut target"));
        ctx.Check(LineSplitOps::Apply(&scene, QStringLiteral("Split along line")),
                  QStringLiteral("A line knife cuts a curve"));

        int curves = 0;
        bool knifeKept = false;
        QString widths;
        for (CanvasItem* item : scene.CanvasItems()) {
            if (item == knife) {
                knifeKept = true;
            }
            auto* piece = dynamic_cast<CurveItem*>(item);
            if (!piece) {
                continue;
            }
            ++curves;
            const QRectF bounds = piece->SceneCenterline().boundingRect();
            widths += QStringLiteral("[w=%1]").arg(bounds.width(), 0, 'f', 1);
        }
        ctx.Check(curves == 2 && knifeKept, QStringLiteral("The curve splits into two pieces"), widths);

        // 刀线没碰到线条：不入栈、场景不变。
        undo.undo();
        scene.clearSelection();
        curve->setSelected(true);
        auto* farKnife = new StraightLineItem();
        farKnife->SetEndpoints(QPointF(300.0, 500.0), QPointF(300.0, 560.0), QColor(QStringLiteral("#0F172A")), 2.0);
        scene.AddItemsWithUndo({farKnife}, QStringLiteral("Add far knife"));
        scene.clearSelection();
        curve->setSelected(true);
        farKnife->setSelected(true);
        const int undoCount = undo.count();
        ctx.Check(!LineSplitOps::Apply(&scene, QStringLiteral("Split along line")),
                  QStringLiteral("A knife that misses the line reports failure"));
        ctx.Check(undo.count() == undoCount, QStringLiteral("A missed line cut leaves no records"));
    }
}
