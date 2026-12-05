#include "canvas/controllers/CanvasItemHandles.h"
#include "canvas/controllers/ClosedStrokeConversion.h"
#include "items/CanvasItem.h"
#include "items/lines/CurveItem.h"
#include "items/polygon/PolygonItem.h"
#include "items/text/TextItem.h"
#include "scene/CanvasScene.h"
#include "scene/Commands.h"
#include "selftest/core/SelfTestContext.h"
#include "selftest/core/SelftestEntries.h"

#include <QColor>
#include <QElapsedTimer>
#include <QJsonObject>
#include <QLineF>
#include <QList>
#include <QPointF>
#include <QPolygonF>
#include <QSizeF>
#include <QString>
#include <QUndoStack>
#include <QVector>
#include <algorithm>
#include <cmath>

namespace {

ClosedStroke::Style SolidStyle()
{
    ClosedStroke::Style style;
    style.fillColor = QColor(59, 130, 246);
    style.fillStyle = FillStyle::SOLID;
    style.strokeColor = QColor(30, 41, 59);
    style.strokeWidth = 4.0;
    style.strokeStyle = Qt::SolidLine;
    return style;
}

QVector<QPointF> SquarePoints(const QPointF& origin, qreal side, bool closed)
{
    QVector<QPointF> points{origin, origin + QPointF(side, 0.0), origin + QPointF(side, side),
                            origin + QPointF(0.0, side)};
    if (closed) {
        points.append(origin);
    }
    return points;
}

CurveItem* MakeCurve(const QVector<QPointF>& points, qreal width = 4.0)
{
    auto* curve = new CurveItem();
    curve->SetStrokePoints(points, QColor(30, 41, 59), width, 0.0, true);
    return curve;
}

QPainterPath SquarePath(qreal side)
{
    QPainterPath path;
    path.setFillRule(Qt::OddEvenFill);
    path.addPolygon(QPolygonF({QPointF(0.0, 0.0), QPointF(side, 0.0), QPointF(side, side), QPointF(0.0, side)}));
    path.closeSubpath();
    return path;
}

// 句柄位置换回场景坐标：与交互层同一份口径（先图层缩放，再镜像，最后图元变换）。
QList<QPointF> HandleScenePoints(const PolygonItem& polygon)
{
    QList<QPointF> points;
    for (const HandleSpec& spec : polygon.CustomHandles()) {
        points.append(polygon.mapToScene(spec.position));
    }
    return points;
}

} // namespace

