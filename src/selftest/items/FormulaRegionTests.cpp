#include "ops/ClosedLoops.h"
#include "ops/FormulaRegions.h"
#include "ops/PathRegions.h"
#include "selftest/core/SelfTestContext.h"
#include "selftest/core/SelftestEntries.h"

#include <QPointF>
#include <QPolygonF>
#include <QVector>
#include <QtMath>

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
    // 4) 求交预算：预算耗尽就收手，不当成没自交，也不把已切出的圈吞掉。
    {
        QPolygonF dense;
        for (int i = 0; i < 120; ++i) {
            const qreal angle = i * 0.37;
            dense.append(QPointF(64.0 + 40.0 * qCos(angle), 64.0 + 40.0 * qSin(angle)));
        }
        ClosedLoops::Options options;
        options.maxPairChecks = 24;
        const ClosedLoops::Result split = ClosedLoops::Split(dense, options);
        ctx.Check(split.truncated && !split.loops.isEmpty(),
                  QStringLiteral("An exhausted crossing budget stops early and keeps the pieces"),
                  QStringLiteral("truncated=%1 loops=%2 checks=%3")
                      .arg(split.truncated)
                      .arg(split.loops.size())
                      .arg(split.pairChecks));
    }
    // 5) LargestLoop 预算耗尽时要把已找到的圈交出来，不能返回 true 却留空环。
    {
        QPolygonF ring;
        // 第 0 段与第 4 段在 (5,5) 交叉：i 从后往前扫，第一次配对就能命中。
        ring << QPointF(0.0, 0.0) << QPointF(10.0, 10.0) << QPointF(20.0, 0.0) << QPointF(20.0, 20.0)
             << QPointF(0.0, 10.0) << QPointF(10.0, 0.0);
        ClosedLoops::Options options;
        options.maxPairChecks = 3;
        QPolygonF loop;
        qreal area = 0.0;
        const bool found = ClosedLoops::LargestLoop(ring, options, &loop, &area);
        ctx.Check(found && loop.size() >= 3 && area > 0.0,
                  QStringLiteral("An exhausted budget still returns the loop it already found"),
                  QStringLiteral("found=%1 points=%2 area=%3").arg(found).arg(loop.size()).arg(area));
    }
}