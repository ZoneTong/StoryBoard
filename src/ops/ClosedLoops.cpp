#include "ops/ClosedLoops.h"

#include <QLineF>

namespace {

struct Budget {
    int left = 0;
    bool truncated = false;
    int used = 0;
};

// 两条线段真交叉（不含端点相接）时返回交点。
bool CrossPoint(const QPointF& a, const QPointF& b, const QPointF& c, const QPointF& d, qreal touchEps, QPointF* hit)
{
    QPointF point;
    if (QLineF(a, b).intersects(QLineF(c, d), &point) != QLineF::BoundedIntersection) {
        return false;
    }
    if (QLineF(point, a).length() < touchEps || QLineF(point, b).length() < touchEps ||
        QLineF(point, c).length() < touchEps || QLineF(point, d).length() < touchEps) {
        return false;
    }
    *hit = point;
    return true;
}

// 首段与末段在闭合圈里天然相邻，不能当自交。
bool Adjacent(int first, int second, int edges, bool closedRing)
{
    if (second == first + 1) {
        return true;
    }
    return closedRing && first == 0 && second == edges - 1;
}

// 找第一处自交：不相邻的两段交叉。预算用完就收手，按"没有更多自交"处理。
bool FindCrossing(const QVector<QPointF>& ring, const ClosedLoops::Options& options, Budget* budget, int* firstEdge,
                  int* secondEdge, QPointF* hit)
{
    const int edges = options.closedRing ? ring.size() : ring.size() - 1;
    for (int i = 0; i + 1 < ring.size() && i < edges; ++i) {
        for (int j = i + 2; j < edges; ++j) {
            if (Adjacent(i, j, edges, options.closedRing)) {
                continue;
            }
            if (--budget->left < 0) {
                budget->truncated = true;
                return false;
            }
            ++budget->used;
            const QPointF& firstFrom = ring.at(i);
            const QPointF& firstTo = ring.at((i + 1) % ring.size());
            const QPointF& secondFrom = ring.at(j);
            const QPointF& secondTo = ring.at((j + 1) % ring.size());
            if (!CrossPoint(firstFrom, firstTo, secondFrom, secondTo, options.touchEps, hit)) {
                continue;
            }
            // 收笔正好回到起笔点：这是闭合，不是自交。
            if (options.skipStartHit && j == 0 && QLineF(*hit, ring.constFirst()).length() < options.touchEps) {
                continue;
            }
            *firstEdge = i;
            *secondEdge = j;
            return true;
        }
    }
    return false;
}

// 在交点处把圈切成两段，各自继续找自交，直到每段都不再自交。
void SplitAt(const QVector<QPointF>& ring, const ClosedLoops::Options& options, int depth, Budget* budget,
             bool* crossed, QList<QVector<QPointF>>* loops)
{
    // 切出来的圈可能只剩三个点：三角形本身就是合法区域，不能当退化丢掉。
    if (ring.size() < 3 || loops->size() >= options.maxLoops || depth >= options.maxDepth) {
        loops->append(ring);
        return;
    }
    int first = 0;
    int second = 0;
    QPointF hit;
    if (!FindCrossing(ring, options, budget, &first, &second, &hit)) {
        loops->append(ring);
        return;
    }
    *crossed = true;

    QVector<QPointF> head;
    head.reserve(second - first + 2);
    for (int k = first + 1; k <= second; ++k) {
        head.append(ring.at(k));
    }
    head.append(hit);

    QVector<QPointF> tail;
    tail.reserve(ring.size() - (second - first) + 1);
    for (int k = 0; k <= first; ++k) {
        tail.append(ring.at(k));
    }
    tail.append(hit);
    for (int k = second + 1; k < ring.size(); ++k) {
        tail.append(ring.at(k));
    }
    SplitAt(head, options, depth + 1, budget, crossed, loops);
    SplitAt(tail, options, depth + 1, budget, crossed, loops);
}

// 画笔口径的相交：端点接触也算（收笔正好蹭到既有的点也是回穿）。
bool SegmentCross(const QPointF& firstFrom, const QPointF& firstTo, const QPointF& secondFrom, const QPointF& secondTo,
                  QPointF* hit)
{
    QPointF point;
    if (QLineF(firstFrom, firstTo).intersects(QLineF(secondFrom, secondTo), &point) != QLineF::BoundedIntersection) {
        return false;
    }
    *hit = point;
    return true;
}

// 交点切出的环面积：交点 + head+1..tail 的折线围成的多边形，鞋带公式就地算。
qreal LoopArea(const QPolygonF& ring, int head, int tail, const QPointF& hit)
{
    qreal sum = 0.0;
    QPointF previous = hit;
    for (int i = head + 1; i <= tail; ++i) {
        const QPointF& point = ring.at(i);
        sum += previous.x() * point.y() - point.x() * previous.y();
        previous = point;
    }
    sum += previous.x() * hit.y() - hit.x() * previous.y();
    return qAbs(sum) * 0.5;
}

} // namespace