void selftest::RunClosedStrokeTests(Context& ctx)
{
    // 闭合方框：一个多边形，面积等于方框面积，单层有面积层，样式来自工具栏。
    {
        CurveItem* curve = MakeCurve(SquarePoints(QPointF(100.0, 100.0), 100.0, true));
        const ClosedStroke::Result result = ClosedStroke::Convert(*curve, SolidStyle());
        ctx.Check(result.item != nullptr && result.reason == QStringLiteral("ok"),
                  QStringLiteral("A closed stroke turns into a polygon"), ClosedStroke::Describe(result));
        ctx.Check(result.parts == 1 && result.rings == 1, QStringLiteral("A closed box yields one piece and one ring"),
                  ClosedStroke::Describe(result));
        ctx.Check(qAbs(result.area - 10000.0) < 500.0,
                  QStringLiteral("Its area matches the inner domain of one stroke width"),
                  QString::number(result.area, 'f', 1));
        if (result.item) {
            ctx.Check(result.item->LayerCount() == 1 && result.item->HasFillAreaLayer(),
                      QStringLiteral("The result is a single-layer polygon with area"));
            ctx.Check(result.item->fillStyle() == FillStyle::SOLID && result.item->StrokeWidth() > 0.0,
                      QStringLiteral("It takes the toolbar fill and stroke"));
            delete result.item;
        }
        delete curve;
    }

    // 首尾明显分开的折线不闭合：回退到原有笔画逻辑。
    {
        CurveItem* curve = MakeCurve(SquarePoints(QPointF(0.0, 0.0), 100.0, false));
        const ClosedStroke::Result result = ClosedStroke::Convert(*curve, SolidStyle());
        ctx.Check(result.item == nullptr && result.reason == QStringLiteral("notClosed"),
                  QStringLiteral("An open stroke does not convert"), ClosedStroke::Describe(result));
        delete curve;
    }

    // 画过头：首尾相距很远，但收笔那条线回头穿过了底边，也算闭合，多余尾巴丢掉。
    {
        QVector<QPointF> points{QPointF(0.0, 0.0), QPointF(100.0, 0.0), QPointF(100.0, 100.0), QPointF(0.0, 100.0),
                                QPointF(50.0, -20.0)};
        CurveItem* curve = MakeCurve(points);
        const ClosedStroke::Result result = ClosedStroke::Convert(*curve, SolidStyle());
        ctx.Check(result.item != nullptr && result.reason == QStringLiteral("ok") && result.crossed,
                  QStringLiteral("Release crossing the path counts as closed"), ClosedStroke::Describe(result));
        // 交点把右下角切掉一块三角形，面积比整块方框小但仍是同一量级。
        ctx.Check(result.area > 6000.0 && result.area < 9500.0,
                  QStringLiteral("A crossing closure cuts the area at the intersection"),
                  ClosedStroke::Describe(result));
        if (result.item) {
            delete result.item;
        }
        delete curve;
    }

    // 引线穿进环再穿出去：环外的起笔引线只是轨迹，不许被闭进填充区，
    // 也不许在交点处留下一截多余的曲线。
    {
        QVector<QPointF> points{QPointF(-80.0, 50.0),  QPointF(30.0, 50.0), QPointF(30.0, 0.0), QPointF(120.0, 0.0),
                                QPointF(120.0, 100.0), QPointF(0.0, 100.0), QPointF(30.0, 40.0)};
        CurveItem* curve = MakeCurve(points);
        const ClosedStroke::Result result = ClosedStroke::Convert(*curve, SolidStyle());
        ctx.Check(result.item != nullptr && result.crossed,
                  QStringLiteral("A lead-in tail still closes at the crossing"), ClosedStroke::Describe(result));
        ctx.Check(result.bounds.left() > -1.0 && result.bounds.width() <= 130.0,
                  QStringLiteral("The lead-in tail stays out of the filled loop"), ClosedStroke::Describe(result));
        // 收笔斜切掉左下角一小块（约 2100），环本体仍然整块留着。
        ctx.Check(result.area > 9000.0, QStringLiteral("The filled loop keeps the whole ring"),
                  ClosedStroke::Describe(result));
        if (result.item) {
            delete result.item;
        }
        delete curve;
    }

    // 顶点旋钮按拐点挑选、互不挤压：密点轮廓上只挑真正的拐点，且画出来的方块都能抓得住。
    {
        QVector<QPointF> points;
        const qreal tau = 6.283185307179586;
        for (int i = 0; i < 160; ++i) {
            const qreal angle = tau * i / 160.0;
            const qreal radius = 40.0 + 3.0 * std::sin(9.0 * angle);
            points.append(QPointF(120.0 + radius * std::cos(angle), 120.0 + radius * std::sin(angle)));
        }
        points.append(points.constFirst());
        CurveItem* curve = MakeCurve(points, 3.0);
        const ClosedStroke::Result result = ClosedStroke::Convert(*curve, SolidStyle());
        ctx.Check(result.item != nullptr, QStringLiteral("A dense closed stroke becomes a polygon"),
                  ClosedStroke::Describe(result));
        if (result.item) {
            CanvasScene scene;
            scene.SetMode(ToolMode::EDIT);
            QUndoStack undo;
            scene.SetUndoStack(&undo);
            PolygonItem* polygon = result.item;
            scene.AddItemsWithUndo({polygon}, QStringLiteral("Add polygon"));
            polygon->setSelected(true);
            const CanvasItemHandles handles(polygon);
            const HandleSpecList specs = polygon->CustomHandles();
            ctx.Check(specs.size() >= 3 && specs.size() <= 32, QStringLiteral("Dense polygon knobs stay capped"),
                      QStringLiteral("knobs=%1").arg(specs.size()));

            qreal minDistance = 1e9;
            for (int i = 0; i < specs.size(); ++i) {
                for (int j = i + 1; j < specs.size(); ++j) {
                    minDistance = qMin(minDistance, QLineF(specs.at(i).position, specs.at(j).position).length());
                }
            }
            ctx.Check(minDistance >= 12.0, QStringLiteral("Knobs keep a grabbable spacing"),
                      QStringLiteral("minDist=%1 knobs=%2").arg(minDistance, 0, 'f', 1).arg(specs.size()));

            int unreachable = 0;
            int stuck = 0;
            for (const HandleSpec& spec : specs) {
                if (static_cast<CanvasItem::Handle>(handles.HitAt(spec.position)) !=
                    static_cast<CanvasItem::Handle>(spec.id)) {
                    ++unreachable;
                }
                const PolygonPathState before = polygon->PathState();
                const bool began = polygon->BeginCustomHandleDrag(spec.id, spec.position);
                const bool applied = polygon->ApplyCustomHandleDrag(spec.id, spec.position + QPointF(9.0, 9.0));
                const PolygonPathState after = polygon->PathState();
                polygon->ApplyPathState(before);
                if (!began || !applied || after.paths == before.paths) {
                    ++stuck;
                }
            }
            ctx.Check(unreachable == 0, QStringLiteral("Every knob can be hit"),
                      QStringLiteral("unreachable=%1/%2").arg(unreachable).arg(specs.size()));
            ctx.Check(stuck == 0, QStringLiteral("Every knob drag works"),
                      QStringLiteral("stuck=%1/%2").arg(stuck).arg(specs.size()));

            // 顶点常落在外接框的边上，正压在外框缩放手柄中心时也必须先认顶点方块。
            int overlapped = 0;
            int wrongPicked = 0;
            for (const HandleSpec& spec : specs) {
                for (int handle = CanvasItem::TOP_LEFT; handle <= CanvasItem::LEFT; ++handle) {
                    if (QLineF(handles.Center(handle), spec.position).length() > 1.0) {
                        continue;
                    }
                    ++overlapped;
                    if (static_cast<CanvasItem::Handle>(handles.HitAt(spec.position)) !=
                        static_cast<CanvasItem::Handle>(spec.id)) {
                        ++wrongPicked;
                    }
                }
            }
            ctx.Check(wrongPicked == 0, QStringLiteral("Vertex knobs win over resize handles"),
                      QStringLiteral("overlapped=%1 wrong=%2").arg(overlapped).arg(wrongPicked));
            delete polygon;
        }
        delete curve;
    }

    // 填充为"无"也要落成多边形：只是不填色，描线照旧。
    {
        ClosedStroke::Style style = SolidStyle();
        style.fillStyle = FillStyle::NONE;
        CurveItem* curve = MakeCurve(SquarePoints(QPointF(0.0, 0.0), 100.0, true));
        const ClosedStroke::Result result = ClosedStroke::Convert(*curve, style);
        ctx.Check(result.item != nullptr && result.reason == QStringLiteral("ok") &&
                      result.item->fillStyle() == FillStyle::NONE,
                  QStringLiteral("With fill none the closed stroke still converts"), ClosedStroke::Describe(result));
        if (result.item) {
            delete result.item;
        }
        delete curve;
    }

    // 收笔与自身轨迹相交就必须落成多边形：即使首尾离得很远。
    {
        QVector<QPointF> points{QPointF(0.0, 0.0), QPointF(100.0, 100.0), QPointF(100.0, 0.0), QPointF(0.0, 100.0)};
        CurveItem* curve = MakeCurve(points);
        const ClosedStroke::Result result = ClosedStroke::Convert(*curve, SolidStyle());
        ctx.Check(result.item != nullptr && result.reason == QStringLiteral("ok") && result.crossed,
                  QStringLiteral("Far apart ends with a self-cross still convert"), ClosedStroke::Describe(result));
        if (result.item) {
            delete result.item;
        }
        delete curve;
    }

    // 首尾靠拢但中途自交：相交优先，按交点截断而不是把尾巴一起闭进去。
    {
        QVector<QPointF> points{QPointF(0.0, 50.0), QPointF(100.0, 50.0), QPointF(50.0, 0.0), QPointF(50.0, 100.0),
                                QPointF(0.0, 50.0)};
        CurveItem* curve = MakeCurve(points);
        const ClosedStroke::Result result = ClosedStroke::Convert(*curve, SolidStyle());
        ctx.Check(result.item != nullptr && result.crossed,
                  QStringLiteral("Near ends that self-cross close at the intersection"),
                  ClosedStroke::Describe(result));
        if (result.item) {
            delete result.item;
        }
        delete curve;
    }

    // 只差一点：首尾相距 8px 已经不算靠拢，又没有交叉，不闭合。
    // 口径是"near or crossing"，不靠放宽间距门槛来接住缺口笔画。
    {
        QVector<QPointF> points{QPointF(0.0, 0.0), QPointF(100.0, 0.0), QPointF(100.0, 100.0), QPointF(0.0, 100.0),
                                QPointF(8.0, 2.0)};
        CurveItem* curve = MakeCurve(points);
        const ClosedStroke::Result result = ClosedStroke::Convert(*curve, SolidStyle());
        ctx.Check(result.item == nullptr && result.reason == QStringLiteral("notClosed"),
                  QStringLiteral("A gap without a cross is not closed"), ClosedStroke::Describe(result));
        delete curve;
    }

    // 口径不看笔宽：同一形状换成 20px 粗笔，8px 缺口照样不算靠近，仍然不闭合。
    {
        QVector<QPointF> points{QPointF(0.0, 0.0), QPointF(100.0, 0.0), QPointF(100.0, 100.0), QPointF(0.0, 100.0),
                                QPointF(8.0, 2.0)};
        CurveItem* curve = MakeCurve(points, 20.0);
        const ClosedStroke::Result result = ClosedStroke::Convert(*curve, SolidStyle());
        ctx.Check(result.item == nullptr && result.reason == QStringLiteral("notClosed") && result.gapLimit == 6.0,
                  QStringLiteral("A wide pen does not widen the closure gap"), ClosedStroke::Describe(result));
        delete curve;
    }

    // 尾巴很长：收笔穿回来之后还接着画了几段，交点不在末三段里，仍算闭合。
    {
        QVector<QPointF> points{QPointF(0.0, 0.0),   QPointF(100.0, 0.0),  QPointF(100.0, 100.0),
                                QPointF(0.0, 100.0), QPointF(50.0, 140.0), QPointF(50.0, 60.0),
                                QPointF(50.0, 30.0), QPointF(70.0, 10.0),  QPointF(80.0, 90.0)};
        CurveItem* curve = MakeCurve(points);
        const ClosedStroke::Result result = ClosedStroke::Convert(*curve, SolidStyle());
        ctx.Check(result.item != nullptr && result.reason == QStringLiteral("ok") && result.crossed,
                  QStringLiteral("A long tail crossing back closes at the intersection"),
                  ClosedStroke::Describe(result));
        // 环外那几段只是轨迹：环是小三角形（50x40），尾巴不再被闭进来。
        ctx.Check(result.area > 900.0 && result.bounds.height() <= 45.0,
                  QStringLiteral("The crossing loop keeps exactly the enclosed area"), ClosedStroke::Describe(result));
        if (result.item) {
            delete result.item;
        }
        delete curve;
    }

    // 多边形只留轮廓：笔迹在圈内又画了个小圈，小圈是非轮廓部分，不扣洞也不留下来。
    {
        QVector<QPointF> points{QPointF(0.0, 0.0),   QPointF(100.0, 0.0), QPointF(100.0, 100.0), QPointF(0.0, 100.0),
                                QPointF(30.0, 30.0), QPointF(70.0, 30.0), QPointF(70.0, 70.0),   QPointF(30.0, 70.0),
                                QPointF(30.0, 30.0), QPointF(0.0, 0.0)};
        CurveItem* curve = MakeCurve(points);
        const ClosedStroke::Result result = ClosedStroke::Convert(*curve, SolidStyle());
        ctx.Check(result.item != nullptr && result.reason == QStringLiteral("ok"),
                  QStringLiteral("A small inner loop still converts"), ClosedStroke::Describe(result));
        ctx.Check(result.rings == 1 && result.area > 9500.0,
                  QStringLiteral("Only the outer ring is kept; the inner loop is neither a hole nor drawn"),
                  ClosedStroke::Describe(result));
        if (result.item) {
            delete result.item;
        }
        delete curve;
    }

    // 极小方框：先被最小面积拦下，再被最小边长拦下。
    {
        CurveItem* curve = MakeCurve(SquarePoints(QPointF(0.0, 0.0), 2.0, true), 1.0);
        const ClosedStroke::Result result = ClosedStroke::Convert(*curve, SolidStyle());
        ctx.Check(result.item == nullptr && result.reason == QStringLiteral("tinyArea"),
                  QStringLiteral("Too small a closed stroke does not convert"), ClosedStroke::Describe(result));
        delete curve;
    }
    {
        CurveItem* curve = MakeCurve(SquarePoints(QPointF(0.0, 0.0), 3.0, true), 1.0);
        ClosedStroke::Style style = SolidStyle();
        style.strokeWidth = 1.0;
        const ClosedStroke::Result result = ClosedStroke::Convert(*curve, style);
        ctx.Check(result.item == nullptr && result.reason == QStringLiteral("boundsTooSmall"),
                  QStringLiteral("A bound below the minimum item size does not convert"),
                  ClosedStroke::Describe(result));
        delete curve;
    }

    // 单点 / 退化路径：没有可闭合的中心线。
    {
        auto* curve = new CurveItem();
        const ClosedStroke::Result result = ClosedStroke::Convert(*curve, SolidStyle());
        ctx.Check(result.item == nullptr && result.reason == QStringLiteral("degeneratePath"),
                  QStringLiteral("An empty stroke does not convert"), ClosedStroke::Describe(result));
        delete curve;
    }

    // 顶点编辑：四个拐点各一个旋钮，拖一个顶点时其余顶点场景坐标不变。
    {
        PolygonItem::Layer layer;
        layer.path = SquarePath(100.0);
        layer.fill = QColor(59, 130, 246);
        layer.stroke = QColor(30, 41, 59);
        layer.strokeWidth = 4.0;
        layer.filled = true;
        layer.role = PolygonItem::LayerRole::FILLED_AREA;
        auto* polygon = new PolygonItem({layer}, FillStyle::SOLID, Qt::SolidLine);
        ctx.Check(polygon->IsVertexEditable(), QStringLiteral("A single-layer polyline polygon allows vertex editing"));
        const QList<QPointF> handles = HandleScenePoints(*polygon);
        ctx.Check(handles.size() == 4, QStringLiteral("A box polygon has four knobs"), QString::number(handles.size()));

        CanvasScene scene;
        scene.SetMode(ToolMode::EDIT);
        QUndoStack undo;
        scene.SetUndoStack(&undo);
        scene.AddItemsWithUndo({polygon}, QStringLiteral("Add polygon"));

        const PolygonPathState before = polygon->PathState();
        const int target = CanvasItem::CUSTOM_0 + 2;
        const bool began = polygon->BeginCustomHandleDrag(target, QPointF());
        const QPointF targetScene = handles.at(2) + QPointF(30.0, 25.0);
        const bool moved = polygon->ApplyCustomHandleDrag(target, targetScene);
        const PolygonPathState after = polygon->PathState();
        ctx.Check(began && moved && after != before, QStringLiteral("A vertex drag rewrites the path"));

        const QList<QPointF> movedHandles = HandleScenePoints(*polygon);
        bool othersFixed = movedHandles.size() == 4;
        for (int i = 0; i < movedHandles.size() && othersFixed; ++i) {
            if (i == 2) {
                continue;
            }
            othersFixed = QLineF(movedHandles.at(i), handles.at(i)).length() < 0.5;
        }
        ctx.Check(othersFixed, QStringLiteral("Other vertices stay put"));
        ctx.Check(QLineF(movedHandles.at(2), targetScene).length() < 0.5,
                  QStringLiteral("The vertex lands under the pointer"),
                  QStringLiteral("moved=%1,%2 target=%3,%4")
                      .arg(movedHandles.at(2).x())
                      .arg(movedHandles.at(2).y())
                      .arg(targetScene.x())
                      .arg(targetScene.y()));

        undo.push(new PolygonPathCommand(&scene, polygon, before, after, QStringLiteral("Move vertex")));
        undo.undo();
        const QList<QPointF> undoHandles = HandleScenePoints(*polygon);
        ctx.Check(undoHandles.size() == 4 && QLineF(undoHandles.at(2), handles.at(2)).length() < 0.5,
                  QStringLiteral("Undo restores the geometry"));
        undo.redo();
        const QList<QPointF> redoHandles = HandleScenePoints(*polygon);
        ctx.Check(redoHandles.size() == 4 && QLineF(redoHandles.at(2), targetScene).length() < 0.5,
                  QStringLiteral("Redo restores the moved vertex"));
        undo.endMacro();
    }

    // 空正文文字图元：载入时跳过，不留占位图元。
    {
        CanvasScene source;
        auto* emptyText = new TextItem();
        emptyText->SetTextFormat(QString(), emptyText->TextFont(), QColor(30, 41, 59));
        source.AttachItem(emptyText);
        const QJsonObject json = source.ToJson();

        CanvasScene loaded;
        QString error;
        const bool restored = loaded.FromJson(json, &error);
        ctx.Check(restored, QStringLiteral("A canvas with empty text still opens"), error);
        ctx.Check(loaded.CanvasItemCount() == 0, QStringLiteral("Empty text items are skipped on load"),
                  QString::number(loaded.CanvasItemCount()));
    }

    // 清空正文后的删除：走同一条删除命令，撤销能把正文原样带回。
    {
        CanvasScene scene;
        scene.SetMode(ToolMode::EDIT);
        QUndoStack undo;
        scene.SetUndoStack(&undo);
        auto* text = new TextItem();
        text->SetTextFormat(QStringLiteral("keep the body"), text->TextFont(), QColor(30, 41, 59));
        scene.AddItemsWithUndo({text}, QStringLiteral("Add text"));
        const int countBefore = scene.CanvasItemCount();
        scene.RemoveItemsWithUndo({text});
        ctx.Check(scene.CanvasItemCount() == countBefore - 1, QStringLiteral("Clearing the body deletes the item"));
        undo.undo();
        ctx.Check(scene.CanvasItemCount() == countBefore && text->TextContent() == QStringLiteral("keep the body"),
                  QStringLiteral("Undo restores the body"), text->TextContent());
    }

    // 头部大环 + 尾部大量小自交：交点名额截断不许把最大环挤成尾部小格。
    // 大环由收笔斜线穿过顶边闭合（面积 ~27 万）；尾部 16 组勾形各产生多个小交点环，
    // 足以用满 32 个交点名额，扫描必须仍能取到头部大环。
    {
        QVector<QPointF> points{QPointF(0.0, 0.0), QPointF(800.0, 0.0), QPointF(800.0, 400.0), QPointF(0.0, 400.0),
                                QPointF(300.0, -100.0)};
        for (int u = 0; u < 16; ++u) {
            const qreal x = 300.0 + u * 60.0;
            points.append(QPointF(x + 50.0, -60.0));
            points.append(QPointF(x + 100.0, -100.0));
            points.append(QPointF(x + 30.0, -60.0));
            points.append(QPointF(x + 60.0, -100.0));
        }
        CurveItem* curve = MakeCurve(points);
        const ClosedStroke::Result result = ClosedStroke::Convert(*curve, SolidStyle());
        ctx.Check(result.item != nullptr && result.crossed,
                  QStringLiteral("A stroke with a big head loop and a scribbly tail still converts"),
                  ClosedStroke::Describe(result));
        ctx.Check(result.area > 200000.0,
                  QStringLiteral("The head loop wins over the tail's small cells despite the crossing quota"),
                  ClosedStroke::Describe(result));
        if (result.item) {
            delete result.item;
        }
        delete curve;
    }

    // 超长笔迹：逐对求交预算必须兜住，收笔转换不能因为点数多就卡住界面。
    {
        QVector<QPointF> points;
        for (int i = 0; i < 3000; ++i) {
            points.append(QPointF(i * 0.5, (i % 2) ? 60.0 : 0.0));
        }
        points.append(QPointF(0.0, 30.0));
        CurveItem* curve = MakeCurve(points);
        QElapsedTimer timer;
        timer.start();
        const ClosedStroke::Result result = ClosedStroke::Convert(*curve, SolidStyle());
        const qint64 elapsed = timer.elapsed();
        ctx.Check(elapsed < 2000,
                  QStringLiteral("A 3000-point stroke converts without stalling (pair-check budget holds)"),
                  QStringLiteral("%1 ms / %2").arg(elapsed).arg(ClosedStroke::Describe(result)));
        if (result.item) {
            delete result.item;
        }
        delete curve;
    }
}
