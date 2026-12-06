#include "items/lines/CurveItem.h"
#include "items/lines/StraightLineItem.h"
#include "items/polygon/PolygonItem.h"
#include "items/properties/ItemProperties.h"
#include "items/shapes/ShapeAbstractItem.h"
#include "ops/FormulaItemBuilder.h"
#include "ops/FormulaPlot.h"
#include "selftest/core/SelfTestContext.h"
#include "selftest/core/SelftestEntries.h"

#include <QColor>

namespace {

FormulaItems::Style StrokeOnly()
{
    FormulaItems::Style style;
    style.stroke = QColor(QStringLiteral("#1E293B"));
    style.strokeWidth = 2.0;
    return style;
}

FormulaItems::Placement Centered()
{
    FormulaItems::Placement placement;
    placement.origin = QPointF(0.0, 0.0);
    placement.scale = 1.0;
    return placement;
}

} // namespace

// 采样结果 → 图元列表：直线 / 面族 / 曲线加面 / 两色皆空，四种落法各验一条。
void selftest::RunFormulaItemTests(Context& ctx)
{
    // 1) 一条斜线：识别成直线图元，不再是一整条采样曲线。
    {
        const FunctionPlot::Result result = FunctionPlot::Sample(QStringLiteral("y = x; x ∈ [0, 128]"));
        const QList<CanvasItem*> items = FormulaItems::Build(result, Centered(), StrokeOnly());
        const bool straight = items.size() == 1 && dynamic_cast<StraightLineItem*>(items.constFirst()) != nullptr;
        ctx.Check(
            straight && FormulaItems::BaseScale(result) > 0.0,
            QStringLiteral("A straight formula lands as one straight line"),
            QStringLiteral("items=%1 ok=%2 chains=%3").arg(items.size()).arg(result.ok).arg(result.chains.size()));
        qDeleteAll(items);
    }

    // 2) 四段围成的矩形：整条换成矩形图元，且不再叠同形曲线。
    {
        const FunctionPlot::Result result = FunctionPlot::Sample(
            QStringLiteral("y = 1; x ∈ [0, 2] | x = 0; y ∈ [1, 0] | y = 0; x ∈ [0, 2] | x = 2; y ∈ [0, 1]"));
        const QList<CanvasItem*> items = FormulaItems::Build(result, Centered(), StrokeOnly());
        const bool face = items.size() == 1 && dynamic_cast<ShapeAbstractItem*>(items.constFirst()) != nullptr &&
                          !dynamic_cast<CurveItem*>(items.constFirst());
        ctx.Check(face, QStringLiteral("A closed rectangle lands as a rectangle item"),
                  QStringLiteral("items=%1").arg(items.size()));
        qDeleteAll(items);
    }

    // 3) 认不出的闭合环：曲线保留，另外补一个无描线的填充面。
    {
        FormulaItems::Style style = StrokeOnly();
        style.fill = QColor(QStringLiteral("#FDE68A"));
        style.fillStyle = FillStyle::SOLID;
        const FunctionPlot::Result result =
            FunctionPlot::Sample(QStringLiteral("r = 1 + 0.25*cos(5*θ); θ ∈ [0, 2*pi]"));
        const QList<CanvasItem*> items = FormulaItems::Build(result, Centered(), style);
        int curves = 0;
        int faces = 0;
        for (CanvasItem* item : items) {
            if (dynamic_cast<CurveItem*>(item)) {
                ++curves;
            } else if (dynamic_cast<PolygonItem*>(item)) {
                ++faces;
            }
        }
        ctx.Check(curves == 1 && faces == 1,
                  QStringLiteral("An unrecognized closed ring keeps its curve and adds one face"),
                  QStringLiteral("curves=%1 faces=%2").arg(curves).arg(faces));
        qDeleteAll(items);
    }

    // 4) 描线与填充都是空：只有曲线分支会画，结果是零件，插入流程据此提示。
    {
        const FunctionPlot::Result result = FunctionPlot::Sample(QStringLiteral("y = sin(x); x ∈ [0, 2*pi]"));
        const QList<CanvasItem*> items = FormulaItems::Build(result, Centered(), FormulaItems::Style{});
        ctx.Check(items.isEmpty(), QStringLiteral("No stroke and no fill yields no item"),
                  QStringLiteral("items=%1").arg(items.size()));
        qDeleteAll(items);
    }

    // 5) 倍率只缩一次：同一条公式在 scale=2 下的几何应正好是 scale=1 的两倍。
    {
        FormulaItems::Placement doubled = Centered();
        doubled.scale = 2.0;
        const FunctionPlot::Result lineResult = FunctionPlot::Sample(QStringLiteral("y = x; x ∈ [0, 1]"));
        const QList<CanvasItem*> one = FormulaItems::Build(lineResult, Centered(), StrokeOnly());
        const QList<CanvasItem*> two = FormulaItems::Build(lineResult, doubled, StrokeOnly());
        bool lineOk = false;
        if (one.size() == 1 && two.size() == 1) {
            const QVector<QPointF> a = static_cast<StraightLineItem*>(one.constFirst())->StrokePoints();
            const QVector<QPointF> b = static_cast<StraightLineItem*>(two.constFirst())->StrokePoints();
            // 端点带图元自身的边框余量，比两点跨度而不是绝对坐标。
            const QPointF spanA = a.constLast() - a.constFirst();
            const QPointF spanB = b.constLast() - b.constFirst();
            lineOk = a.size() == 2 && b.size() == 2 && qAbs(spanB.x() - 2.0 * spanA.x()) < 1e-6 &&
                     qAbs(spanB.y() - 2.0 * spanA.y()) < 1e-6;
        }
        qDeleteAll(one);
        qDeleteAll(two);

        const FunctionPlot::Result circleResult = FunctionPlot::Sample(QStringLiteral("r = 1; θ ∈ [0, 2*pi]"));
        const QList<CanvasItem*> small = FormulaItems::Build(circleResult, Centered(), StrokeOnly());
        const QList<CanvasItem*> large = FormulaItems::Build(circleResult, doubled, StrokeOnly());
        bool faceOk = false;
        if (small.size() == 1 && large.size() == 1) {
            const QPointF smallAt = small.constFirst()->PropertyValue(ItemProperty::POSITION).toPointF();
            const QSizeF smallSize = small.constFirst()->PropertyValue(ItemProperty::SIZE).toSizeF();
            const QPointF largeAt = large.constFirst()->PropertyValue(ItemProperty::POSITION).toPointF();
            const QSizeF largeSize = large.constFirst()->PropertyValue(ItemProperty::SIZE).toSizeF();
            faceOk = qAbs(largeAt.x() - 2.0 * smallAt.x()) < 1e-6 && qAbs(largeAt.y() - 2.0 * smallAt.y()) < 1e-6 &&
                     qAbs(largeSize.width() - 2.0 * smallSize.width()) < 1e-6 &&
                     qAbs(largeSize.height() - 2.0 * smallSize.height()) < 1e-6;
        }
        ctx.Check(lineOk && faceOk, QStringLiteral("The placement scale is applied exactly once"),
                  QStringLiteral("line=%1 face=%2").arg(lineOk).arg(faceOk));
        qDeleteAll(small);
        qDeleteAll(large);
    }
}
