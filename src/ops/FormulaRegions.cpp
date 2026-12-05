#include "ops/FormulaRegions.h"

#include "ops/PathRegions.h"

#include <QLineF>
#include <QPolygonF>

namespace {

// 面积过小的区域当作采样噪声：不足一平方公式单位（一格见方的 1/4096）就丢掉。
constexpr qreal MIN_AREA = 1.0 / 4096.0;
// 端点相接不算自交：环首尾本来就重合，段与段之间也常共点。
constexpr qreal TOUCH_EPS = 0.5;
// 递归层数上限，防止病态输入把切环变成无底洞。
constexpr int MAX_DEPTH = 12;

// 两条线段真交叉（不含端点相接）时返回交点。
bool CrossPoint(const QPointF& a, const QPointF& b, const QPointF& c, const QPointF& d, QPointF* hit)
{
    QPointF point;
    if (QLineF(a, b).intersects(QLineF(c, d), &point) != QLineF::BoundedIntersection) {
        return false;
    }
    if (QLineF(point, a).length() < TOUCH_EPS || QLineF(point, b).length() < TOUCH_EPS ||
        QLineF(point, c).length() < TOUCH_EPS || QLineF(point, d).length() < TOUCH_EPS) {
        return false;
    }
    *hit = point;
    return true;
}

// 找第一处自交：不相邻的两段（跳过首段与末段的天然相邻）交叉。
bool FindCrossing(const QVector<QPointF>& ring, int* firstEdge, int* secondEdge, QPointF* hit)
{
    const int count = ring.size();
    for (int i = 0; i + 1 < count; ++i) {
        for (int j = i + 2; j + 1 < count; ++j) {
            if (i == 0 && j + 1 == count - 1) {
                continue;
            }
            if (CrossPoint(ring.at(i), ring.at(i + 1), ring.at(j), ring.at(j + 1), hit)) {
                *firstEdge = i;
                *secondEdge = j;
                return true;
            }
        }
    }
    return false;
}

// 在交点处把环切成两个圈：8 字形自交就得到左右两瓣。切完继续递归，
// 直到每个圈都不再自交。
void SplitLoops(const QVector<QPointF>& ring, int depth, QList<QPolygonF>* loops)
{
    // 切出来的圈可能只剩三个点：三角形本身就是合法区域，不能当退化丢掉。
    if (ring.size() < 3 || loops->size() >= FormulaRegions::MAX_REGIONS) {
        return;
    }
    int i = 0;
    int j = 0;
    QPointF hit;
    if (depth >= MAX_DEPTH || !FindCrossing(ring, &i, &j, &hit)) {
        loops->append(QPolygonF(ring));
        return;
    }
    QVector<QPointF> head;
    head.reserve(j - i + 2);
    for (int k = i + 1; k <= j; ++k) {
        head.append(ring.at(k));
    }
    head.append(hit);

    QVector<QPointF> tail;
    tail.reserve(ring.size() - (j - i) + 1);
    for (int k = 0; k <= i; ++k) {
        tail.append(ring.at(k));
    }
    tail.append(hit);
    for (int k = j + 1; k < ring.size(); ++k) {
        tail.append(ring.at(k));
    }
    SplitLoops(head, depth + 1, loops);
    SplitLoops(tail, depth + 1, loops);
}

// 闭合环拆成互不自交的圈：首尾补同一点后逐处切，面积不足的圈丢掉。
QList<QPainterPath> RingLoops(const QVector<QPointF>& ring)
{
    QList<QPainterPath> loops;
    QVector<QPointF> closed = ring;
    if (closed.constFirst() != closed.constLast()) {
        closed.append(closed.constFirst());
    }
    QList<QPolygonF> pieces;
    SplitLoops(closed, 0, &pieces);
    for (const QPolygonF& piece : pieces) {
        if (piece.size() < 3) {
            continue;
        }
        QPainterPath path;
        path.setFillRule(Qt::OddEvenFill);
        path.addPolygon(piece);
        path.closeSubpath();
        if (qAbs(PathRegions::Area(path)) < MIN_AREA) {
            continue;
        }
        loops.append(path);
    }
    return loops;
}

} // namespace

QList<QPainterPath> FormulaRegions::FromRing(const QVector<QPointF>& ring)
{
    QList<QPainterPath> regions;
    if (ring.size() < 3) {
        return regions;
    }
    // 自交切圈之后，每块再按互不相连拆分：一条链可能既自交又分开成几段。
    for (const QPainterPath& loop : RingLoops(ring)) {
        for (const QPainterPath& part : PathRegions::SplitDisjoint(loop)) {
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
