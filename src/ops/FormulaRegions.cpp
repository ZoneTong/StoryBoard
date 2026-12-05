#include "ops/FormulaRegions.h"

#include "ops/ClosedLoops.h"
#include "ops/PathRegions.h"

#include <QPolygonF>

namespace {

// 面积过小的区域当作采样噪声：不足一平方公式单位（一格见方的 1/4096）就丢掉。
constexpr qreal MIN_AREA = 1.0 / 4096.0;
// 函数链点数有上限，逐对求交给一个够用的预算即可：用完就按"没有更多自交"收手。
constexpr int MAX_PAIR_CHECKS = 4000000;

} // namespace

QList<QPainterPath> FormulaRegions::FromRing(const QVector<QPointF>& ring)
{
    QList<QPainterPath> regions;
    if (ring.size() < 3) {
        return regions;
    }
    // 切环与画笔共用一份实现，差别只在口径：链首尾已经重合，按闭合圈处理。
    ClosedLoops::Options options;
    options.closedRing = true;
    options.maxPairChecks = MAX_PAIR_CHECKS;
    options.maxLoops = MAX_REGIONS;
    const ClosedLoops::Result split = ClosedLoops::Split(QPolygonF(ring), options);

    // 每块再按互不相连拆分：一条链可能既自交又分开成几段。
    for (const QPolygonF& loop : split.loops) {
        if (loop.size() < 3) {
            continue;
        }
        QPainterPath path;
        path.setFillRule(Qt::OddEvenFill);
        path.addPolygon(loop);
        path.closeSubpath();
        for (const QPainterPath& part : PathRegions::SplitDisjoint(path)) {
            if (regions.size() >= MAX_REGIONS) {
                return regions;
            }
            if (qAbs(PathRegions::Area(part)) < MIN_AREA) {
                continue;
            }
            regions.append(part);
        }
    }
    return regions;
}
