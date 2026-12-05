#include "ops/FormulaRegions.h"
#include "ops/PathRegions.h"
#include "selftest/core/SelfTestContext.h"
#include "selftest/core/SelftestEntries.h"

#include <QPointF>
#include <QVector>

namespace {

// 闭合环按「起点重复一次收尾」给出，和采样链的形态一致。
QVector<QPointF> Ring(const QVector<QPointF>& corners)
{
    QVector<QPointF> ring = corners;
    if (!ring.isEmpty()) {
        ring.append(ring.constFirst());
    }
    return ring;
}

} // namespace

// 函数闭合链 → 填充区域：正方形一区、8 字形两区、退化环零区。
void selftest::RunFormulaRegionTests(Context& ctx)
{
    // 1) 一个简单方框：只有一块，面积等于边长平方。
    {
        const QVector<QPointF> square =
            Ring({QPointF(0.0, 0.0), QPointF(128.0, 0.0), QPointF(128.0, 128.0), QPointF(0.0, 128.0)});
        const QList<QPainterPath> regions = FormulaRegions::FromRing(square);
        const qreal area = regions.isEmpty() ? 0.0 : qAbs(PathRegions::Area(regions.constFirst()));
        ctx.Check(regions.size() == 1 && qAbs(area - 16384.0) < 1.0,
                  QStringLiteral("A square ring yields one region of its own area"),
                  QStringLiteral("regions=%1 area=%2").arg(regions.size()).arg(area, 0, 'f', 1));
    }

    // 2) 8 字形自交：两个圈各成一块，不该被并成一块或整体丢掉。
    {
        // 蝴蝶结：两条对角线在中心相交，是真正的自交环，不是凹六边形。
        const QVector<QPointF> figure =
            Ring({QPointF(0.0, 0.0), QPointF(128.0, 128.0), QPointF(0.0, 128.0), QPointF(128.0, 0.0)});
        const QList<QPainterPath> regions = FormulaRegions::FromRing(figure);
        qreal total = 0.0;
        for (const QPainterPath& region : regions) {
            total += qAbs(PathRegions::Area(region));
        }
        ctx.Check(regions.size() == 2 && qAbs(total - 8192.0) < 2.0,
                  QStringLiteral("A self-crossing ring splits into two regions"),
                  QStringLiteral("regions=%1 area=%2").arg(regions.size()).arg(total, 0, 'f', 1));
    }

    // 3) 点位不足与共线退化：没有面积就不该落面。
    {
        const QVector<QPointF> line = Ring({QPointF(0.0, 0.0), QPointF(64.0, 0.0), QPointF(128.0, 0.0)});
        const QList<QPainterPath> regions = FormulaRegions::FromRing(line);
        const QList<QPainterPath> tooFew = FormulaRegions::FromRing({QPointF(0.0, 0.0), QPointF(64.0, 64.0)});
        ctx.Check(regions.isEmpty() && tooFew.isEmpty(), QStringLiteral("A degenerate ring yields no region"),
                  QStringLiteral("collinear=%1 few=%2").arg(regions.size()).arg(tooFew.size()));
    }
}
