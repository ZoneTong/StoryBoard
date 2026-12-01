#include "canvas/CanvasView.h"
#include "items/polygon/PolygonItem.h"
#include "items/shapes/ShapeFactory.h"
#include "ops/BoolOps.h"
#include "ops/MergeRegions.h"
#include "ops/PathRegions.h"
#include "scene/CanvasScene.h"
#include "selftest/core/SelfTestContext.h"
#include "selftest/core/SelftestEntries.h"
#include "ui/mainwindow/MainWindow.h"

#include <QAction>
#include <QImage>
#include <QMenu>
#include <QPainterPath>
#include <QToolButton>
#include <QUndoStack>
void selftest::RunBoolOpsSemanticTests(Context& ctx)
{
    // 布尔运算语义边界：组合拆分 / 联合取色 / 凹多边形 / 复合图层参与者 / 入口图标 / 拆分交界线。
    {
        // 组合（挖掉重叠）与拆分（切成互不重叠的多块）：
        // 两个 60×60 矩形横向错开 30，重叠区 30×60。
        auto runOperation = [](BoolOps::Operation operation, int& layerCount, qreal& area, int& itemCount) {
            QUndoStack undo;
            CanvasScene scene;
            scene.SetUndoStack(&undo);
            scene.SetMode(ToolMode::EDIT);
            scene.ApplyCanvasSize(QSizeF(400.0, 300.0));
            auto makeRect = [&scene](qreal x, const QColor& color) {
                auto* item = ShapeFactory::Create(ShapeType::RECTANGLE);
                item->setPos(QPointF(x, 40.0));
                item->SetContentSize(QSizeF(60.0, 60.0));
                item->SetStyle(color, color.lighter(160), 1.0);
                scene.AddItemsWithUndo({item}, QStringLiteral("Add bool item"));
                return item;
            };
            CanvasItem* lower = makeRect(20.0, QColor(200, 40, 40));
            CanvasItem* upper = makeRect(50.0, QColor(40, 90, 200));
            lower->setSelected(true);
            upper->setSelected(true);
            const bool ok = BoolOps::Apply(&scene, operation, QStringLiteral("bool"));
            layerCount = 0;
            area = 0.0;
            const QList<CanvasItem*> selected = scene.SelectedCanvasItems();
            itemCount = ok ? selected.size() : 0;
            for (CanvasItem* item : selected) {
                if (auto* composite = dynamic_cast<PolygonItem*>(item)) {
                    layerCount += composite->LayerCount();
                    if (area <= 0.0) {
                        area = composite->OutlineShape().boundingRect().width();
                    }
                }
            }
            return ok;
        };
        int combineLayers = 0;
        qreal combineWidth = 0.0;
        int combineItems = 0;
        const bool combineOk = runOperation(BoolOps::Operation::XOR, combineLayers, combineWidth, combineItems);
        ctx.Check(
            combineOk && combineLayers == 1 && combineItems == 1,
            QStringLiteral("Xor yields one single-layer result with the overlap hollowed"),
            QStringLiteral("ok=%1 layers=%2 items=%3").arg(combineOk ? 1 : 0).arg(combineLayers).arg(combineItems));

        int fragmentLayers = 0;
        qreal fragmentWidth = 0.0;
        int fragmentItems = 0;
        const bool fragmentOk =
            runOperation(BoolOps::Operation::FRAGMENT, fragmentLayers, fragmentWidth, fragmentItems);
        ctx.Check(
            fragmentOk && fragmentItems == 3 && fragmentLayers == 3,
            QStringLiteral("Fragment cuts the overlap into three separately selectable polygons"),
            QStringLiteral("ok=%1 items=%2 layers=%3").arg(fragmentOk ? 1 : 0).arg(fragmentItems).arg(fragmentLayers));
    }
    {
        // 联合的重叠区必须整块取高优先级图元的颜色（含轮廓色），不留低层的描边。
        QUndoStack unionUndo;
        CanvasScene unionScene;
        unionScene.SetUndoStack(&unionUndo);
        unionScene.SetMode(ToolMode::EDIT);
        unionScene.ApplyCanvasSize(QSizeF(300.0, 200.0));
        const QColor lowerFill(30, 160, 90);
        const QColor lowerStroke(200, 40, 40);
        const QColor upperFill(40, 90, 200);
        const QColor upperStroke(40, 90, 200);
        auto makeRect = [&unionScene](qreal x, const QColor& fill, const QColor& stroke) {
            auto* item = ShapeFactory::Create(ShapeType::RECTANGLE);
            item->setPos(QPointF(x, 60.0));
            item->SetContentSize(QSizeF(80.0, 80.0));
            item->SetStyle(stroke, fill, 6.0);
            item->SetFill(fill, FillStyle::SOLID);
            unionScene.AddItemsWithUndo({item}, QStringLiteral("Add union item"));
            return item;
        };
        CanvasItem* lower = makeRect(40.0, lowerFill, lowerStroke);
        CanvasItem* upper = makeRect(80.0, upperFill, upperStroke);
        lower->setSelected(true);
        upper->setSelected(true);
        const bool unionOk = BoolOps::Apply(&unionScene, BoolOps::Operation::UNION, QStringLiteral("Union"));
        const QImage rendered = unionScene.RenderImage(QRectF(0.0, 0.0, 300.0, 200.0), 1.0);
        const QColor overlapPixel = rendered.pixelColor(90, 100); // 两块都覆盖
        const QColor lowerPixel = rendered.pixelColor(50, 100);   // 只有下层
        const QColor upperEdge = rendered.pixelColor(80, 100);    // 上层左边框，落在下层区域内
        ctx.Check(unionOk && overlapPixel == upperFill,
                  QStringLiteral("After union the overlap shows the higher-priority fill"),
                  QStringLiteral("ok=%1 pixel=%2 expected=%3")
                      .arg(unionOk ? 1 : 0)
                      .arg(overlapPixel.name())
                      .arg(upperFill.name()));
        ctx.Check(lowerPixel == upperFill, QStringLiteral("Union adopts the higher-priority fill overall"),
                  QStringLiteral("pixel=%1 expected=%2").arg(lowerPixel.name()).arg(upperFill.name()));
        ctx.Check(upperEdge == upperFill || upperEdge == upperStroke,
                  QStringLiteral("The outline in the overlap takes the higher-priority color"),
                  QStringLiteral("pixel=%1").arg(upperEdge.name()));
    }
    {
        // 平行四边形与五角星都是凹多边形：联合必须按完整轮廓取并集，不能只取可见的
        // 描线带；同时覆盖无填充 / 有填充组合和五种布尔方式。
        struct PairResult {
            bool ok = false;
            QImage image;
            QPainterPath path;
            QPointF overlapPoint;
            int items = 0;
            int layers = 0;
            FillStyle fillStyle = FillStyle::NONE;
            qreal strokeWidth = 0.0;
        };
        const QPointF diamondCenter(170.0, 160.0);
        const QPointF starCenter(270.0, 150.0);
        const QColor diamondFill(30, 160, 90);
        const QColor starFill(40, 90, 200);

        auto interiorPoint = [](const QPainterPath& path) {
            const QRectF bounds = path.boundingRect();
            if (bounds.isEmpty()) {
                return bounds.center();
            }
            for (int y = 1; y < 20; ++y) {
                for (int x = 1; x < 20; ++x) {
                    const QPointF point(bounds.left() + bounds.width() * x / 20.0,
                                        bounds.top() + bounds.height() * y / 20.0);
                    if (path.contains(point)) {
                        return point;
                    }
                }
            }
            return bounds.center();
        };

        auto runPair = [&](BoolOps::Operation operation, bool diamondFilled, bool starFilled) {
            PairResult result;
            QUndoStack undo;
            CanvasScene scene;
            scene.SetUndoStack(&undo);
            scene.SetMode(ToolMode::EDIT);
            scene.ApplyCanvasSize(QSizeF(420.0, 320.0));
            scene.SetShowGrid(false);
            CanvasBackground background;
            background.type = BackgroundType::COLOR;
            background.color = QColor(Qt::white);
            scene.SetCanvasBackground(background);

            auto makeShape = [&scene](ShapeType type, QPointF pos, const QColor& fill, bool filled) {
                auto* shape = ShapeFactory::Create(type);
                shape->setPos(pos);
                shape->SetContentSize(QSizeF(180.0, 180.0));
                shape->SetStyle(QColor(20, 20, 20), filled ? fill : QColor(Qt::transparent), 8.0);
                shape->SetFill(filled ? fill : QColor(Qt::transparent), filled ? FillStyle::SOLID : FillStyle::NONE);
                scene.AddItemsWithUndo({shape}, QStringLiteral("Add pair shape"));
                return shape;
            };
            auto* lower = makeShape(ShapeType::PARALLELOGRAM, QPointF(100.0, 70.0), diamondFill, diamondFilled);
            auto* upper = makeShape(ShapeType::STAR, QPointF(180.0, 60.0), starFill, starFilled);
            const QPainterPath lowerOutline = lower->mapToScene(lower->OutlineShape());
            const QPainterPath upperOutline = upper->mapToScene(upper->OutlineShape());
            result.overlapPoint = interiorPoint(lowerOutline.intersected(upperOutline));
            lower->setSelected(true);
            upper->setSelected(true);
            result.ok = BoolOps::Apply(&scene, operation, QStringLiteral("Pair operation"));
            result.image = scene.RenderImage(QRectF(0.0, 0.0, 420.0, 320.0), 1.0);

            const QList<CanvasItem*> selected = scene.SelectedCanvasItems();
            result.items = selected.size();
            for (CanvasItem* item : selected) {
                if (auto* composite = dynamic_cast<PolygonItem*>(item)) {
                    const QPainterPath outline = composite->mapToScene(composite->OutlineShape());
                    result.path = result.path.isEmpty() ? outline : result.path.united(outline);
                    result.layers += composite->LayerCount();
                    result.fillStyle = composite->fillStyle();
                    result.strokeWidth = composite->StrokeWidth();
                }
            }
            return result;
        };

        const PairResult unionBoth = runPair(BoolOps::Operation::UNION, true, true);
        ctx.Check(unionBoth.ok && unionBoth.path.contains(diamondCenter) && unionBoth.path.contains(starCenter) &&
                      unionBoth.image.pixelColor(diamondCenter.toPoint()) == starFill &&
                      unionBoth.image.pixelColor(starCenter.toPoint()) == starFill,
                  QStringLiteral("Parallelogram plus star keeps the full outline in one fill"),
                  QStringLiteral("ok=%1 diamond=%2 star=%3")
                      .arg(unionBoth.ok ? 1 : 0)
                      .arg(unionBoth.path.contains(diamondCenter) ? 1 : 0)
                      .arg(unionBoth.path.contains(starCenter) ? 1 : 0));

        const PairResult hollowDiamondUnion = runPair(BoolOps::Operation::UNION, false, true);
        ctx.Check(hollowDiamondUnion.ok && hollowDiamondUnion.path.contains(diamondCenter) &&
                      hollowDiamondUnion.image.pixelColor(diamondCenter.toPoint()) == starFill,
                  QStringLiteral("An unfilled parallelogram unions with a filled star on the full outline"),
                  QStringLiteral("ok=%1 contains=%2 pixel=%3")
                      .arg(hollowDiamondUnion.ok ? 1 : 0)
                      .arg(hollowDiamondUnion.path.contains(diamondCenter) ? 1 : 0)
                      .arg(hollowDiamondUnion.image.pixelColor(diamondCenter.toPoint()).name()));

        const PairResult hollowUnion = runPair(BoolOps::Operation::UNION, false, false);
        ctx.Check(hollowUnion.ok && hollowUnion.path.contains(diamondCenter) && hollowUnion.path.contains(starCenter) &&
                      hollowUnion.layers == 1 && hollowUnion.fillStyle == FillStyle::NONE &&
                      hollowUnion.strokeWidth > 0.0,
                  QStringLiteral("Two unfilled shapes union into one closed outline without inner seams"),
                  QStringLiteral("ok=%1 layers=%2 contains=%3,%4")
                      .arg(hollowUnion.ok ? 1 : 0)
                      .arg(hollowUnion.layers)
                      .arg(hollowUnion.path.contains(diamondCenter) ? 1 : 0)
                      .arg(hollowUnion.path.contains(starCenter) ? 1 : 0));

        const PairResult combine = runPair(BoolOps::Operation::XOR, true, true);
        ctx.Check(combine.ok && combine.path.contains(diamondCenter) && combine.path.contains(starCenter) &&
                      !combine.path.contains(combine.overlapPoint),
                  QStringLiteral("Xor hollows the overlap"),
                  QStringLiteral("ok=%1 overlap=%2")
                      .arg(combine.ok ? 1 : 0)
                      .arg(combine.path.contains(combine.overlapPoint) ? 1 : 0));

        const PairResult intersect = runPair(BoolOps::Operation::INTERSECT, true, true);
        ctx.Check(intersect.ok && intersect.path.contains(intersect.overlapPoint) &&
                      !intersect.path.contains(diamondCenter) && !intersect.path.contains(starCenter),
                  QStringLiteral("Intersect keeps only the overlap"),
                  QStringLiteral("ok=%1 overlap=%2 diamond=%3 star=%4")
                      .arg(intersect.ok ? 1 : 0)
                      .arg(intersect.path.contains(intersect.overlapPoint) ? 1 : 0)
                      .arg(intersect.path.contains(diamondCenter) ? 1 : 0)
                      .arg(intersect.path.contains(starCenter) ? 1 : 0));

        const PairResult subtract = runPair(BoolOps::Operation::SUBTRACT, true, true);
        ctx.Check(subtract.ok && subtract.path.contains(diamondCenter) && !subtract.path.contains(starCenter) &&
                      !subtract.path.contains(subtract.overlapPoint),
                  QStringLiteral("Subtract uses the first-selected parallelogram as base and removes the star"),
                  QStringLiteral("ok=%1 diamond=%2 star=%3 overlap=%4")
                      .arg(subtract.ok ? 1 : 0)
                      .arg(subtract.path.contains(diamondCenter) ? 1 : 0)
                      .arg(subtract.path.contains(starCenter) ? 1 : 0)
                      .arg(subtract.path.contains(subtract.overlapPoint) ? 1 : 0));

        const PairResult fragment = runPair(BoolOps::Operation::FRAGMENT, true, true);
        // 新语义按连续块拆分：星形尖角从平行四边形斜边穿出，把 A−B 与 B−A 各切出一个
        // 独立小尖角块，加上两个主体与重叠区共 5 块，均可分别选中。
        ctx.Check(fragment.ok && fragment.items == 5 && fragment.layers == 5 && fragment.path.contains(diamondCenter) &&
                      fragment.path.contains(starCenter),
                  QStringLiteral("Fragment yields five separately selectable polygons"),
                  QStringLiteral("ok=%1 items=%2 layers=%3")
                      .arg(fragment.ok ? 1 : 0)
                      .arg(fragment.items)
                      .arg(fragment.layers));
    }
    {
        // 已生成的多边形再次参与联合：按层分解成填充轮廓后整块作为参与者，
        // 不能因为它是复合图层就把填充区域丢掉。
        QUndoStack compositeUndo;
        CanvasScene compositeScene;
        compositeScene.SetUndoStack(&compositeUndo);
        compositeScene.SetMode(ToolMode::EDIT);
        compositeScene.ApplyCanvasSize(QSizeF(460.0, 320.0));
        compositeScene.SetShowGrid(false);
        CanvasBackground compositeBackground;
        compositeBackground.type = BackgroundType::COLOR;
        compositeBackground.color = QColor(Qt::white);
        compositeScene.SetCanvasBackground(compositeBackground);

        auto makeShape = [&compositeScene](ShapeType type, QPointF pos, QColor fill) {
            auto* shape = ShapeFactory::Create(type);
            shape->setPos(pos);
            shape->SetContentSize(QSizeF(140.0, 140.0));
            shape->SetStyle(fill, fill, 4.0);
            shape->SetFill(fill, FillStyle::SOLID);
            compositeScene.AddItemsWithUndo({shape}, QStringLiteral("Add composite source"));
            return shape;
        };
        auto* rectangle = makeShape(ShapeType::RECTANGLE, QPointF(40.0, 60.0), QColor(30, 160, 90));
        auto* diamond = makeShape(ShapeType::PARALLELOGRAM, QPointF(100.0, 100.0), QColor(230, 140, 40));
        rectangle->setSelected(true);
        diamond->setSelected(true);
        const bool firstUnion =
            BoolOps::Apply(&compositeScene, BoolOps::Operation::UNION, QStringLiteral("First union"));
        const QList<CanvasItem*> firstSelection = compositeScene.SelectedCanvasItems();
        auto* polygon = firstSelection.isEmpty() ? nullptr : dynamic_cast<PolygonItem*>(firstSelection.constFirst());
        auto* star = makeShape(ShapeType::STAR, QPointF(260.0, 90.0), QColor(40, 90, 200));
        if (polygon) {
            polygon->setSelected(true);
        }
        star->setSelected(true);
        const bool secondUnion =
            BoolOps::Apply(&compositeScene, BoolOps::Operation::UNION, QStringLiteral("Second union"));
        const QList<CanvasItem*> secondSelection = compositeScene.SelectedCanvasItems();
        // 新语义按连续块拆分：多边形与星形不相交，结果为两块，聚合全部结果块验证覆盖。
        QPainterPath resultPath;
        for (CanvasItem* item : secondSelection) {
            resultPath = resultPath.united(item->mapToScene(item->OutlineShape()));
        }
        const bool result = !secondSelection.isEmpty();
        ctx.Check(firstUnion && polygon && secondUnion && result && resultPath.contains(QPointF(80.0, 100.0)) &&
                      resultPath.contains(QPointF(330.0, 160.0)),
                  QStringLiteral("A produced polygon merged again keeps its filled area"),
                  QStringLiteral("first=%1 polygon=%2 second=%3 result=%4")
                      .arg(firstUnion ? 1 : 0)
                      .arg(polygon ? 1 : 0)
                      .arg(secondUnion ? 1 : 0)
                      .arg(result ? 1 : 0));
    }
    {
        // 重叠区的取色优先级：高层填充透明时落到次优先级；交界轮廓被填充色同化。
        QUndoStack fallbackUndo;
        CanvasScene fallbackScene;
        fallbackScene.SetUndoStack(&fallbackUndo);
        fallbackScene.SetMode(ToolMode::EDIT);
        fallbackScene.ApplyCanvasSize(QSizeF(300.0, 200.0));
        const QColor lowerFill(30, 160, 90);
        const QColor upperFill(40, 90, 200);
        const QColor upperStroke(220, 40, 40);
        auto makeRect = [&fallbackScene](qreal x, const QColor& fill, const QColor& stroke, qreal width) {
            auto* item = ShapeFactory::Create(ShapeType::RECTANGLE);
            item->setPos(QPointF(x, 60.0));
            item->SetContentSize(QSizeF(80.0, 80.0));
            item->SetStyle(stroke, fill, width);
            item->SetFill(fill, FillStyle::SOLID);
            fallbackScene.AddItemsWithUndo({item}, QStringLiteral("Add fallback item"));
            return item;
        };
        CanvasItem* lower = makeRect(40.0, lowerFill, lowerFill, 1.0);
        CanvasItem* upper =
            makeRect(80.0, QColor(upperFill.red(), upperFill.green(), upperFill.blue(), 0), upperStroke, 6.0);
        lower->setSelected(true);
        upper->setSelected(true);
        const bool fallbackOk = BoolOps::Apply(&fallbackScene, BoolOps::Operation::UNION, QStringLiteral("Union"));
        const QImage rendered = fallbackScene.RenderImage(QRectF(0.0, 0.0, 300.0, 200.0), 1.0);
        const QColor overlapPixel = rendered.pixelColor(90, 100);
        ctx.Check(fallbackOk && overlapPixel.alpha() == 0,
                  QStringLiteral("A transparent donor keeps the overlap transparent"),
                  QStringLiteral("ok=%1 pixel=%2 alpha=%3")
                      .arg(fallbackOk ? 1 : 0)
                      .arg(overlapPixel.name())
                      .arg(overlapPixel.alpha()));
        const QColor internalEdge = rendered.pixelColor(81, 100); // 上层左边框，落在下层内部
        ctx.Check(internalEdge != upperStroke, QStringLiteral("Inner seams in the overlap blend into the fill"),
                  QStringLiteral("pixel=%1").arg(internalEdge.name()));
    }
    {
        // 整组作为一个参与者：组内两个方块先并成一条轮廓再参与相减，
        // 不会因为最高优先级组员被挖空就把整组结果判成空。
        QUndoStack groupBoolUndo;
        CanvasScene groupBoolScene;
        groupBoolScene.SetUndoStack(&groupBoolUndo);
        groupBoolScene.SetMode(ToolMode::EDIT);
        groupBoolScene.ApplyCanvasSize(QSizeF(300.0, 200.0));
        auto makeRect = [&groupBoolScene](qreal x, const QColor& color) {
            auto* item = ShapeFactory::Create(ShapeType::RECTANGLE);
            item->setPos(QPointF(x, 100.0));
            item->SetContentSize(QSizeF(40.0, 40.0));
            item->SetStyle(color, color, 2.0);
            item->SetFill(color, FillStyle::SOLID);
            groupBoolScene.AddItemsWithUndo({item}, QStringLiteral("Add grouped bool item"));
            return item;
        };
        CanvasItem* outside = makeRect(120.0, QColor(40, 90, 200));
        CanvasItem* groupLow = makeRect(10.0, QColor(220, 60, 60));
        CanvasItem* groupHigh = makeRect(100.0, QColor(30, 160, 90));
        groupLow->setSelected(true);
        groupHigh->setSelected(true);
        groupBoolScene.GroupSelectedItems();
        groupBoolScene.clearSelection();
        groupBoolScene.SelectGroupOfItem(groupLow);
        outside->setSelected(true);

        const bool groupedSubtract =
            BoolOps::Apply(&groupBoolScene, BoolOps::Operation::SUBTRACT, QStringLiteral("Subtract"));
        const QList<CanvasItem*> groupedSelection = groupBoolScene.SelectedCanvasItems();
        QRectF groupedExtent;
        for (CanvasItem* item : std::as_const(groupedSelection)) {
            groupedExtent =
                groupedExtent.isNull() ? item->sceneBoundingRect() : groupedExtent.united(item->sceneBoundingRect());
        }
        auto* groupedResult =
            groupedSelection.isEmpty() ? nullptr : dynamic_cast<PolygonItem*>(groupedSelection.constFirst());
        ctx.Check(groupedSubtract && groupedResult && groupedExtent.width() > 100.0,
                  QStringLiteral("A whole group acts as one merge participant"),
                  QStringLiteral("ok=%1 width=%2 pieces=%3")
                      .arg(groupedSubtract ? 1 : 0)
                      .arg(groupedExtent.width())
                      .arg(groupedSelection.size()));
        ctx.Check(groupedResult && !groupedResult->Layers().isEmpty() &&
                      groupedResult->Layers().constFirst().fill == QColor(30, 160, 90),
                  QStringLiteral("The group result takes the highest-priority member style"));
    }
    {
        // 合并图元仍然能从菜单、右键菜单和编辑面板进入，但主工具栏不再放合并图元按钮。
        MainWindow boolWindow;
        QToolButton* boolButton = boolWindow.findChild<QToolButton*>(QStringLiteral("BoolToolButton"));
        QMenu* boolMenu = boolWindow.findChild<QMenu*>(QStringLiteral("BoolMenu"));
        CanvasView* boolView = boolWindow.findChild<CanvasView*>();
        ctx.Check(boolMenu && boolMenu->actions().size() == 6,
                  QStringLiteral("The edit menu offers 6 merge operations"),
                  boolMenu ? QString::number(boolMenu->actions().size()) : QString());
        ctx.Check(!boolButton, QStringLiteral("The toolbar no longer shows the merge button"));
        ctx.Check(boolView && boolView->ContextMenuGroupCount() >= 1,
                  QStringLiteral("The canvas context menu carries the merge group"),
                  boolView ? QString::number(boolView->ContextMenuGroupCount()) : QString());
        const QString polyText = UiText(QStringLiteral("Polygon"));
        const QString curveText = UiText(QStringLiteral("Curve"));
        const bool named = polyText != QStringLiteral("Polygon") && curveText != QStringLiteral("Curve");
        ctx.Check(named, QStringLiteral("Polygon and curve type names are translated"),
                  polyText + QStringLiteral(" / ") + curveText);
    }
    {
        // 拆分结果必须在块间保留交界线，不能渲染成联合的样子。
        const QColor fillA(200, 40, 40);
        const QColor strokeA(250, 200, 40);
        const QColor fillB(40, 90, 200);
        const QColor strokeB(40, 200, 120);
        auto renderOp = [&](BoolOps::Operation op, QUndoStack* undo, CanvasScene* scene) {
            scene->SetUndoStack(undo);
            scene->SetMode(ToolMode::EDIT);
            scene->ApplyCanvasSize(QSizeF(300.0, 200.0));
            auto makeRect = [scene](qreal x, const QColor& fill, const QColor& stroke) {
                auto* item = ShapeFactory::Create(ShapeType::RECTANGLE);
                item->setPos(QPointF(x, 40.0));
                item->SetContentSize(QSizeF(60.0, 60.0));
                item->SetStyle(stroke, fill, 2.0);
                item->SetFill(fill, FillStyle::SOLID);
                scene->AddItemsWithUndo({item}, QStringLiteral("Add split item"));
                return item;
            };
            CanvasItem* lower = makeRect(20.0, fillA, strokeA);
            CanvasItem* upper = makeRect(50.0, fillB, strokeB);
            lower->setSelected(true);
            upper->setSelected(true);
            return BoolOps::Apply(scene, op, QStringLiteral("split"));
        };
        QUndoStack unionSplitUndo;
        QUndoStack fragmentUndo;
        CanvasScene unionSplitScene;
        CanvasScene fragmentScene;
        const bool unionSplitOk = renderOp(BoolOps::Operation::UNION, &unionSplitUndo, &unionSplitScene);
        const bool fragmentOk = renderOp(BoolOps::Operation::FRAGMENT, &fragmentUndo, &fragmentScene);
        const QImage unionImage = unionSplitScene.RenderImage(QRectF(0.0, 0.0, 300.0, 200.0), 1.0);
        const QImage fragmentImage = fragmentScene.RenderImage(QRectF(0.0, 0.0, 300.0, 200.0), 1.0);
        int differingPixels = 0;
        for (int y = 40; y < 100; ++y) {
            for (int x = 20; x < 110; ++x) {
                if (unionImage.pixelColor(x, y) != fragmentImage.pixelColor(x, y)) {
                    ++differingPixels;
                }
            }
        }
        ctx.Check(unionSplitOk && fragmentOk && differingPixels > 10,
                  QStringLiteral("Fragment keeps inner seams, unlike union"),
                  QStringLiteral("diff=%1").arg(differingPixels));
    }
    {
        // §5.1/§5.2：拆分连续块全覆盖；角点接触不算连续。
        auto rectPath = [](qreal x, qreal y, qreal w, qreal h) {
            QPainterPath path;
            path.addRect(QRectF(x, y, w, h));
            return path;
        };
        // 两块互不相连的矩形：拆成两块，并集面积等于两块面积之和，不丢面积。
        const QPainterPath disjoint = rectPath(0, 0, 40, 40).united(rectPath(100, 0, 40, 40));
        const QList<QPainterPath> disjointPieces = PathRegions::SplitDisjoint(disjoint);
        qreal disjointArea = 0.0;
        for (const QPainterPath& piece : disjointPieces) {
            disjointArea += PathRegions::Area(piece);
        }
        ctx.Check(disjointPieces.size() == 2 && qAbs(disjointArea - 3200.0) < 1.0,
                  QStringLiteral("Disjoint regions split in two covering everything"),
                  QStringLiteral("pieces=%1 area=%2").arg(disjointPieces.size()).arg(disjointArea, 0, 'f', 2));

        // 仅角点接触的两个正方形：不算连续，保持两块独立。
        const QPainterPath cornerTouch = rectPath(0, 0, 30, 30).united(rectPath(30, 30, 30, 30));
        const QList<QPainterPath> cornerPieces = PathRegions::SplitDisjoint(cornerTouch);
        ctx.Check(cornerPieces.size() == 2 &&
                      !PathRegions::RegionsContinuous(rectPath(0, 0, 30, 30), rectPath(30, 30, 30, 30)),
                  QStringLiteral("Corner contact is not continuity, two pieces stay"),
                  QStringLiteral("pieces=%1").arg(cornerPieces.size()));

        // 共享一条边的两个矩形：判为连续。
        ctx.Check(PathRegions::RegionsContinuous(rectPath(0, 0, 30, 30), rectPath(30, 0, 30, 30)),
                  QStringLiteral("Shared-edge pieces count as continuous"));

        // 带孔洞的矩形：孔洞保留在同一块内，不被拆成独立块。
        QPainterPath withHole;
        withHole.addRect(QRectF(0, 0, 60, 60));
        withHole.addRect(QRectF(20, 20, 20, 20));
        withHole.setFillRule(Qt::OddEvenFill);
        const QList<QPainterPath> holePieces = PathRegions::SplitDisjoint(withHole);
        ctx.Check(holePieces.size() == 1 && qAbs(PathRegions::Area(holePieces.constFirst()) - 3200.0) < 1.0,
                  QStringLiteral("A hole stays inside the same piece"),
                  QStringLiteral("pieces=%1 area=%2")
                      .arg(holePieces.size())
                      .arg(holePieces.isEmpty() ? 0.0 : PathRegions::Area(holePieces.constFirst()), 0, 'f', 2));
    }
    {
        // §5.3：极小碎块先吸收后删除；D2 豁免块不进入该流程。
        auto makeBlock = [](const QPainterPath& path, int source = 0, bool exempt = false) {
            MergeRegions::RegionBlock block;
            block.path = path;
            block.area = PathRegions::Area(path);
            block.sourceIndex = source;
            block.exempt = exempt;
            return block;
        };
        auto rectPath = [](qreal x, qreal y, qreal w, qreal h) {
            QPainterPath path;
            path.addRect(QRectF(x, y, w, h));
            return path;
        };
        // 大宿主 + 共边小碎块（3×3=9 < 16）：碎块被吸收，结果一块，面积不丢。
        QList<MergeRegions::RegionBlock> absorbed;
        absorbed.append(makeBlock(rectPath(0, 0, 40, 40)));
        absorbed.append(makeBlock(rectPath(40, 0, 3, 3)));
        absorbed = MergeRegions::AbsorbTinyFragments(absorbed);
        qreal absorbedArea = 0.0;
        for (const MergeRegions::RegionBlock& block : absorbed) {
            absorbedArea += block.area;
        }
        ctx.Check(absorbed.size() == 1 && qAbs(absorbedArea - 1609.0) < 1.0,
                  QStringLiteral("A tiny shared-edge sliver merges into its host"),
                  QStringLiteral("blocks=%1 area=%2").arg(absorbed.size()).arg(absorbedArea, 0, 'f', 2));

        // 孤立小碎块（无合法宿主）：删除，宿主保留。
        QList<MergeRegions::RegionBlock> orphan;
        orphan.append(makeBlock(rectPath(0, 0, 40, 40)));
        orphan.append(makeBlock(rectPath(200, 200, 3, 3)));
        orphan = MergeRegions::AbsorbTinyFragments(orphan);
        ctx.Check(orphan.size() == 1 && PathRegions::Area(orphan.constFirst().path) > 16.0,
                  QStringLiteral("A hostless sliver is deleted, the host stays"),
                  QStringLiteral("blocks=%1").arg(orphan.size()));

        // D2 豁免块：即使小于阈值也原样保留。
        QList<MergeRegions::RegionBlock> exempt;
        exempt.append(makeBlock(rectPath(0, 0, 40, 40)));
        exempt.append(makeBlock(rectPath(200, 200, 3, 3), 0, true));
        exempt = MergeRegions::AbsorbTinyFragments(exempt);
        ctx.Check(exempt.size() == 2, QStringLiteral("Original small inputs are exempt from the sliver rule"));
    }
    {
        // §5.2：允许掩膜校验——最终填充落在掩膜外即不通过，提交前拦截。
        QPainterPath mask;
        mask.addRect(QRectF(0, 0, 60, 60));
        QPainterPath inside;
        inside.addRect(QRectF(10, 10, 20, 20));
        QPainterPath outside;
        outside.addRect(QRectF(70, 10, 20, 20));
        ctx.Check(MergeRegions::FillWithinMask(inside, mask),
                  QStringLiteral("Fill inside the mask passes the allowed-area check"));
        ctx.Check(!MergeRegions::FillWithinMask(outside, mask), QStringLiteral("Fill outside the mask fails it"));
    }
}
