#include "ops/FormulaItemBuilder.h"

#include "items/SectorBase.h"
#include "items/lines/AngleItem.h"
#include "items/lines/ArcItem.h"
#include "items/lines/CurveItem.h"
#include "items/lines/SineItem.h"
#include "items/lines/StraightLineItem.h"
#include "items/polygon/PolygonItem.h"
#include "items/shapes/ShapeAbstractItem.h"
#include "items/shapes/ShapeFactory.h"
#include "ops/FormulaRegions.h"
#include "ops/FormulaShapeClassifier.h"

#include <QPainterPath>
#include <QVector>

namespace {

ShapeType ToShapeType(FunctionPlot::ShapeKind kind)
{
    switch (kind) {
    case FunctionPlot::ShapeKind::ELLIPSE:
        return ShapeType::ELLIPSE;
    case FunctionPlot::ShapeKind::RECTANGLE:
        return ShapeType::RECTANGLE;
    case FunctionPlot::ShapeKind::TRIANGLE:
        return ShapeType::TRIANGLE;
    case FunctionPlot::ShapeKind::PARALLELOGRAM:
        return ShapeType::PARALLELOGRAM;
    case FunctionPlot::ShapeKind::DIAMOND:
        return ShapeType::DIAMOND;
    case FunctionPlot::ShapeKind::HEXAGON:
        return ShapeType::HEXAGON;
    case FunctionPlot::ShapeKind::SECTOR:
        return ShapeType::SECTOR;
    default:
        return ShapeType::POLYGON;
    }
}

} // namespace

qreal FormulaItems::BaseScale(const FunctionPlot::Result& result)
{
    const qreal span = result.bounds.width() > 1.0 ? result.bounds.width() : result.bounds.height();
    return span > 1.0 ? 128.0 / span : 1.0;
}

FormulaItems::KindCounts FormulaItems::Count(const FunctionPlot::Result& result)
{
    KindCounts counts;
    if (!result.ok) {
        return counts;
    }
    for (const FunctionPlot::Chain& chain : result.chains) {
        if (chain.points.size() < 2) {
            continue;
        }
        // 与 Build 同一条判断链：闭合先认面族，开口再认线 / 正弦 / 角 / 弧。
        if (chain.closed) {
            switch (FunctionPlot::ClassifyFace(chain.points).kind) {
            case FunctionPlot::ShapeKind::ELLIPSE:
                ++counts.ellipse;
                continue;
            case FunctionPlot::ShapeKind::SECTOR:
                ++counts.sector;
                continue;
            case FunctionPlot::ShapeKind::RECTANGLE:
                ++counts.rectangle;
                continue;
            case FunctionPlot::ShapeKind::TRIANGLE:
                ++counts.triangle;
                continue;
            case FunctionPlot::ShapeKind::PARALLELOGRAM:
                ++counts.parallelogram;
                continue;
            case FunctionPlot::ShapeKind::DIAMOND:
                ++counts.diamond;
                continue;
            case FunctionPlot::ShapeKind::HEXAGON:
                ++counts.hexagon;
                continue;
            default:
                break;
            }
            ++counts.curve;       // 认不出的闭合链仍落曲线
            ++counts.polygonFace; // 并补一块无描线填充面
            continue;
        }
        const FunctionPlot::ShapeGuess line = FunctionPlot::ClassifyLine(chain.points);
        switch (line.kind) {
        case FunctionPlot::ShapeKind::LINE:
            ++counts.line;
            continue;
        case FunctionPlot::ShapeKind::SINE:
            ++counts.sine;
            continue;
        case FunctionPlot::ShapeKind::ANGLE:
            ++counts.angle;
            continue;
        case FunctionPlot::ShapeKind::ARC:
            ++counts.arc;
            continue;
        default:
            ++counts.curve;
            // 拟合成立但周期超过 12 的波形落成自由曲线，这里记下来给预览提示。
            if (line.wideSine) {
                ++counts.wideSine;
            }
            continue;
        }
    }
    return counts;
}

