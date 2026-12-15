
#include "canvas/controllers/CanvasItemInteraction.h"
#include "items/lines/CurveItem.h"
#include "items/lines/StraightLineItem.h"
#include "items/shapes/ShapeFactory.h"
#include "items/text/TextItem.h"
#include "scene/CanvasScene.h"
#include "scene/Commands.h"
#include "selftest/core/SelfTestContext.h"
#include "selftest/core/SelftestEntries.h"

#include <QApplication>
#include <QColor>
#include <QFontMetricsF>
#include <QGraphicsSceneMouseEvent>
#include <QJsonObject>
#include <QLineF>
#include <QPointF>
#include <QStringList>
#include <QUndoStack>
#include <QVariant>

void selftest::RunBindingBehaviorTests(Context& ctx)
{
    // 箭头端点跟随：目标矩形移动后，绑定的起点仍贴在矩形左边缘并留 gap。
    {
        CanvasScene scene;
        scene.ApplyCanvasSize(QSizeF(800.0, 600.0));
        scene.SetMode(ToolMode::EDIT);
        QUndoStack undo;
        scene.SetUndoStack(&undo);

        auto* rect = ShapeFactory::Create(ShapeType::RECTANGLE);
        rect->SetContentSize(QSizeF(160.0, 120.0));
        rect->setPos(QPointF(200.0, 150.0));
        scene.AddItemsWithUndo({rect}, QStringLiteral("Add rect"));

        auto* line = new StraightLineItem();
        line->SetEndpoints(QPointF(0.0, 210.0), QPointF(180.0, 210.0), QColor(QStringLiteral("#1E293B")), 2.0);
        QJsonObject binding;
        binding.insert(QStringLiteral("elementId"), rect->Uid());
        binding.insert(QStringLiteral("gap"), 4.0);
        line->SetStartBinding(binding);
        scene.AddItemsWithUndo({line}, QStringLiteral("Add arrow"));

        scene.SyncArrowBindings();
        QPointF start = line->mapToScene(line->StrokePoints().first());
        ctx.Check(qAbs(start.x() - 196.0) < 1.0 && qAbs(start.y() - 210.0) < 1.0,
                  QStringLiteral("A bound arrow start hugs the target left edge with the gap kept"),
                  QStringLiteral("start=(%1,%2)").arg(start.x()).arg(start.y()));

        rect->setPos(QPointF(300.0, 150.0));
        scene.SyncArrowBindings();
        start = line->mapToScene(line->StrokePoints().first());
        ctx.Check(qAbs(start.x() - 296.0) < 1.0 && qAbs(start.y() - 210.0) < 1.0,
                  QStringLiteral("The bound arrow endpoint follows the target"),
                  QStringLiteral("start=(%1,%2)").arg(start.x()).arg(start.y()));

        ctx.Check(scene.BindableShapeAt(QPointF(350.0, 210.0), 12.0) == rect &&
                      scene.BindableShapeAt(QPointF(290.0, 210.0), 12.0) == rect,
                  QStringLiteral("Both the inner face and the 12px band snap"), QStringLiteral("inside/outside"));
        ctx.Check(scene.BindableShapeAt(QPointF(150.0, 210.0), 12.0) == nullptr,
                  QStringLiteral("Beyond 12px from the edge nothing snaps"), QStringLiteral("far"));

        const QRectF targetRect = rect->mapRectToScene(rect->ContentRect());
        const QPointF edgePoint(targetRect.left(), 210.0);
        const QPointF edgeAttached = CanvasScene::AttachmentPoint(rect, edgePoint, 4.0);
        const qreal focus = CanvasScene::OutlineFocusForPoint(rect, edgeAttached);
        const QPointF restored = CanvasScene::AttachmentPoint(rect, QPointF(500.0, 210.0), 4.0, focus);
        ctx.Check(QLineF(restored, edgeAttached).length() < 1.0 && edgeAttached.x() < targetRect.left(),
                  QStringLiteral("Outline focus and scene points convert both ways and drive the bind point"),
                  QStringLiteral("focus=%1 point=(%2,%3)").arg(focus).arg(restored.x()).arg(restored.y()));

        // 右下方 / 左下方斜向靠近：贴到真实轮廓上离落点最近的角点，落点不能跑到矩形外面。
        const QPointF bottomRight = CanvasScene::AttachmentPoint(rect, QPointF(500.0, 320.0), 4.0);
        const QPointF bottomLeft = CanvasScene::AttachmentPoint(rect, QPointF(200.0, 320.0), 4.0);
        const QPointF outBottomRight = targetRect.bottomRight() + QPointF(0.8, 0.6) * 4.0;
        const QPointF outBottomLeft = targetRect.bottomLeft() + QPointF(-0.8, 0.6) * 4.0;
        ctx.Check(QLineF(bottomRight, outBottomRight).length() < 1.0 &&
                      QLineF(bottomLeft, outBottomLeft).length() < 1.0,
                  QStringLiteral("Approaching a rectangle diagonally snaps the endpoint to a corner"),
                  QStringLiteral("br=(%1,%2) bl=(%3,%4)")
                      .arg(bottomRight.x())
                      .arg(bottomRight.y())
                      .arg(bottomLeft.x())
                      .arg(bottomLeft.y()));

        // 其他图形按真实轮廓吸附：菱形顶点、椭圆弧上的点都不再用外接矩形边中点。
        auto* diamond = ShapeFactory::Create(ShapeType::DIAMOND);
        diamond->SetContentSize(QSizeF(160.0, 120.0));
        diamond->setPos(QPointF(560.0, 150.0));
        const QPointF diamondCorner = CanvasScene::AttachmentPoint(diamond, QPointF(750.0, 210.0), 4.0);
        const QRectF diamondRect = diamond->mapRectToScene(diamond->ContentRect());
        ctx.Check(qAbs(diamondCorner.x() - (diamondRect.right() + 4.0)) < 1.0 &&
                      qAbs(diamondCorner.y() - diamondRect.center().y()) < 1.0,
                  QStringLiteral("A diamond snaps to its side vertex, not the bounding-box edge midpoint"),
                  QStringLiteral("corner=(%1,%2) right=%3")
                      .arg(diamondCorner.x())
                      .arg(diamondCorner.y())
                      .arg(diamondRect.right()));

        auto* ellipse = ShapeFactory::Create(ShapeType::ELLIPSE);
        ellipse->SetContentSize(QSizeF(160.0, 120.0));
        ellipse->setPos(QPointF(560.0, 330.0));
        const QPointF ellipseEdge = CanvasScene::AttachmentPoint(ellipse, QPointF(760.0, 390.0), 4.0);
        const QRectF ellipseRect = ellipse->mapRectToScene(ellipse->ContentRect());
        ctx.Check(
            qAbs(ellipseEdge.x() - (ellipseRect.right() + 4.0)) < 1.0 &&
                qAbs(ellipseEdge.y() - ellipseRect.center().y()) < 1.0,
            QStringLiteral("An ellipse snaps to the rightmost outline point"),
            QStringLiteral("edge=(%1,%2) right=%3").arg(ellipseEdge.x()).arg(ellipseEdge.y()).arg(ellipseRect.right()));

        // 特征点附近自动校准：矩形边中点 8px 内吸到中点；偏离中点的普通边位置保持原投影；
        // 靠近角点的边位置校准到角点。
        const QPointF nearMiddle = CanvasScene::AttachmentPoint(rect, QPointF(388.0, 330.0), 4.0);
        const QPointF plainEdge = CanvasScene::AttachmentPoint(rect, QPointF(410.0, 330.0), 4.0);
        const QPointF plainBase(410.0, targetRect.bottom());
        const QPointF plainOutward = plainBase - targetRect.center();
        const QPointF plainExpected =
            plainBase +
            plainOutward / qSqrt(plainOutward.x() * plainOutward.x() + plainOutward.y() * plainOutward.y()) * 4.0;
        const QPointF nearCorner = CanvasScene::AttachmentPoint(rect, QPointF(452.0, 330.0), 4.0);
        const QPointF bottomMiddle(targetRect.center().x(), targetRect.bottom() + 4.0);
        ctx.Check(QLineF(nearMiddle, bottomMiddle).length() < 1.0 && QLineF(plainEdge, plainExpected).length() < 1.0 &&
                      QLineF(nearCorner, outBottomRight).length() < 1.0,
                  QStringLiteral("Near a midpoint it snaps to the midpoint, a plain edge spot stays, near a corner it "
                                 "snaps to the corner"),
                  QStringLiteral("nearMiddle=(%1,%2) plain=(%3,%4) corner=(%5,%6)")
                      .arg(nearMiddle.x())
                      .arg(nearMiddle.y())
                      .arg(plainEdge.x())
                      .arg(plainEdge.y())
                      .arg(nearCorner.x())
                      .arg(nearCorner.y()));
        const QPointF ellipsePlain = CanvasScene::AttachmentPoint(ellipse, QPointF(755.0, 335.0), 4.0);
        ctx.Check(qAbs(ellipsePlain.y() - ellipseRect.center().y()) > 5.0 && ellipsePlain.x() < ellipseRect.right() &&
                      ellipsePlain.x() > ellipseRect.center().x(),
                  QStringLiteral("Away from the poles an ellipse snaps anywhere on the outline"),
                  QStringLiteral("plain=(%1,%2) centerY=%3")
                      .arg(ellipsePlain.x())
                      .arg(ellipsePlain.y())
                      .arg(ellipseRect.center().y()));
        delete diamond;
        delete ellipse;

        scene.clearSelection();
        rect->setSelected(true);
        scene.DeleteSelected();
        ctx.Check(scene.CanvasItemCount() == 1 && line->StartBinding().isEmpty(),
                  QStringLiteral("Deleting the target clears the binding and keeps the arrow"),
                  QStringLiteral("count=%1 binding=%2")
                      .arg(scene.CanvasItemCount())
                      .arg(line->StartBinding().isEmpty() ? QStringLiteral("empty") : QStringLiteral("set")));
        undo.undo();
        ctx.Check(scene.CanvasItemCount() == 2 && !line->StartBinding().isEmpty(),
                  QStringLiteral("Undo restores the shape and the binding together"),
                  QStringLiteral("count=%1 binding=%2")
                      .arg(scene.CanvasItemCount())
                      .arg(line->StartBinding().isEmpty() ? QStringLiteral("empty") : QStringLiteral("set")));
    }

    // 撤销 / 重做目标移动后，绑定箭头由场景在栈位置变化时重算，不会停在旧位置。
    {
        CanvasScene scene;
        scene.ApplyCanvasSize(QSizeF(800.0, 600.0));
        scene.SetMode(ToolMode::EDIT);
        QUndoStack undo;
        scene.SetUndoStack(&undo);

        auto* rect = ShapeFactory::Create(ShapeType::RECTANGLE);
        rect->SetContentSize(QSizeF(160.0, 120.0));
        rect->setPos(QPointF(200.0, 150.0));
        scene.AddItemsWithUndo({rect}, QStringLiteral("Add rect"));

        auto* line = new StraightLineItem();
        line->SetEndpoints(QPointF(0.0, 210.0), QPointF(180.0, 210.0), QColor(QStringLiteral("#1E293B")), 2.0);
        QJsonObject binding;
        binding.insert(QStringLiteral("elementId"), rect->Uid());
        binding.insert(QStringLiteral("gap"), 4.0);
        line->SetStartBinding(binding);
        scene.AddItemsWithUndo({line}, QStringLiteral("Add arrow"));
        scene.SyncArrowBindings();

        const QSizeF size = rect->ContentRect().size();
        ItemPlacementList before;
        before.append(ItemPlacement{rect, QPointF(200.0, 150.0), size});
        rect->setPos(QPointF(300.0, 150.0));
        ItemPlacementList after;
        after.append(ItemPlacement{rect, QPointF(300.0, 150.0), size});
        undo.push(new GeometryCommand(&scene, before, after, QStringLiteral("Move rect")));

        const QPointF moved = line->mapToScene(line->StrokePoints().first());
        ctx.Check(qAbs(moved.x() - 296.0) < 1.0, QStringLiteral("After moving the target the arrow hugs the new spot"),
                  QStringLiteral("startX=%1").arg(moved.x()));

        undo.undo();
        const QPointF restored = line->mapToScene(line->StrokePoints().first());
        ctx.Check(qAbs(restored.x() - 196.0) < 1.0, QStringLiteral("Undo re-attaches the arrow to the old spot"),
                  QStringLiteral("startX=%1").arg(restored.x()));

        undo.redo();
        const QPointF redone = line->mapToScene(line->StrokePoints().first());
        ctx.Check(qAbs(redone.x() - 296.0) < 1.0, QStringLiteral("Redo follows the move again"),
                  QStringLiteral("startX=%1").arg(redone.x()));
    }

    // 端点句柄：拖离目标超过 12px 解绑，拖回目标边缘重新绑定。
    {
        CanvasScene scene;
        scene.ApplyCanvasSize(QSizeF(800.0, 600.0));
        scene.SetMode(ToolMode::EDIT);
        QUndoStack undo;
        scene.SetUndoStack(&undo);

        auto* rect = ShapeFactory::Create(ShapeType::RECTANGLE);
        rect->SetContentSize(QSizeF(160.0, 120.0));
        rect->setPos(QPointF(300.0, 150.0));
        scene.AddItemsWithUndo({rect}, QStringLiteral("Add rect"));

        auto* line = new StraightLineItem();
        line->SetEndpoints(QPointF(0.0, 210.0), QPointF(280.0, 210.0), QColor(QStringLiteral("#1E293B")), 2.0);
        QJsonObject binding;
        binding.insert(QStringLiteral("elementId"), rect->Uid());
        binding.insert(QStringLiteral("gap"), 4.0);
        line->SetStartBinding(binding);
        scene.AddItemsWithUndo({line}, QStringLiteral("Add arrow"));

        ctx.Check(line->CustomHandles().size() == 2, QStringLiteral("A line exposes two endpoint handles"),
                  QStringLiteral("count=%1").arg(line->CustomHandles().size()));
        line->BeginCustomHandleDrag(CanvasItem::CUSTOM_0, QPointF(100.0, 100.0));
        line->ApplyCustomHandleDrag(CanvasItem::CUSTOM_0, QPointF(100.0, 100.0));
        ctx.Check(line->StartBinding().isEmpty(), QStringLiteral("Dragging an endpoint off the shape unbinds it"),
                  QStringLiteral("binding=%1")
                      .arg(line->StartBinding().isEmpty() ? QStringLiteral("empty") : QStringLiteral("set")));

        line->ApplyCustomHandleDrag(CanvasItem::CUSTOM_0, QPointF(290.0, 210.0));
        const QPointF attached = line->mapToScene(line->StrokePoints().first());
        ctx.Check(!line->StartBinding().isEmpty() && qAbs(attached.x() - 296.0) < 1.0,
                  QStringLiteral("Dragging it back to the edge rebinds and hugs it"),
                  QStringLiteral("x=%1 binding=%2")
                      .arg(attached.x())
                      .arg(line->StartBinding().isEmpty() ? QStringLiteral("empty") : QStringLiteral("set")));
    }

    // 直线非端点部分命中时只整体移动，不出现缩放手柄，也不会改两端间距。
    {
        CanvasScene scene;
        scene.ApplyCanvasSize(QSizeF(800.0, 600.0));
        scene.SetMode(ToolMode::EDIT);
        QUndoStack undo;
        scene.SetUndoStack(&undo);

        auto* line = new StraightLineItem();
        line->SetEndpoints(QPointF(100.0, 100.0), QPointF(300.0, 100.0), QColor(QStringLiteral("#1E293B")), 2.0);
        scene.AddItemsWithUndo({line}, QStringLiteral("Add line"));
        line->setSelected(true);

        const QPointF middle(200.0, 100.0);
        const QPointF posBefore = line->pos();
        const qreal lengthBefore =
            QLineF(line->mapToScene(line->StrokePoints().first()), line->mapToScene(line->StrokePoints().constLast()))
                .length();
        bool endpointOnly = true;
        for (const HandleSpec& spec : line->CustomHandles()) {
            endpointOnly = endpointOnly && QLineF(spec.position, middle).length() > 1.0;
        }
        ctx.Check(endpointOnly && !line->HasSelectionFrame(),
                  QStringLiteral("A line has no draggable middle handle and shows no box"),
                  QStringLiteral("endpointOnly=%1 framed=%2").arg(endpointOnly).arg(line->HasSelectionFrame()));

        CanvasItemInteraction drag(line);
        drag.BeginMove(middle);
        drag.ApplyMove(middle + QPointF(40.0, 30.0));
        drag.FinishInteraction();
        const qreal lengthAfter =
            QLineF(line->mapToScene(line->StrokePoints().first()), line->mapToScene(line->StrokePoints().constLast()))
                .length();
        ctx.Check(qAbs(lengthAfter - lengthBefore) < 0.5 && qAbs(line->pos().x() - posBefore.x() - 40.0) < 0.5 &&
                      qAbs(line->pos().y() - posBefore.y() - 30.0) < 0.5,
                  QStringLiteral("Dragging a line middle only moves it, length unchanged"),
                  QStringLiteral("length=%1->%2 pos=(%3,%4)->(%5,%6)")
                      .arg(lengthBefore)
                      .arg(lengthAfter)
                      .arg(posBefore.x())
                      .arg(posBefore.y())
                      .arg(line->pos().x())
                      .arg(line->pos().y()));
    }

    // 曲线非端点、非拐点部分命中时只整体移动，不拉伸曲线长度。
    {
        CanvasScene scene;
        scene.ApplyCanvasSize(QSizeF(800.0, 600.0));
        scene.SetMode(ToolMode::EDIT);
        QUndoStack undo;
        scene.SetUndoStack(&undo);

        auto* curve = new CurveItem();
        curve->SetStrokePoints(
            {QPointF(40.0, 320.0), QPointF(150.0, 300.0), QPointF(260.0, 320.0), QPointF(340.0, 360.0)},
            QColor(QStringLiteral("#1E293B")), 2.0);
        scene.AddItemsWithUndo({curve}, QStringLiteral("Add curve"));
        curve->setSelected(true);
        ctx.Check(
            curve->CustomHandles().size() == 2, QStringLiteral("A smoothed curve keeps only end handles"),
            QStringLiteral("handles=%1 knots=%2").arg(curve->CustomHandles().size()).arg(curve->StrokePoints().size()));

        const QPointF middle =
            (curve->mapToScene(curve->StrokePoints().at(1)) + curve->mapToScene(curve->StrokePoints().at(2))) / 2.0;
        const QPointF posBefore = curve->pos();
        auto polylineLength = [&curve]() {
            const QVector<QPointF> points = curve->StrokePoints();
            qreal length = 0.0;
            for (int i = 1; i < points.size(); ++i) {
                length += QLineF(curve->mapToScene(points.at(i - 1)), curve->mapToScene(points.at(i))).length();
            }
            return length;
        };
        const qreal lengthBefore = polylineLength();
        bool knotFree = true;
        for (const HandleSpec& spec : curve->CustomHandles()) {
            knotFree = knotFree && QLineF(spec.position, curve->mapFromScene(middle)).length() > 1.0;
        }
        ctx.Check(knotFree && !curve->HasSelectionFrame(),
                  QStringLiteral("Non-endpoint non-knot parts of a curve expose no handle"),
                  QStringLiteral("knotFree=%1 framed=%2").arg(knotFree).arg(curve->HasSelectionFrame()));

        CanvasItemInteraction drag(curve);
        drag.BeginMove(middle);
        drag.ApplyMove(middle + QPointF(40.0, 30.0));
        drag.FinishInteraction();
        const qreal lengthAfter = polylineLength();
        ctx.Check(qAbs(lengthAfter - lengthBefore) < 0.5 && qAbs(curve->pos().x() - posBefore.x() - 40.0) < 0.5 &&
                      qAbs(curve->pos().y() - posBefore.y() - 30.0) < 0.5,
                  QStringLiteral("Dragging such a part only moves the item, length unchanged"),
                  QStringLiteral("length=%1->%2 pos=(%3,%4)->(%5,%6)")
                      .arg(lengthBefore)
                      .arg(lengthAfter)
                      .arg(posBefore.x())
                      .arg(posBefore.y())
                      .arg(curve->pos().x())
                      .arg(curve->pos().y()));
    }

    // 曲线两端：首尾句柄拖到图形边缘就吸附并绑定，目标移动后端点跟随，拖离则解绑。
    // 绑定只对图形生效：文字不参与吸附。
    {
        CanvasScene scene;
        scene.ApplyCanvasSize(QSizeF(800.0, 600.0));
        scene.SetMode(ToolMode::EDIT);
        QUndoStack undo;
        scene.SetUndoStack(&undo);

        auto* rect = ShapeFactory::Create(ShapeType::RECTANGLE);
        rect->SetContentSize(QSizeF(160.0, 120.0));
        rect->setPos(QPointF(300.0, 150.0));
        scene.AddItemsWithUndo({rect}, QStringLiteral("Add rect"));

        auto* curve = new CurveItem();
        curve->SetStrokePoints(
            {QPointF(20.0, 300.0), QPointF(140.0, 250.0), QPointF(240.0, 330.0), QPointF(280.0, 300.0)},
            QColor(QStringLiteral("#1E293B")), 2.0);
        scene.AddItemsWithUndo({curve}, QStringLiteral("Add curve"));

        const int knotCount = curve->StrokePoints().size();
        ctx.Check(curve->CustomHandles().size() == knotCount && !curve->HasSelectionFrame(),
                  QStringLiteral("No selection box is drawn; each endpoint and knot gets an edit square"),
                  QStringLiteral("count=%1 knots=%2").arg(curve->CustomHandles().size()).arg(knotCount));

        const QPointF middleKnot = curve->mapToScene(curve->StrokePoints().at(1));
        const QPointF movedKnot = middleKnot + QPointF(30.0, -20.0);
        curve->BeginCustomHandleDrag(CanvasItem::CUSTOM_1 + 1, middleKnot);
        curve->ApplyCustomHandleDrag(CanvasItem::CUSTOM_1 + 1, movedKnot);
        const QPointF knotAfter = curve->mapToScene(curve->StrokePoints().at(1));
        ctx.Check(curve->StrokePoints().size() == knotCount && QLineF(knotAfter, movedKnot).length() < 1.0,
                  QStringLiteral("Dragging an inner knot reshapes without changing the node count"),
                  QStringLiteral("count=%1 knot=(%2,%3)")
                      .arg(curve->StrokePoints().size())
                      .arg(knotAfter.x())
                      .arg(knotAfter.y()));

        curve->BeginCustomHandleDrag(CanvasItem::CUSTOM_1, QPointF(280.0, 300.0));
        curve->ApplyCustomHandleDrag(CanvasItem::CUSTOM_1, QPointF(300.0, 210.0));
        const QPointF attached = curve->mapToScene(curve->StrokePoints().constLast());
        ctx.Check(curve->EndBinding().value(QStringLiteral("elementId")).toString() == rect->Uid() &&
                      qAbs(attached.x() - 296.0) < 1.0,
                  QStringLiteral("Dragging a curve endpoint to an edge binds and hugs it"),
                  QStringLiteral("x=%1 binding=%2")
                      .arg(attached.x())
                      .arg(curve->EndBinding().isEmpty() ? QStringLiteral("empty") : QStringLiteral("set")));

        rect->setPos(QPointF(400.0, 150.0));
        scene.SyncArrowBindings();
        const QPointF followed = curve->mapToScene(curve->StrokePoints().constLast());
        ctx.Check(qAbs(followed.x() - 396.0) < 1.0, QStringLiteral("A bound curve endpoint follows the target"),
                  QStringLiteral("x=%1").arg(followed.x()));

        // 已绑定的曲线：拖中段不能让端点被拉回而中间控制点继续平移，长度保持不变。
        curve->setSelected(true);
        const QVector<QPointF> beforePoints = curve->StrokePoints();
        qreal boundLengthBefore = 0.0;
        for (int i = 1; i < beforePoints.size(); ++i) {
            boundLengthBefore +=
                QLineF(curve->mapToScene(beforePoints.at(i - 1)), curve->mapToScene(beforePoints.at(i))).length();
        }
        const QPointF bodyMiddle =
            (curve->mapToScene(beforePoints.at(1)) + curve->mapToScene(beforePoints.at(2))) / 2.0;
        const QPointF boundPosBefore = curve->pos();
        CanvasItemInteraction bodyDrag(curve);
        bodyDrag.BeginMove(bodyMiddle);
        bodyDrag.ApplyMove(bodyMiddle + QPointF(50.0, 35.0));
        bodyDrag.FinishInteraction();
        scene.SyncArrowBindings();
        const QVector<QPointF> afterPoints = curve->StrokePoints();
        qreal boundLengthAfter = 0.0;
        for (int i = 1; i < afterPoints.size(); ++i) {
            boundLengthAfter +=
                QLineF(curve->mapToScene(afterPoints.at(i - 1)), curve->mapToScene(afterPoints.at(i))).length();
        }
        ctx.Check(qAbs(boundLengthAfter - boundLengthBefore) < 0.5 && curve->pos() == boundPosBefore,
                  QStringLiteral("Dragging a bound curve middle does not stretch it"),
                  QStringLiteral("length=%1->%2 pos=(%3,%4)->(%5,%6)")
                      .arg(boundLengthBefore)
                      .arg(boundLengthAfter)
                      .arg(boundPosBefore.x())
                      .arg(boundPosBefore.y())
                      .arg(curve->pos().x())
                      .arg(curve->pos().y()));

        curve->ApplyCustomHandleDrag(CanvasItem::CUSTOM_1, QPointF(120.0, 420.0));
        ctx.Check(curve->EndBinding().isEmpty(), QStringLiteral("Dragging the endpoint off unbinds it"),
                  QStringLiteral("binding=%1")
                      .arg(curve->EndBinding().isEmpty() ? QStringLiteral("empty") : QStringLiteral("set")));

        auto* text = new TextItem();
        text->SetTextFormat(QStringLiteral("Text"), text->TextFont(), QColor(QStringLiteral("#1E293B")));
        text->setPos(QPointF(60.0, 60.0));
        scene.AddItemsWithUndo({text}, QStringLiteral("Add text"));
        const QRectF textRect = text->mapRectToScene(text->ContentRect());
        ctx.Check(scene.BindableShapeAt(textRect.center(), 12.0) == nullptr,
                  QStringLiteral("Text items are no bind targets"),
                  QStringLiteral("center=%1,%2").arg(textRect.center().x()).arg(textRect.center().y()));
    }

    // 容器文字：容器移动 / 缩放后文字回到容器中心。
    {
        CanvasScene scene;
        scene.ApplyCanvasSize(QSizeF(800.0, 600.0));
        scene.SetMode(ToolMode::EDIT);
        QUndoStack undo;
        scene.SetUndoStack(&undo);

        auto* rect = ShapeFactory::Create(ShapeType::RECTANGLE);
        rect->SetContentSize(QSizeF(200.0, 120.0));
        rect->setPos(QPointF(100.0, 80.0));
        scene.AddItemsWithUndo({rect}, QStringLiteral("Add container"));

        auto* text = new TextItem();
        text->SetTextFormat(
            QStringLiteral("Container wrap test: this is a long run of text that must wrap to the container width."),
            text->TextFont(), QColor(QStringLiteral("#1E293B")));
        text->SetContainerUid(rect->Uid());
        // 新契约：容器文字的位置由 pos 派生偏移决定，绑定不再强制居中；
        // 测试把文字先放到容器中心，让折行宽与居中断言在“偏移为零”的前提上成立。
        const QRectF containerRect0 = rect->mapRectToScene(rect->ContentRect());
        text->setPos(containerRect0.center() -
                     QPointF(text->NaturalSize().width() / 2.0, text->NaturalSize().height() / 2.0));
        scene.AddItemsWithUndo({text}, QStringLiteral("Add text"));

        scene.SyncContainerTexts();
        const QStringList wrapped = text->WrappedLines(text->ContentSize().width());
        ctx.Check(wrapped.size() > 1 && qAbs(text->ContentSize().width() - 200.0) < 1.0,
                  QStringLiteral("Container text wraps to the container width"),
                  QStringLiteral("lines=%1 width=%2").arg(wrapped.size()).arg(text->ContentSize().width()));
        const QFontMetricsF metrics(text->TextFont());
        const qreal expectedHeight = metrics.lineSpacing() * wrapped.size() + 10.0;
        ctx.Check(qAbs(text->ContentSize().height() - expectedHeight) < 0.5,
                  QStringLiteral("Container text keeps the Excalidraw 5px vertical padding"),
                  QStringLiteral("height=%1 expected=%2").arg(text->ContentSize().height()).arg(expectedHeight));
        const QPointF textCenter = text->mapToScene(text->ContentRect().center());
        const QRectF container = rect->mapRectToScene(rect->ContentRect());
        ctx.Check(qAbs(textCenter.x() - container.center().x()) < 1.0 &&
                      qAbs(textCenter.y() - container.center().y()) < 1.0,
                  QStringLiteral("Container text sits at the container centre"),
                  QStringLiteral("text=(%1,%2) container=(%3,%4)")
                      .arg(textCenter.x())
                      .arg(textCenter.y())
                      .arg(container.center().x())
                      .arg(container.center().y()));

        rect->SetContentSize(QSizeF(300.0, 220.0));
        scene.SyncContainerTexts();
        const QPointF movedCenter = text->mapToScene(text->ContentRect().center());
        const QRectF resized = rect->mapRectToScene(rect->ContentRect());
        ctx.Check(qAbs(movedCenter.x() - resized.center().x()) < 1.0 &&
                      qAbs(movedCenter.y() - resized.center().y()) < 1.0,
                  QStringLiteral("Resizing the container keeps the text centred"),
                  QStringLiteral("text=(%1,%2) container=(%3,%4)")
                      .arg(movedCenter.x())
                      .arg(movedCenter.y())
                      .arg(resized.center().x())
                      .arg(resized.center().y()));

        scene.clearSelection();
        rect->setSelected(true);
        scene.DeleteSelected();
        ctx.Check(scene.CanvasItemCount() == 0, QStringLiteral("Deleting the container deletes its text too"),
                  QStringLiteral("count=%1").arg(scene.CanvasItemCount()));
    }

    // 文字归属：解绑保留当前位置与尺寸，撤销回到容器内的排版。
    {
        CanvasScene scene;
        scene.ApplyCanvasSize(QSizeF(800.0, 600.0));
        scene.SetMode(ToolMode::EDIT);
        QUndoStack undo;
        scene.SetUndoStack(&undo);

        auto* rect = ShapeFactory::Create(ShapeType::RECTANGLE);
        rect->SetContentSize(QSizeF(200.0, 120.0));
        rect->setPos(QPointF(100.0, 80.0));
        auto* text = new TextItem();
        text->SetTextFormat(QStringLiteral("Attached text"), text->TextFont(), QColor(QStringLiteral("#1E293B")));
        text->SetContainerUid(rect->Uid());
        scene.AddItemsWithUndo({rect, text}, QStringLiteral("Add container and text"));
        scene.SyncContainerTexts();

        const QString boundUid = text->ContainerUid();
        const QPointF boundPos = text->pos();
        const QSizeF boundSize = text->ContentSize();
        ctx.Check(scene.SetTextContainer(text, QString(), QStringLiteral("Unbind text")) &&
                      text->ContainerUid().isEmpty(),
                  QStringLiteral("Unbinding clears containerId"), QStringLiteral("uid=%1").arg(text->ContainerUid()));
        ctx.Check(text->pos() == boundPos && text->ContentSize() == boundSize,
                  QStringLiteral("Unbinding keeps the current position and size"),
                  QStringLiteral("pos=(%1,%2) size=(%3,%4)")
                      .arg(text->pos().x())
                      .arg(text->pos().y())
                      .arg(text->ContentSize().width())
                      .arg(text->ContentSize().height()));
        undo.undo();
        ctx.Check(text->ContainerUid() == boundUid, QStringLiteral("Undo restores the ownership"),
                  QStringLiteral("uid=%1").arg(text->ContainerUid()));
    }

    // 拖进图形：文字中心命中矩形时绑定并按容器宽度折行，撤销回到自由文字的位置。
    {
        CanvasScene scene;
        scene.ApplyCanvasSize(QSizeF(800.0, 600.0));
        scene.SetMode(ToolMode::EDIT);
        QUndoStack undo;
        scene.SetUndoStack(&undo);

        auto* rect = ShapeFactory::Create(ShapeType::RECTANGLE);
        rect->SetContentSize(QSizeF(200.0, 120.0));
        rect->setPos(QPointF(100.0, 80.0));
        auto* text = new TextItem();
        text->SetTextFormat(QStringLiteral("Free text"), text->TextFont(), QColor(QStringLiteral("#1E293B")));
        scene.AddItemsWithUndo({rect, text}, QStringLiteral("Add rect and free text"));

        // 把文字中心对准矩形中心，模拟拖拽落入图形内部。
        const QPointF rectCenter = rect->mapRectToScene(rect->ContentRect()).center();
        const QSizeF textSize = text->ContentSize();
        text->setPos(rectCenter - QPointF(textSize.width() / 2.0, textSize.height() / 2.0));
        ctx.Check(scene.ContainerShapeForText(text) == rect,
                  QStringLiteral("A text centred inside a shape picks up its container"));
        const TextItemState beforeState = text->State();
        const QString rectUid = rect->Uid();
        ctx.Check(scene.SetTextContainer(text, rectUid, QString(), beforeState, QStringLiteral("Bind text")) &&
                      text->ContainerUid() == rectUid,
                  QStringLiteral("Dropping text onto a shape binds it"),
                  QStringLiteral("uid=%1").arg(text->ContainerUid()));
        const QRectF containerRect = rect->mapRectToScene(rect->ContentRect());
        ctx.Check(qAbs(text->ContentSize().width() - containerRect.width()) < 1.0,
                  QStringLiteral("Once bound the text wraps to the container width"),
                  QStringLiteral("w=%1 container=%2").arg(text->ContentSize().width()).arg(containerRect.width()));
        undo.undo();
        ctx.Check(
            text->ContainerUid().isEmpty() && text->pos() == beforeState.pos,
            QStringLiteral("Undo returns to the free text position and size"),
            QStringLiteral("uid=%1 pos=(%2,%3)").arg(text->ContainerUid()).arg(text->pos().x()).arg(text->pos().y()));
    }

    // 换类型：原图元带容器文字时，文字要跟着新图元的 uid，撤销再指回旧 uid。
    {
        CanvasScene scene;
        scene.ApplyCanvasSize(QSizeF(800.0, 600.0));
        scene.SetMode(ToolMode::EDIT);
        QUndoStack undo;
        scene.SetUndoStack(&undo);

        auto* sector = ShapeFactory::Create(ShapeType::SECTOR);
        sector->SetContentSize(QSizeF(180.0, 180.0));
        sector->setPos(QPointF(100.0, 100.0));
        auto* text = new TextItem();
        text->SetTextFormat(QStringLiteral("Sector text"), text->TextFont(), QColor(QStringLiteral("#1E293B")));
        text->SetContainerUid(sector->Uid());
        scene.AddItemsWithUndo({sector, text}, QStringLiteral("Add sector and text"));
        scene.SyncContainerTexts();

        const QString oldUid = sector->Uid();
        CanvasItem* arc = scene.ConvertItemType(sector, QStringLiteral("arc"));
        const QString newUid = arc ? arc->Uid() : QString();
        ctx.Check(arc && !newUid.isEmpty() && newUid != oldUid && text->ContainerUid() == newUid,
                  QStringLiteral("After a type switch the container text points at the new item"),
                  QStringLiteral("old=%1 new=%2 text=%3").arg(oldUid, newUid, text->ContainerUid()));
        undo.undo();
        ctx.Check(text->ContainerUid() == oldUid, QStringLiteral("Undo points the text back at the old item"),
                  QStringLiteral("text=%1 old=%2").arg(text->ContainerUid(), oldUid));
    }

    // 换类型不改层 / 层内高度 / 组归属：新对象从 CanvasItem 默认值出发（layer=0、
    // zOrder=-1、groupId=0），必须在 Attach 之前把原值带过去。
    {
        CanvasScene scene;
        scene.ApplyCanvasSize(QSizeF(800.0, 600.0));
        scene.SetMode(ToolMode::EDIT);
        QUndoStack undo;
        scene.SetUndoStack(&undo);
        scene.AddLayerWithUndo(QStringLiteral("Layer 2"));
        const int secondLayer = scene.Layers().constLast().id;

        auto* sector = ShapeFactory::Create(ShapeType::SECTOR);
        sector->SetContentSize(QSizeF(140.0, 140.0));
        sector->setPos(QPointF(80.0, 80.0));
        sector->SetLayerId(secondLayer);
        sector->SetZOrder(7);
        auto* rect = ShapeFactory::Create(ShapeType::RECTANGLE);
        rect->SetContentSize(QSizeF(120.0, 90.0));
        rect->setPos(QPointF(320.0, 80.0));
        rect->SetLayerId(secondLayer);
        rect->SetZOrder(8);
        scene.AddItemsWithUndo({sector, rect}, QStringLiteral("Add pair on layer 2"));
        const int groupId =
            scene.AssignNewGroupWithUndo({sector, rect}, nullptr, QStringLiteral("Pair"), QStringLiteral("Group pair"));

        const int layerBefore = sector->LayerId();
        const int zBefore = sector->ZOrder();
        CanvasItem* arc = scene.ConvertItemType(sector, QStringLiteral("arc"));
        ctx.Check(arc && arc->LayerId() == layerBefore && arc->ZOrder() == zBefore && arc->GroupId() == groupId,
                  QStringLiteral("A type switch keeps the layer, the stacking height and the group"),
                  QStringLiteral("layer=%1/%2 z=%3/%4 group=%5/%6")
                      .arg(arc ? arc->LayerId() : -1)
                      .arg(layerBefore)
                      .arg(arc ? arc->ZOrder() : -1)
                      .arg(zBefore)
                      .arg(arc ? arc->GroupId() : -1)
                      .arg(groupId));
    }

    // 已绑定的文字在容器内拖动：松手就是普通位移，归属不变，入一条 Move item 记录。
    {
        CanvasScene scene;
        scene.ApplyCanvasSize(QSizeF(800.0, 600.0));
        scene.SetMode(ToolMode::EDIT);
        QUndoStack undo;
        scene.SetUndoStack(&undo);

        auto* rect = ShapeFactory::Create(ShapeType::RECTANGLE);
        rect->SetContentSize(QSizeF(200.0, 120.0));
        rect->setPos(QPointF(100.0, 80.0));
        auto* text = new TextItem();
        text->SetTextFormat(QStringLiteral("Container text"), text->TextFont(), QColor(QStringLiteral("#1E293B")));
        text->SetContainerUid(rect->Uid());
        scene.AddItemsWithUndo({rect, text}, QStringLiteral("Add container and text"));
        scene.SyncContainerTexts();

        CanvasView view(&scene);
        text->setSelected(true);
        CanvasItemInteraction drag(text);
        const QPointF startCenter = text->mapToScene(text->ContentRect().center());
        const int indexBefore = undo.index();
        drag.BeginMove(startCenter);
        drag.ApplyMove(startCenter + QPointF(26.0, 18.0));
        drag.FinishInteraction();
        const QPointF endCenter = text->mapToScene(text->ContentRect().center());
        ctx.Check(qAbs(endCenter.x() - (startCenter.x() + 26.0)) < 0.5 &&
                      qAbs(endCenter.y() - (startCenter.y() + 18.0)) < 0.5,
                  QStringLiteral("Dragging container text keeps the dropped position"),
                  QStringLiteral("center=(%1,%2) start=(%3,%4)")
                      .arg(endCenter.x())
                      .arg(endCenter.y())
                      .arg(startCenter.x())
                      .arg(startCenter.y()));
        ctx.Check(text->ContainerUid() == rect->Uid(), QStringLiteral("Dragging it back does not change the binding"),
                  QStringLiteral("uid=%1").arg(text->ContainerUid()));
        ctx.Check(undo.index() == indexBefore + 1 && undo.text(undo.index() - 1) == CanvasItem::tr("Move item"),
                  QStringLiteral("Dragging inside the container records a plain move"),
                  QStringLiteral("index=%1->%2").arg(indexBefore).arg(undo.index()));
    }

    // 交互路径：拖住容器文字往外拖，拖拽全程与松手都不改归属，位移照常入撤销。
    {
        CanvasScene scene;
        scene.ApplyCanvasSize(QSizeF(800.0, 600.0));
        scene.SetMode(ToolMode::EDIT);
        QUndoStack undo;
        scene.SetUndoStack(&undo);

        auto* rect = ShapeFactory::Create(ShapeType::RECTANGLE);
        rect->SetContentSize(QSizeF(200.0, 120.0));
        rect->setPos(QPointF(100.0, 80.0));
        auto* text = new TextItem();
        text->SetTextFormat(QStringLiteral("Drag me"), text->TextFont(), QColor(QStringLiteral("#1E293B")));
        text->SetContainerUid(rect->Uid());
        scene.AddItemsWithUndo({rect, text}, QStringLiteral("Add container and text"));
        scene.SyncContainerTexts();

        const QPointF pressScene = text->mapToScene(text->ContentRect().center());
        QGraphicsSceneMouseEvent press(QEvent::GraphicsSceneMousePress);
        press.setScenePos(pressScene);
        press.setButton(Qt::LeftButton);
        press.setButtons(Qt::LeftButton);
        QApplication::sendEvent(&scene, &press);
        ctx.Check(scene.mouseGrabberItem() == text,
                  QStringLiteral("A press on container text is received by the text"));

        const QPointF dragScene = pressScene + QPointF(0.0, 260.0);
        QGraphicsSceneMouseEvent move(QEvent::GraphicsSceneMouseMove);
        move.setScenePos(dragScene);
        move.setButtons(Qt::LeftButton);
        QApplication::sendEvent(&scene, &move);
        const QPointF centerDuringDrag = text->mapToScene(text->ContentRect().center());
        ctx.Check(qAbs(centerDuringDrag.y() - dragScene.y()) < 0.5,
                  QStringLiteral("Dragging container text moves it anywhere"),
                  QStringLiteral("centerY=%1").arg(centerDuringDrag.y()));

        QGraphicsSceneMouseEvent release(QEvent::GraphicsSceneMouseRelease);
        release.setScenePos(dragScene);
        release.setButton(Qt::LeftButton);
        QApplication::sendEvent(&scene, &release);
        ctx.Check(text->ContainerUid() == rect->Uid(),
                  QStringLiteral("Dragging container text out never changes the binding"),
                  QStringLiteral("uid=%1").arg(text->ContainerUid()));
        const int undoIndex = undo.index();
        ctx.Check(undoIndex > 0 && undo.text(undoIndex - 1) == CanvasItem::tr("Move item"),
                  QStringLiteral("Dragging container text records a plain move"),
                  QStringLiteral("text=%1").arg(undoIndex > 0 ? undo.text(undoIndex - 1) : QString()));

        // 容器移动：文字按派生偏移跟随，相对容器的落点不变。
        const QPointF offsetBefore =
            text->mapToScene(text->ContentRect().center()) - rect->mapRectToScene(rect->ContentRect()).center();
        rect->setPos(rect->pos() + QPointF(60.0, 30.0));
        scene.SyncContainerTexts();
        const QPointF offsetAfter =
            text->mapToScene(text->ContentRect().center()) - rect->mapRectToScene(rect->ContentRect()).center();
        ctx.Check(qAbs(offsetAfter.x() - offsetBefore.x()) < 0.5 && qAbs(offsetAfter.y() - offsetBefore.y()) < 0.5,
                  QStringLiteral("Moving the container keeps the text offset"),
                  QStringLiteral("before=%1,%2 after=%3,%4")
                      .arg(offsetBefore.x())
                      .arg(offsetBefore.y())
                      .arg(offsetAfter.x())
                      .arg(offsetAfter.y()));
    }

    // 交互路径：自由文字拖进图形内部松手后绑定，并按容器宽度折行。
    {
        CanvasScene scene;
        scene.ApplyCanvasSize(QSizeF(800.0, 600.0));
        scene.SetMode(ToolMode::EDIT);
        QUndoStack undo;
        scene.SetUndoStack(&undo);

        auto* rect = ShapeFactory::Create(ShapeType::RECTANGLE);
        rect->SetContentSize(QSizeF(200.0, 120.0));
        rect->setPos(QPointF(100.0, 80.0));
        auto* text = new TextItem();
        text->SetTextFormat(QStringLiteral("Loose text"), text->TextFont(), QColor(QStringLiteral("#1E293B")));
        text->setPos(QPointF(480.0, 380.0));
        scene.AddItemsWithUndo({rect, text}, QStringLiteral("Add rect and loose text"));

        const QPointF pressScene = text->mapToScene(text->ContentRect().center());
        QGraphicsSceneMouseEvent press(QEvent::GraphicsSceneMousePress);
        press.setScenePos(pressScene);
        press.setButton(Qt::LeftButton);
        press.setButtons(Qt::LeftButton);
        QApplication::sendEvent(&scene, &press);

        const QPointF dropScene = rect->mapRectToScene(rect->ContentRect()).center();
        QGraphicsSceneMouseEvent move(QEvent::GraphicsSceneMouseMove);
        move.setScenePos(dropScene);
        move.setButtons(Qt::LeftButton);
        QApplication::sendEvent(&scene, &move);
        QGraphicsSceneMouseEvent release(QEvent::GraphicsSceneMouseRelease);
        release.setScenePos(dropScene);
        release.setButton(Qt::LeftButton);
        QApplication::sendEvent(&scene, &release);

        ctx.Check(text->ContainerUid().isEmpty(), QStringLiteral("Dropping free text into a shape never binds it"),
                  QStringLiteral("uid=%1 rect=%2").arg(text->ContainerUid(), rect->Uid()));
        const QPointF endCenter = text->mapToScene(text->ContentRect().center());
        ctx.Check(qAbs(endCenter.x() - dropScene.x()) < 0.5 && qAbs(endCenter.y() - dropScene.y()) < 0.5,
                  QStringLiteral("The free text stays where it was dropped"),
                  QStringLiteral("center=%1,%2 drop=%3,%4")
                      .arg(endCenter.x())
                      .arg(endCenter.y())
                      .arg(dropScene.x())
                      .arg(dropScene.y()));
    }

    // 侧位折行：文字整块在容器左 / 右外侧时按自然宽折行，回到容器上下方恢复容器宽。
    {
        CanvasScene scene;
        scene.ApplyCanvasSize(QSizeF(800.0, 600.0));
        scene.SetMode(ToolMode::EDIT);
        QUndoStack undo;
        scene.SetUndoStack(&undo);

        auto* rect = ShapeFactory::Create(ShapeType::RECTANGLE);
        rect->SetContentSize(QSizeF(200.0, 120.0));
        rect->setPos(QPointF(100.0, 80.0));
        auto* text = new TextItem();
        text->SetTextFormat(QStringLiteral("Side label"), text->TextFont(), QColor(QStringLiteral("#1E293B")));
        text->SetContainerUid(rect->Uid());
        scene.AddItemsWithUndo({rect, text}, QStringLiteral("Add container and side text"));
        scene.SyncContainerTexts();

        const qreal naturalWidth = text->NaturalSize().width();
        // 整块挪到容器左侧外：折行宽换成自然宽（紧凑侧标签）。
        text->setPos(QPointF(100.0 - 40.0 - text->ContentSize().width(), 140.0 - text->ContentSize().height() / 2.0));
        scene.SyncContainerTexts();
        ctx.Check(qAbs(text->ContentSize().width() - naturalWidth) < 1.0,
                  QStringLiteral("A text beside the container wraps to its natural width"),
                  QStringLiteral("w=%1 natural=%2").arg(text->ContentSize().width()).arg(naturalWidth));

        // 拖回容器正上方（横向与容器重叠）：恢复容器宽折行。
        text->setPos(QPointF(120.0, 40.0 - text->ContentSize().height()));
        scene.SyncContainerTexts();
        ctx.Check(qAbs(text->ContentSize().width() - 200.0) < 1.0,
                  QStringLiteral("Back over the container it wraps to the container width"),
                  QStringLiteral("w=%1").arg(text->ContentSize().width()));
    }

    // 等比缩放（驱动 1）：拖容器文字角柄按距离比改真实字号，撤销字号与几何一起回退。
    {
        CanvasScene scene;
        scene.ApplyCanvasSize(QSizeF(800.0, 600.0));
        scene.SetMode(ToolMode::EDIT);
        QUndoStack undo;
        scene.SetUndoStack(&undo);

        auto* rect = ShapeFactory::Create(ShapeType::RECTANGLE);
        rect->SetContentSize(QSizeF(200.0, 120.0));
        rect->setPos(QPointF(100.0, 80.0));
        auto* text = new TextItem();
        text->SetTextFormat(QStringLiteral("Scale me"), text->TextFont(), QColor(QStringLiteral("#1E293B")));
        text->SetContainerUid(rect->Uid());
        scene.AddItemsWithUndo({rect, text}, QStringLiteral("Add container and text"));
        scene.SyncContainerTexts();

        const qreal startPt = text->TextFont().pointSizeF();
        const QRectF frame = text->mapRectToScene(text->FrameRect());
        CanvasItemInteraction drag(text);
        drag.BeginResize(CanvasItem::TOP_LEFT, frame.topLeft());
        drag.ApplyResize(frame.topLeft() + QPointF(-10.0, -10.0), Qt::NoModifier);
        drag.FinishInteraction();
        // 锚角在右下：距离比 = 新指针到右下角 / 起始指针到右下角。
        const qreal anchorDist = QLineF(frame.topLeft(), frame.bottomRight()).length();
        const qreal expectPt =
            startPt * QLineF(frame.topLeft() + QPointF(-10.0, -10.0), frame.bottomRight()).length() / anchorDist;
        ctx.Check(
            qAbs(text->TextFont().pointSizeF() - expectPt) < 0.6 && text->TextFont().pointSizeF() > startPt,
            QStringLiteral("Dragging the text corner scales the real font size"),
            QStringLiteral("pt=%1 expect=%2 start=%3").arg(text->TextFont().pointSizeF()).arg(expectPt).arg(startPt));
        const int indexAfter = undo.index();
        undo.undo();
        ctx.Check(qAbs(text->TextFont().pointSizeF() - startPt) < 0.01,
                  QStringLiteral("Undo restores the font size with the geometry"),
                  QStringLiteral("pt=%1 start=%2").arg(text->TextFont().pointSizeF()).arg(startPt));
        ctx.Check(undo.index() == indexAfter - 1, QStringLiteral("Font scaling commits as one undo entry"),
                  QStringLiteral("index=%1->%2").arg(indexAfter).arg(undo.index()));
    }

    // 等比缩放（驱动 2）：缩放容器图形时内部文字字号随宽比缩放，撤销一体回退。
    {
        CanvasScene scene;
        scene.ApplyCanvasSize(QSizeF(900.0, 700.0));
        scene.SetMode(ToolMode::EDIT);
        QUndoStack undo;
        scene.SetUndoStack(&undo);

        auto* rect = ShapeFactory::Create(ShapeType::RECTANGLE);
        rect->SetContentSize(QSizeF(200.0, 120.0));
        rect->setPos(QPointF(100.0, 80.0));
        auto* text = new TextItem();
        text->SetTextFormat(QStringLiteral("Follow me"), text->TextFont(), QColor(QStringLiteral("#1E293B")));
        text->SetContainerUid(rect->Uid());
        scene.AddItemsWithUndo({rect, text}, QStringLiteral("Add container and text"));
        scene.SyncContainerTexts();

        const qreal startPt = text->TextFont().pointSizeF();
        const QRectF frame = rect->mapRectToScene(rect->FrameRect());
        CanvasItemInteraction drag(rect);
        drag.BeginResize(CanvasItem::BOTTOM_RIGHT, frame.bottomRight());
        drag.ApplyResize(frame.bottomRight() + QPointF(100.0, 60.0), Qt::NoModifier);
        scene.SyncContainerTexts();
        drag.FinishInteraction();
        ctx.Check(qAbs(rect->ContentSize().width() - 300.0) < 1.0,
                  QStringLiteral("Resizing the container reaches the new width"),
                  QStringLiteral("w=%1").arg(rect->ContentSize().width()));
        ctx.Check(qAbs(text->TextFont().pointSizeF() - startPt * 1.5) < 0.01,
                  QStringLiteral("Resizing the container scales the bound text font"),
                  QStringLiteral("pt=%1 expect=%2 start=%3")
                      .arg(text->TextFont().pointSizeF())
                      .arg(startPt * 1.5)
                      .arg(startPt));
        const int indexAfter = undo.index();
        undo.undo();
        ctx.Check(qAbs(text->TextFont().pointSizeF() - startPt) < 0.01 &&
                      qAbs(rect->ContentSize().width() - 200.0) < 1.0,
                  QStringLiteral("Undo restores the container and its text font together"),
                  QStringLiteral("pt=%1 start=%2 w=%3")
                      .arg(text->TextFont().pointSizeF())
                      .arg(startPt)
                      .arg(rect->ContentSize().width()));
    }

    // 直线箭头绑定图形后，图形移动时端点跟随，笔迹仍保持笔直（控制柄按新弦重排）。
    {
        CanvasScene scene;
        scene.ApplyCanvasSize(QSizeF(900.0, 700.0));
        scene.SetMode(ToolMode::EDIT);
        QUndoStack undo;
        scene.SetUndoStack(&undo);

        auto* rect = ShapeFactory::Create(ShapeType::RECTANGLE);
        rect->SetContentSize(QSizeF(120.0, 100.0));
        rect->setPos(QPointF(300.0, 100.0));
        auto* line = new StraightLineItem();
        line->SetEndpoints(QPointF(100.0, 150.0), QPointF(420.0, 150.0), QColor(QStringLiteral("#334155")), 3.0);
        line->SetArrowStyles(ArrowStyle::NONE, ArrowStyle::OPEN_ARROW);
        scene.AddItemsWithUndo({rect, line}, QStringLiteral("Add bound line arrow"));
        line->DragEndpointWithBinding(false, QPointF(420.0, 150.0));
        ctx.Check(line->EndBinding().value(QStringLiteral("elementId")).toString() == rect->Uid(),
                  QStringLiteral("A line arrow tail binds to the rectangle"));

        rect->setPos(QPointF(520.0, 320.0));
        scene.SyncArrowBindings();
        const QVector<CurveSegment> segments = line->geometryState().segments;
        bool straight = segments.size() == 1;
        if (straight) {
            const CurveSegment& segment = segments.constFirst();
            const QPointF chord = segment.p1 - segment.p0;
            const qreal length = qSqrt(chord.x() * chord.x() + chord.y() * chord.y());
            auto deviation = [&](const QPointF& point) {
                return qAbs((point.x() - segment.p0.x()) * chord.y() - (point.y() - segment.p0.y()) * chord.x()) /
                       qMax<qreal>(1.0, length);
            };
            const QPointF mid = (segment.p0 + 3.0 * segment.c1 + 3.0 * segment.c2 + segment.p1) / 8.0;
            straight =
                length > 0.0 && deviation(segment.c1) < 0.01 && deviation(segment.c2) < 0.01 && deviation(mid) < 0.01;
        }
        ctx.Check(straight, QStringLiteral("Moving the shape leaves the arrow stroke straight"),
                  QStringLiteral("segments=%1").arg(segments.size()));
    }

    // 两端都绑定的直线：走线可切直连 / 折线；折线只沿横纵轴，移动图形后仍然成立。
    {
        CanvasScene scene;
        scene.ApplyCanvasSize(QSizeF(1000.0, 800.0));
        scene.SetMode(ToolMode::EDIT);
        QUndoStack undo;
        scene.SetUndoStack(&undo);

        auto* rectA = ShapeFactory::Create(ShapeType::RECTANGLE);
        rectA->SetContentSize(QSizeF(120.0, 100.0));
        rectA->setPos(QPointF(100.0, 100.0));
        auto* rectB = ShapeFactory::Create(ShapeType::RECTANGLE);
        rectB->SetContentSize(QSizeF(120.0, 100.0));
        rectB->setPos(QPointF(600.0, 400.0));
        auto* line = new StraightLineItem();
        line->SetEndpoints(QPointF(230.0, 160.0), QPointF(580.0, 430.0), QColor(QStringLiteral("#334155")), 3.0);
        line->SetArrowStyles(ArrowStyle::NONE, ArrowStyle::OPEN_ARROW);
        scene.AddItemsWithUndo({rectA, rectB, line}, QStringLiteral("Add two-end bound line"));

        line->DragEndpointWithBinding(true, QPointF(230.0, 160.0));
        line->DragEndpointWithBinding(false, QPointF(595.0, 430.0));
        const bool bothBound = !line->StartBinding().isEmpty() && !line->EndBinding().isEmpty();
        QVector<QPointF> points = line->StrokePoints();
        const bool diagonal = points.size() == 2 && qAbs(points.at(1).x() - points.at(0).x()) > 1.0 &&
                              qAbs(points.at(1).y() - points.at(0).y()) > 1.0;
        ctx.Check(bothBound && line->LineRoute() == StraightLineItem::RouteMode::DIRECT && diagonal,
                  QStringLiteral("A line bound at both ends is straight by default: two points joined diagonally"),
                  QStringLiteral("bound=%1 points=%2").arg(bothBound).arg(points.size()));

        ctx.Check(scene.SetStraightLineRoute(line, 1, QStringLiteral("route")),
                  QStringLiteral("A line bound at both ends can switch to elbows"), QStringLiteral("route=1"));
        points = line->StrokePoints();
        bool orthogonal = points.size() >= 2;
        for (int i = 1; orthogonal && i < points.size(); ++i) {
            const QPointF delta = points.at(i) - points.at(i - 1);
            orthogonal = qAbs(delta.x()) < 0.01 || qAbs(delta.y()) < 0.01;
        }
        const QRectF rectBScene = rectB->mapRectToScene(rectB->ContentRect());
        const bool landsOnB = line->mapToScene(points.constLast()).x() < rectBScene.left() &&
                              line->mapToScene(points.constLast()).x() > rectBScene.left() - 12.0;
        ctx.Check(orthogonal && landsOnB, QStringLiteral("Elbows only run along the axes and end on the target edge"),
                  QStringLiteral("points=%1 last=(%2,%3)")
                      .arg(points.size())
                      .arg(line->mapToScene(points.constLast()).x())
                      .arg(line->mapToScene(points.constLast()).y()));

        undo.undo();
        ctx.Check(line->LineRoute() == StraightLineItem::RouteMode::DIRECT && line->StrokePoints().size() == 2,
                  QStringLiteral("Undo returns to the straight two-point form"),
                  QStringLiteral("points=%1").arg(line->StrokePoints().size()));
        undo.redo();
        ctx.Check(line->LineRoute() == StraightLineItem::RouteMode::ORTHOGONAL && line->StrokePoints().size() >= 2,
                  QStringLiteral("Redo returns to the elbows"),
                  QStringLiteral("points=%1").arg(line->StrokePoints().size()));

        rectB->setPos(QPointF(600.0, 520.0));
        scene.SyncArrowBindings();
        points = line->StrokePoints();
        bool stillOrthogonal = points.size() >= 2;
        for (int i = 1; stillOrthogonal && i < points.size(); ++i) {
            const QPointF delta = points.at(i) - points.at(i - 1);
            stillOrthogonal = qAbs(delta.x()) < 0.01 || qAbs(delta.y()) < 0.01;
        }
        ctx.Check(stillOrthogonal && line->LineRoute() == StraightLineItem::RouteMode::ORTHOGONAL,
                  QStringLiteral("Moving a bound shape keeps elbows axis-aligned"),
                  QStringLiteral("points=%1").arg(points.size()));

        // 拐点手柄：横向拖动只改转折轴的 x，纵坐标仍由首尾吸附点决定。
        const QPointF bendBefore = line->mapToScene(line->StrokePoints().at(1));
        const QPointF bendTarget = bendBefore + QPointF(40.0, 25.0);
        line->BeginCustomHandleDrag(CanvasItem::CUSTOM_1 + 1, bendBefore);
        line->ApplyCustomHandleDrag(CanvasItem::CUSTOM_1 + 1, bendTarget);
        points = line->StrokePoints();
        bool axisAligned = points.size() >= 2;
        bool bendFollowed = false;
        for (int i = 1; axisAligned && i < points.size(); ++i) {
            const QPointF delta = points.at(i) - points.at(i - 1);
            axisAligned = qAbs(delta.x()) < 0.01 || qAbs(delta.y()) < 0.01;
            bendFollowed = bendFollowed || qAbs(line->mapToScene(points.at(i)).x() - bendTarget.x()) < 1.0;
        }
        ctx.Check(axisAligned && bendFollowed && points.size() >= 3,
                  QStringLiteral("Dragging a bend only moves along the horizontal axis and keeps elbows axis-aligned"),
                  QStringLiteral("points=%1").arg(points.size()));

        ctx.Check(scene.SetStraightLineRoute(line, 0, QStringLiteral("route")),
                  QStringLiteral("Can switch back to straight"), QStringLiteral("route=0"));
        ctx.Check(line->LineRoute() == StraightLineItem::RouteMode::DIRECT && line->StrokePoints().size() == 2,
                  QStringLiteral("Back to straight leaves two endpoints"),
                  QStringLiteral("points=%1").arg(line->StrokePoints().size()));
    }

    // 复制所选：副本换了新 uid，副本里的绑定必须改指副本，原箭头仍指原图元。
    {
        CanvasScene scene;
        scene.ApplyCanvasSize(QSizeF(800.0, 600.0));
        scene.SetMode(ToolMode::EDIT);
        QUndoStack undo;
        scene.SetUndoStack(&undo);

        auto* rect = ShapeFactory::Create(ShapeType::RECTANGLE);
        rect->SetContentSize(QSizeF(160.0, 120.0));
        rect->setPos(QPointF(200.0, 150.0));
        auto* line = new StraightLineItem();
        line->SetEndpoints(QPointF(200.0, 320.0), QPointF(360.0, 320.0), QColor(QStringLiteral("#1E293B")), 2.0);
        QJsonObject binding;
        binding.insert(QStringLiteral("elementId"), rect->Uid());
        binding.insert(QStringLiteral("gap"), 4.0);
        line->SetStartBinding(binding);
        scene.AddItemsWithUndo({rect, line}, QStringLiteral("Add bound pair"));
        scene.SyncArrowBindings();

        const QString rectUid = rect->Uid();
        const QString lineUid = line->Uid();
        scene.clearSelection();
        rect->setSelected(true);
        line->setSelected(true);
        const int duplicated = scene.DuplicateSelectedItems();

        CanvasItem* rectCopy = nullptr;
        auto* lineCopy = static_cast<StraightLineItem*>(nullptr);
        for (CanvasItem* item : scene.CanvasItems()) {
            if (item == rect || item == line) {
                continue;
            }
            if (auto* copyLine = dynamic_cast<StraightLineItem*>(item)) {
                lineCopy = copyLine;
            } else {
                rectCopy = item;
            }
        }
        const QString copyTarget =
            lineCopy ? lineCopy->StartBinding().value(QStringLiteral("elementId")).toString() : QString();
        const QString originalTarget = line->StartBinding().value(QStringLiteral("elementId")).toString();
        ctx.Check(duplicated == 2 && rectCopy && lineCopy && rectCopy->Uid() != rectUid && lineCopy->Uid() != lineUid &&
                      copyTarget == rectCopy->Uid() && originalTarget == rectUid,
                  QStringLiteral("A duplicated arrow binds to the duplicated target, not the original"),
                  QStringLiteral("copy=%1 rectCopy=%2 original=%3")
                      .arg(copyTarget, rectCopy ? rectCopy->Uid() : QString(), originalTarget));
    }
}
