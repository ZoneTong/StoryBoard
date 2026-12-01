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
                  QStringLiteral("闭合笔画转换成多边形"), ClosedStroke::Describe(result));
        ctx.Check(result.parts == 1 && result.rings == 1, QStringLiteral("闭合方框只拆出一块、一个环"),
                  ClosedStroke::Describe(result));
        ctx.Check(qAbs(result.area - 10000.0) < 500.0, QStringLiteral("闭合方框面积接近一笔宽内域"),
                  QString::number(result.area, 'f', 1));
        if (result.item) {
            ctx.Check(result.item->LayerCount() == 1 && result.item->HasFillAreaLayer(),
                      QStringLiteral("转换结果是单层有面积多边形"));
            ctx.Check(result.item->fillStyle() == FillStyle::SOLID && result.item->StrokeWidth() > 0.0,
                      QStringLiteral("转换结果套用工具栏填充与描线"));
            delete result.item;
        }
        delete curve;
    }

    // 首尾明显分开的折线不闭合：回退到原有笔画逻辑。
    {
        CurveItem* curve = MakeCurve(SquarePoints(QPointF(0.0, 0.0), 100.0, false));
        const ClosedStroke::Result result = ClosedStroke::Convert(*curve, SolidStyle());
        ctx.Check(result.item == nullptr && result.reason == QStringLiteral("notClosed"),
                  QStringLiteral("未闭合笔画不转换"), ClosedStroke::Describe(result));
        delete curve;
    }

    // 画过头：首尾相距很远，但收笔那条线回头穿过了底边，也算闭合，多余尾巴丢掉。
    {
        QVector<QPointF> points{QPointF(0.0, 0.0), QPointF(100.0, 0.0), QPointF(100.0, 100.0), QPointF(0.0, 100.0),
                                QPointF(50.0, -20.0)};
        CurveItem* curve = MakeCurve(points);
        const ClosedStroke::Result result = ClosedStroke::Convert(*curve, SolidStyle());
        ctx.Check(result.item != nullptr && result.reason == QStringLiteral("ok") && result.crossed,
                  QStringLiteral("收笔穿过来路也算闭合"), ClosedStroke::Describe(result));
        // 交点把右下角切掉一块三角形，面积比整块方框小但仍是同一量级。
        ctx.Check(result.area > 6000.0 && result.area < 9500.0, QStringLiteral("回穿闭合按交点截断面积"),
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
        ctx.Check(result.item != nullptr, QStringLiteral("密点闭合笔画转成多边形"), ClosedStroke::Describe(result));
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
            ctx.Check(specs.size() >= 3 && specs.size() <= 32, QStringLiteral("密点多边形的旋钮数量受控"),
                      QStringLiteral("knobs=%1").arg(specs.size()));

            qreal minDistance = 1e9;
            for (int i = 0; i < specs.size(); ++i) {
                for (int j = i + 1; j < specs.size(); ++j) {
                    minDistance = qMin(minDistance, QLineF(specs.at(i).position, specs.at(j).position).length());
                }
            }
            ctx.Check(minDistance >= 12.0, QStringLiteral("顶点旋钮之间留出可抓的间距"),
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
            ctx.Check(unreachable == 0, QStringLiteral("每个顶点旋钮都点得到"),
                      QStringLiteral("unreachable=%1/%2").arg(unreachable).arg(specs.size()));
            ctx.Check(stuck == 0, QStringLiteral("每个顶点旋钮拖动都生效"),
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
            ctx.Check(wrongPicked == 0, QStringLiteral("与缩放手柄重叠的顶点旋钮仍优先"),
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
                  QStringLiteral("填充为无时闭合笔画仍转成多边形"), ClosedStroke::Describe(result));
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
                  QStringLiteral("首尾相隔很远但中途自交也判多边形"), ClosedStroke::Describe(result));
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
        ctx.Check(result.item != nullptr && result.crossed, QStringLiteral("首尾靠拢但自交时仍按交点闭合"),
                  ClosedStroke::Describe(result));
        if (result.item) {
            delete result.item;
        }
        delete curve;
    }

    // 只差一点：首尾相距 8px 已经不算靠拢，又没有交叉，不闭合。
    // 口径是"靠拢或交叉"，不靠放宽间距门槛来接住缺口笔画。
    {
        QVector<QPointF> points{QPointF(0.0, 0.0), QPointF(100.0, 0.0), QPointF(100.0, 100.0), QPointF(0.0, 100.0),
                                QPointF(8.0, 2.0)};
        CurveItem* curve = MakeCurve(points);
        const ClosedStroke::Result result = ClosedStroke::Convert(*curve, SolidStyle());
        ctx.Check(result.item == nullptr && result.reason == QStringLiteral("notClosed"),
                  QStringLiteral("首尾留缺口又不交叉的笔画不闭合"), ClosedStroke::Describe(result));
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
                  QStringLiteral("长尾巴回穿也在交点处闭合"), ClosedStroke::Describe(result));
        ctx.Check(result.area > 5000.0, QStringLiteral("长尾巴闭合仍取围出的面积"), ClosedStroke::Describe(result));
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
                  QStringLiteral("圈内小圈仍能转换成多边形"), ClosedStroke::Describe(result));
        ctx.Check(result.rings == 1 && result.area > 9500.0, QStringLiteral("多边形只留外轮廓，内圈不扣洞也不画出来"),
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
                  QStringLiteral("面积过小的闭合笔画不转换"), ClosedStroke::Describe(result));
        delete curve;
    }
    {
        CurveItem* curve = MakeCurve(SquarePoints(QPointF(0.0, 0.0), 3.0, true), 1.0);
        ClosedStroke::Style style = SolidStyle();
        style.strokeWidth = 1.0;
        const ClosedStroke::Result result = ClosedStroke::Convert(*curve, style);
        ctx.Check(result.item == nullptr && result.reason == QStringLiteral("boundsTooSmall"),
                  QStringLiteral("外接框小于图元最小尺寸时不转换"), ClosedStroke::Describe(result));
        delete curve;
    }

    // 单点 / 退化路径：没有可闭合的中心线。
    {
        auto* curve = new CurveItem();
        const ClosedStroke::Result result = ClosedStroke::Convert(*curve, SolidStyle());
        ctx.Check(result.item == nullptr && result.reason == QStringLiteral("degeneratePath"),
                  QStringLiteral("空笔迹不转换"), ClosedStroke::Describe(result));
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
        ctx.Check(polygon->IsVertexEditable(), QStringLiteral("单层纯折线多边形开放顶点编辑"));
        const QList<QPointF> handles = HandleScenePoints(*polygon);
        ctx.Check(handles.size() == 4, QStringLiteral("方框多边形有四个顶点旋钮"), QString::number(handles.size()));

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
        ctx.Check(began && moved && after != before, QStringLiteral("拖动顶点改写多边形路径"));

        const QList<QPointF> movedHandles = HandleScenePoints(*polygon);
        bool othersFixed = movedHandles.size() == 4;
        for (int i = 0; i < movedHandles.size() && othersFixed; ++i) {
            if (i == 2) {
                continue;
            }
            othersFixed = QLineF(movedHandles.at(i), handles.at(i)).length() < 0.5;
        }
        ctx.Check(othersFixed, QStringLiteral("拖动一个顶点时其余顶点不动"));
        ctx.Check(QLineF(movedHandles.at(2), targetScene).length() < 0.5, QStringLiteral("拖动后顶点落在指针位置"),
                  QStringLiteral("moved=%1,%2 target=%3,%4")
                      .arg(movedHandles.at(2).x())
                      .arg(movedHandles.at(2).y())
                      .arg(targetScene.x())
                      .arg(targetScene.y()));

        undo.push(new PolygonPathCommand(&scene, polygon, before, after, QStringLiteral("Move vertex")));
        undo.undo();
        const QList<QPointF> undoHandles = HandleScenePoints(*polygon);
        ctx.Check(undoHandles.size() == 4 && QLineF(undoHandles.at(2), handles.at(2)).length() < 0.5,
                  QStringLiteral("撤销顶点拖动回到原几何"));
        undo.redo();
        const QList<QPointF> redoHandles = HandleScenePoints(*polygon);
        ctx.Check(redoHandles.size() == 4 && QLineF(redoHandles.at(2), targetScene).length() < 0.5,
                  QStringLiteral("重做顶点拖动恢复移动结果"));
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
        ctx.Check(restored, QStringLiteral("含空正文文字的画布仍能打开"), error);
        ctx.Check(loaded.CanvasItemCount() == 0, QStringLiteral("载入时跳过空正文文字图元"),
                  QString::number(loaded.CanvasItemCount()));
    }

    // 清空正文后的删除：走同一条删除命令，撤销能把正文原样带回。
    {
        CanvasScene scene;
        scene.SetMode(ToolMode::EDIT);
        QUndoStack undo;
        scene.SetUndoStack(&undo);
        auto* text = new TextItem();
        text->SetTextFormat(QStringLiteral("保留正文"), text->TextFont(), QColor(30, 41, 59));
        scene.AddItemsWithUndo({text}, QStringLiteral("Add text"));
        const int countBefore = scene.CanvasItemCount();
        scene.RemoveItemsWithUndo({text});
        ctx.Check(scene.CanvasItemCount() == countBefore - 1, QStringLiteral("清空正文按删除图元处理"));
        undo.undo();
        ctx.Check(scene.CanvasItemCount() == countBefore && text->TextContent() == QStringLiteral("保留正文"),
                  QStringLiteral("撤销删除恢复正文原样"), text->TextContent());
    }
}