// 交点从后往前找：同一处轨迹回穿往往落在末段，先看靠后的交点更符合"收笔围出的圈"。
bool ClosedLoops::LargestLoop(const QPolygonF& ring, const Options& options, QPolygonF* loop, qreal* area)
{
    const int count = ring.size();
    if (count < 4) {
        return false;
    }
    Budget budget;
    budget.left = options.maxPairChecks;
    const int edges = options.closedRing ? count : count - 1;
    int bestHead = -1;
    int bestTail = -1;
    QPointF bestHit;
    qreal bestArea = 0.0;
    QPointF hit;
    bool outOfBudget = false;
    for (int i = count - 2; i >= 2 && !outOfBudget; --i) {
        for (int j = 0; j <= i - 2; ++j) {
            if (Adjacent(j, i, edges, options.closedRing)) {
                continue;
            }
            // 预算耗尽就带着已找到的最大圈收手；直接 return 会把 loop/area 留在空值上。
            if (--budget.left < 0) {
                outOfBudget = true;
                break;
            }
            if (!SegmentCross(ring.at(j), ring.at(j + 1), ring.at(i), ring.at(i + 1), &hit)) {
                continue;
            }
            if (options.skipStartHit && j == 0 && QLineF(hit, ring.constFirst()).length() < options.touchEps) {
                continue;
            }
            const qreal candidate = LoopArea(ring, j, i, hit);
            if (candidate > bestArea) {
                bestArea = candidate;
                bestHead = j;
                bestTail = i;
                bestHit = hit;
            }
        }
    }
    if (bestHead < 0 || bestArea <= 0.0) {
        return false;
    }
    QPolygonF points;
    points.reserve(bestTail - bestHead + 2);
    points.append(bestHit);
    for (int i = bestHead + 1; i <= bestTail; ++i) {
        points.append(ring.at(i));
    }
    points.append(bestHit);
    *loop = points;
    if (area) {
        *area = bestArea;
    }
    return true;
}

ClosedLoops::Result ClosedLoops::Split(const QPolygonF& ring, const Options& options)
{
    Result result;
    QVector<QPointF> points(ring);
    // 闭合圈的首末同点不算一条边：去掉重复末点，边数才与点数一致。
    if (options.closedRing && points.size() >= 2 &&
        QLineF(points.constFirst(), points.constLast()).length() < options.touchEps) {
        points.removeLast();
    }
    if (points.size() < 3) {
        return result;
    }

    Budget budget;
    budget.left = options.maxPairChecks;
    QList<QVector<QPointF>> pieces;
    SplitAt(points, options, 0, &budget, &result.crossed, &pieces);
    result.truncated = budget.truncated;
    result.pairChecks = budget.used;
    result.loops.reserve(pieces.size());
    for (const QVector<QPointF>& piece : pieces) {
        result.loops.append(QPolygonF(piece));
    }
    return result;
}