QList<CanvasItem*> FormulaItems::Build(const FunctionPlot::Result& result, const Placement& placement,
                                       const Style& style)
{
    QList<CanvasItem*> items;
    if (!result.ok) {
        return items;
    }
    const QColor stroke = style.stroke;
    const QColor fill = style.fill;
    const qreal scale = placement.scale;
    const QPointF origin = placement.origin;

    for (const FunctionPlot::Chain& chain : result.chains) {
        QVector<QPointF> points;
        points.reserve(chain.points.size());
        for (const QPointF& sample : chain.points) {
            points.append(origin + sample * scale);
        }
        if (points.size() < 2) {
            continue;
        }

        // 闭合先认面族：命中就整条换成图形（自带描线与填充），不再叠同形曲线。
        if (chain.closed) {
            const FunctionPlot::ShapeGuess face = FunctionPlot::ClassifyFace(points);
            const ShapeType shapeType = ToShapeType(face.kind);
            if (shapeType != ShapeType::POLYGON) {
                auto* shape = static_cast<ShapeAbstractItem*>(ShapeFactory::Create(shapeType));
                shape->SetStyle(stroke.isValid() ? stroke : QColor(Qt::transparent),
                                fill.isValid() ? fill : QColor(Qt::transparent), style.strokeWidth);
                // 分类器看的就是已映射到场景的 points，这里再套一次 origin/scale 会把倍率乘两遍。
                shape->SetPropertyValue(ItemProperty::POSITION, face.box.topLeft());
                shape->SetPropertyValue(ItemProperty::SIZE, face.box.size());
                if (!qFuzzyIsNull(face.rotation)) {
                    shape->SetPropertyValue(ItemProperty::ROTATION, face.rotation);
                }
                // 扇形的角度是几何真相：外接框给的是整圆，起止角决定露出哪一半。
                if (auto* sector = dynamic_cast<SectorBase*>(shape);
                    sector && face.kind == FunctionPlot::ShapeKind::SECTOR) {
                    sector->SetArcAngles(face.startAngle, face.sweep);
                }
                items.append(shape);
                continue;
            }
        }

        // 开口链认直线与圆弧；认不出就落曲线。
        if (!chain.closed) {
            const FunctionPlot::ShapeGuess line = FunctionPlot::ClassifyLine(points);
            if (line.kind == FunctionPlot::ShapeKind::LINE && stroke.isValid()) {
                auto* straight = new StraightLineItem();
                straight->SetEndpoints(line.start, line.end, stroke, style.strokeWidth);
                items.append(straight);
                continue;
            }
            if (line.kind == FunctionPlot::ShapeKind::SINE && stroke.isValid()) {
                auto* sine = new SineItem();
                sine->SetWaveGeometry(line.box.topLeft(), line.box.size(), stroke, style.strokeWidth);
                SineItem::Params params;
                params.cycles = qBound(1, line.cycles, 12);
                params.amplitude = qBound<qreal>(1.0, line.amplitude, 200.0);
                sine->SetParams(params);
                items.append(sine);
                continue;
            }
            if (line.kind == FunctionPlot::ShapeKind::ANGLE && stroke.isValid()) {
                auto* angle = new AngleItem();
                angle->SetAngleGeometry(line.box.topLeft(), line.box.size(), line.startAngle, line.sweep, stroke,
                                        style.strokeWidth);
                items.append(angle);
                continue;
            }
            if (line.kind == FunctionPlot::ShapeKind::ARC && stroke.isValid()) {
                auto* arc = new ArcItem();
                arc->SetArcGeometry(line.box.topLeft(), line.box.size(), line.startAngle, line.sweep, stroke,
                                    style.strokeWidth);
                items.append(arc);
                continue;
            }
        }

        if (stroke.isValid()) {
            auto* curve = new CurveItem();
            curve->SetStrokePoints(points, stroke, style.strokeWidth, 0.0, true);
            items.append(curve);
        }

        // 闭合才补填充面，且自交换出的每一块各落一个图元；面不带描线，避免和曲线叠出双描边。
        // 曲线本身保留：函数路径不替换采样线，只在需要的地方补面。
        if (fill.isValid() && chain.closed) {
            for (const QPainterPath& region : FormulaRegions::FromRing(points)) {
                PolygonItem::Layer layer;
                layer.path = region;
                layer.fill = fill;
                layer.stroke = QColor(Qt::transparent);
                layer.strokeWidth = 0.5;
                layer.filled = true;
                layer.role = PolygonItem::LayerRole::FILLED_AREA;
                items.append(new PolygonItem({layer}, style.fillStyle, Qt::SolidLine));
            }
        }
    }
    return items;
}
