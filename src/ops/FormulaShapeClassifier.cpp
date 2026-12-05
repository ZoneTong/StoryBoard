#include "ops/FormulaShapeClassifier.h"

#include <QLineF>
#include <QtMath>
#include <cmath>

namespace FunctionPlot {
namespace {

constexpr qreal TOLERANCE_PX = 1.5;
constexpr qreal PARALLEL_TOLERANCE = 0.02; // sin(夹角) 上限，约 1.1°
constexpr qreal ROTATION_TOLERANCE_DEG = 2.0;

qreal DistanceToSegment(const QPointF& point, const QPointF& start, const QPointF& end)
{
    const qreal dx = end.x() - start.x();
    const qreal dy = end.y() - start.y();
    const qreal lengthSquared = dx * dx + dy * dy;
    if (lengthSquared < 1e-9) {
        return QLineF(point, start).length();
    }
    qreal t = ((point.x() - start.x()) * dx + (point.y() - start.y()) * dy) / lengthSquared;
    t = qBound(0.0, t, 1.0);
    return QLineF(point, QPointF(start.x() + t * dx, start.y() + t * dy)).length();
}

QRectF BoxOf(const QVector<QPointF>& points)
{
    QRectF box(points.constFirst(), QSizeF(0.0, 0.0));
    for (const QPointF& point : points) {
        box.setLeft(qMin(box.left(), point.x()));
        box.setTop(qMin(box.top(), point.y()));
        box.setRight(qMax(box.right(), point.x()));
        box.setBottom(qMax(box.bottom(), point.y()));
    }
    return box;
}

QVector<QPointF> Simplified(const QVector<QPointF>& points, qreal tolerance)
{
    if (points.size() < 3) {
        return points;
    }
    QVector<QPointF> out;
    QVector<QPair<int, int>> pending;
    QVector<bool> keep(points.size(), false);
    keep[0] = true;
    keep[points.size() - 1] = true;
    pending.append({0, points.size() - 1});
    while (!pending.isEmpty()) {
        const QPair<int, int> span = pending.takeLast();
        qreal farthest = 0.0;
        int index = -1;
        for (int i = span.first + 1; i < span.second; ++i) {
            const qreal distance = DistanceToSegment(points.at(i), points.at(span.first), points.at(span.second));
            if (distance > farthest) {
                farthest = distance;
                index = i;
            }
        }
        if (index >= 0 && farthest > tolerance) {
            keep[index] = true;
            pending.append({span.first, index});
            pending.append({index, span.second});
        }
    }
    for (int i = 0; i < points.size(); ++i) {
        if (keep.at(i)) {
            out.append(points.at(i));
        }
    }
    return out;
}

// 闭合链的首尾几乎重合，算顶点前先去掉重复的末点。
// 顶点靠转角找，而不是靠 RDP：闭环首尾同点会让 RDP 的弦退化，
// 把起点附近的采样点误判成顶点。转角法对直线段上的等距采样天然免疫。
QVector<QPointF> RingVertices(const QVector<QPointF>& ring)
{
    QVector<QPointF> points = ring;
    if (points.size() >= 2 && QLineF(points.constFirst(), points.constLast()).length() <= 1.0) {
        points.removeLast();
    }
    const int count = int(points.size());
    if (count < 4) {
        return points;
    }

    constexpr qreal CORNER_DEGREES = 15.0;
    QVector<bool> corner(count, false);
    for (int i = 0; i < count; ++i) {
        const QPointF previous = points.at((i + count - 1) % count);
        const QPointF next = points.at((i + 1) % count);
        const QPointF incoming = points.at(i) - previous;
        const QPointF outgoing = next - points.at(i);
        const qreal cross = incoming.x() * outgoing.y() - incoming.y() * outgoing.x();
        const qreal dot = incoming.x() * outgoing.x() + incoming.y() * outgoing.y();
        if (std::fabs(qRadiansToDegrees(std::atan2(cross, dot))) >= CORNER_DEGREES) {
            corner[i] = true;
        }
    }

    // 从某个非角点之后开始收集：否则环绕在 0 号点上的连续角点会被切断。
    int start = -1;
    for (int i = 0; i < count; ++i) {
        if (!corner.at(i)) {
            start = i;
            break;
        }
    }
    if (start < 0) {
        return points; // 每个点都是角点，说明采样密到没有直边，直接当顶点
    }

    QVector<QPointF> vertices;
    for (int step = 1; step <= count; ++step) {
        const int i = (start + step) % count;
        if (corner.at(i) && !corner.at((i + count - 1) % count)) {
            vertices.append(points.at(i)); // 连续角点只取进入的那一个
        }
    }
    if (vertices.size() < 3) {
        return points.mid(0, 3); // 平滑曲线不进面族识别，交给多边形兜底
    }
    return vertices;
}

qreal EdgeLength(const QPointF& a, const QPointF& b)
{
    return QLineF(a, b).length();
}

qreal CrossRatio(const QPointF& a, const QPointF& b, const QPointF& c, const QPointF& d)
{
    const QPointF u = b - a;
    const QPointF v = d - c;
    const qreal lengths = std::hypot(u.x(), u.y()) * std::hypot(v.x(), v.y());
    if (lengths < 1e-9) {
        return 1.0;
    }
    return std::fabs(u.x() * v.y() - u.y() * v.x()) / lengths;
}

qreal DotRatio(const QPointF& a, const QPointF& b, const QPointF& c, const QPointF& d)
{
    const QPointF u = b - a;
    const QPointF v = d - c;
    const qreal lengths = std::hypot(u.x(), u.y()) * std::hypot(v.x(), v.y());
    if (lengths < 1e-9) {
        return 0.0;
    }
    return std::fabs(u.x() * v.x() + u.y() * v.y()) / lengths;
}

bool NearlyEqualEdges(const QVector<QPointF>& vertices, qreal tolerance)
{
    qreal shortest = 1e9;
    qreal longest = 0.0;
    for (int i = 0; i < vertices.size(); ++i) {
        const qreal length = EdgeLength(vertices.at(i), vertices.at((i + 1) % vertices.size()));
        shortest = qMin(shortest, length);
        longest = qMax(longest, length);
    }
    return shortest > 4.0 && longest / shortest <= 1.0 + tolerance;
}

ShapeGuess GuessLine(const QVector<QPointF>& points)
{
    ShapeGuess guess;
    if (points.size() < 2) {
        return guess;
    }
    qreal farthest = 0.0;
    for (int i = 1; i + 1 < points.size(); ++i) {
        farthest = qMax(farthest, DistanceToSegment(points.at(i), points.constFirst(), points.constLast()));
    }
    if (farthest > TOLERANCE_PX || EdgeLength(points.constFirst(), points.constLast()) < 4.0) {
        return guess;
    }
    guess.kind = ShapeKind::LINE;
    guess.start = points.constFirst();
    guess.end = points.constLast();
    return guess;
}

// 圆弧：取首、中、末三点定圆，再看全链是否贴圆；近直线时圆心跑到无穷远，用半径上限挡掉。
ShapeGuess GuessArc(const QVector<QPointF>& points)
{
    ShapeGuess guess;
    if (points.size() < 8) {
        return guess;
    }
    const QPointF a = points.constFirst();
    const QPointF b = points.at(points.size() / 2);
    const QPointF c = points.constLast();
    const qreal d = 2.0 * (a.x() * (b.y() - c.y()) + b.x() * (c.y() - a.y()) + c.x() * (a.y() - b.y()));
    if (std::fabs(d) < 1e-6) {
        return guess;
    }
    const qreal aSquared = a.x() * a.x() + a.y() * a.y();
    const qreal bSquared = b.x() * b.x() + b.y() * b.y();
    const qreal cSquared = c.x() * c.x() + c.y() * c.y();
    const QPointF center((aSquared * (b.y() - c.y()) + bSquared * (c.y() - a.y()) + cSquared * (a.y() - b.y())) / d,
                         (aSquared * (c.x() - b.x()) + bSquared * (a.x() - c.x()) + cSquared * (b.x() - a.x())) / d);
    const qreal radius = QLineF(center, a).length();
    if (!std::isfinite(radius) || radius > 4000.0 || radius < 8.0) {
        return guess;
    }
    qreal worst = 0.0;
    for (const QPointF& point : points) {
        worst = qMax(worst, std::fabs(QLineF(center, point).length() - radius));
    }
    if (worst > TOLERANCE_PX) {
        return guess;
    }
    const qreal startAngle = std::atan2(a.y() - center.y(), a.x() - center.x());
    qreal sweep = std::atan2(c.y() - center.y(), c.x() - center.x()) - startAngle;
    while (sweep <= -M_PI) {
        sweep += 2.0 * M_PI;
    }
    while (sweep > M_PI) {
        sweep -= 2.0 * M_PI;
    }
    if (std::fabs(qRadiansToDegrees(sweep)) < 5.0) {
        return guess;
    }
    guess.kind = ShapeKind::ARC;
    guess.center = center;
    guess.radius = radius;
    guess.startAngle = qRadiansToDegrees(startAngle);
    guess.sweep = qRadiansToDegrees(sweep);
    guess.box = QRectF(center.x() - radius, center.y() - radius, 2.0 * radius, 2.0 * radius);
    return guess;
}


// 正弦：自变量单调的那一轴当 t，另一轴当幅度。靠极值点定振幅、半周期与相位，
// 再回头验全链残差——只认能用一个正弦完整解释的链，宁可不认也不硬凑。
ShapeGuess GuessSine(const QVector<QPointF>& points)
{
    ShapeGuess guess;
    if (points.size() < 16) {
        return guess;
    }
    bool xRising = true;
    bool yRising = true;
    for (int i = 1; i < points.size(); ++i) {
        if (points.at(i).x() < points.at(i - 1).x() - 0.5) {
            xRising = false;
        }
        if (points.at(i).y() < points.at(i - 1).y() - 0.5) {
            yRising = false;
        }
    }
    if (xRising == yRising) {
        return guess; // 两轴同时单调（斜线）或同时不单调（回环）都不是函数波形
    }
    const bool useX = xRising;
    QVector<QPointF> mapped;
    mapped.reserve(points.size());
    for (const QPointF& point : points) {
        mapped.append(useX ? point : QPointF(point.y(), point.x()));
    }

    // 极值：相邻两段的方向翻号处就是转折点。不能只比较峰顶两侧的小增量——
    // 采样点恰好压在峰上时两侧增量都接近 0，会被噪声阈值整段滤掉。
    QVector<QPointF> extremes;
    int direction = 0;
    int lastIndex = -1;
    for (int i = 1; i < mapped.size(); ++i) {
        const qreal delta = mapped.at(i).y() - mapped.at(i - 1).y();
        if (std::fabs(delta) < 1e-9) {
            continue;
        }
        const int step = delta > 0.0 ? 1 : -1;
        if (direction != 0 && step != direction) {
            const int turn = i - 1;
            if (lastIndex < 0 || std::fabs(mapped.at(turn).y() - mapped.at(lastIndex).y()) > 0.5) {
                extremes.append(mapped.at(turn));
                lastIndex = turn;
            }
        }
        direction = step;
    }
    if (extremes.size() < 2) {
        return guess;
    }
    // 取振幅差最大的一对相邻极值：截断波形里首尾的偏差不会把振幅估小。
    int bestIndex = 0;
    qreal bestSpan = 0.0;
    for (int i = 0; i + 1 < extremes.size(); ++i) {
        const qreal span = std::fabs(extremes.at(i + 1).y() - extremes.at(i).y());
        if (span > bestSpan) {
            bestSpan = span;
            bestIndex = i;
        }
    }
    const qreal halfPeriod = std::fabs(extremes.at(bestIndex + 1).x() - extremes.at(bestIndex).x());
    if (halfPeriod < 8.0) {
        return guess;
    }
    const qreal amplitude = bestSpan / 2.0;
    if (amplitude < 4.0) {
        return guess;
    }
    const qreal offset = (extremes.at(bestIndex).y() + extremes.at(bestIndex + 1).y()) / 2.0;
    const qreal frequency = M_PI / halfPeriod;
    const qreal sign = extremes.at(bestIndex).y() > offset ? 1.0 : -1.0;
    const qreal phase = sign * M_PI / 2.0 - frequency * extremes.at(bestIndex).x();

    qreal worst = 0.0;
    for (const QPointF& point : mapped) {
        const qreal predicted = offset + amplitude * std::sin(frequency * point.x() + phase);
        worst = qMax(worst, std::fabs(point.y() - predicted));
    }
    if (worst > TOLERANCE_PX) {
        return guess;
    }

    const qreal span = mapped.constLast().x() - mapped.constFirst().x();
    const int cycles = qRound(span / (2.0 * halfPeriod));
    if (cycles < 1 || cycles > 12) {
        return guess;
    }
    const QPointF lowLeft(mapped.constFirst().x(), offset - amplitude);
    const QPointF highRight(mapped.constLast().x(), offset + amplitude);
    guess.kind = ShapeKind::SINE;
    guess.cycles = cycles;
    guess.amplitude = amplitude;
    if (useX) {
        guess.box = QRectF(lowLeft, highRight).normalized();
    } else {
        // 换轴：t 是纵向、v 是横向，落回屏幕坐标要转回来。
        guess.box = QRectF(QPointF(lowLeft.y(), lowLeft.x()), QPointF(highRight.y(), highRight.x())).normalized();
    }
    return guess;
}

ShapeGuess GuessEllipse(const QVector<QPointF>& ring)
{
    ShapeGuess guess;
    if (ring.size() < 16) {
        return guess;
    }
    const QRectF box = BoxOf(ring);
    const qreal rx = box.width() / 2.0;
    const qreal ry = box.height() / 2.0;
    if (rx < 8.0 || ry < 8.0) {
        return guess;
    }
    const QPointF center = box.center();
    const qreal scale = qMin(rx, ry);
    qreal worst = 0.0;
    for (const QPointF& point : ring) {
        const qreal nx = (point.x() - center.x()) / rx;
        const qreal ny = (point.y() - center.y()) / ry;
        worst = qMax(worst, std::fabs(std::hypot(nx, ny) - 1.0) * scale);
    }
    if (worst > TOLERANCE_PX) {
        return guess;
    }
    guess.kind = ShapeKind::ELLIPSE;
    guess.box = box;
    return guess;
}


// 扇形：一条直径 + 一段过圆心的弧。最远点对正好是直径两端，把环按这两个点拆成两段：
// 一段贴着直径（弦），另一段贴着以中点为圆心的圆，且弧度要明显长于弦。
ShapeGuess GuessSector(const QVector<QPointF>& ring)
{
    ShapeGuess guess;
    QVector<QPointF> points = ring;
    if (points.size() >= 2 && QLineF(points.constFirst(), points.constLast()).length() <= 1.0) {
        points.removeLast();
    }
    if (points.size() < 16) {
        return guess;
    }
    int firstIndex = 0;
    int secondIndex = 0;
    qreal farthest = 0.0;
    for (int i = 0; i < points.size(); ++i) {
        for (int j = i + 1; j < points.size(); ++j) {
            const qreal distance = QLineF(points.at(i), points.at(j)).length();
            if (distance > farthest) {
                farthest = distance;
                firstIndex = i;
                secondIndex = j;
            }
        }
    }
    if (farthest < 16.0) {
        return guess;
    }
    const QPointF start = points.at(firstIndex);
    const QPointF end = points.at(secondIndex);

    QVector<QPointF> forward;
    QVector<QPointF> backward;
    for (int i = firstIndex; i <= secondIndex; ++i) {
        forward.append(points.at(i));
    }
    for (int i = secondIndex; i < points.size(); ++i) {
        backward.append(points.at(i));
    }
    for (int i = 0; i <= firstIndex; ++i) {
        backward.append(points.at(i));
    }
    auto straight = [&start, &end](const QVector<QPointF>& path) {
        for (const QPointF& point : path) {
            if (DistanceToSegment(point, start, end) > TOLERANCE_PX) {
                return false;
            }
        }
        return true;
    };
    const bool forwardStraight = straight(forward);
    const bool backwardStraight = straight(backward);
    if (forwardStraight == backwardStraight) {
        return guess; // 两段都直（退化）或两段都弯，都不是扇形
    }
    const QVector<QPointF>& arcPath = forwardStraight ? backward : forward;
    if (arcPath.size() < 6) {
        return guess;
    }
    const QPointF center = (start + end) / 2.0;
    const qreal radius = farthest / 2.0;
    qreal arcLength = 0.0;
    for (int i = 1; i < arcPath.size(); ++i) {
        arcLength += QLineF(arcPath.at(i - 1), arcPath.at(i)).length();
        if (std::fabs(QLineF(center, arcPath.at(i)).length() - radius) > TOLERANCE_PX) {
            return guess;
        }
    }
    if (arcLength < farthest * 1.15) {
        return guess; // 弧度不足以称为弧：更像弓形折线
    }
    const QPointF middle = arcPath.at(arcPath.size() / 2);
    const qreal cross =
        (middle.x() - center.x()) * (start.y() - center.y()) - (middle.y() - center.y()) * (start.x() - center.x());
    guess.kind = ShapeKind::SECTOR;
    guess.center = center;
    guess.radius = radius;
    guess.startAngle = qRadiansToDegrees(std::atan2(start.y() - center.y(), start.x() - center.x()));
    guess.sweep = cross >= 0.0 ? 180.0 : -180.0;
    guess.box = QRectF(center.x() - radius, center.y() - radius, 2.0 * radius, 2.0 * radius);
    return guess;
}

bool IsAxisAligned(qreal rotationDegrees)
{
    const qreal normalized = std::fmod(std::fabs(rotationDegrees), 90.0);
    return normalized <= ROTATION_TOLERANCE_DEG || normalized >= 90.0 - ROTATION_TOLERANCE_DEG;
}

ShapeGuess GuessQuad(const QVector<QPointF>& vertices)
{
    ShapeGuess guess;
    if (vertices.size() != 4) {
        return guess;
    }
    const QPointF& p0 = vertices.at(0);
    const QPointF& p1 = vertices.at(1);
    const QPointF& p2 = vertices.at(2);
    const QPointF& p3 = vertices.at(3);

    const bool parallel =
        CrossRatio(p0, p1, p3, p2) <= PARALLEL_TOLERANCE && CrossRatio(p1, p2, p0, p3) <= PARALLEL_TOLERANCE;
    const bool perpendicular = DotRatio(p0, p1, p1, p2) <= PARALLEL_TOLERANCE;

    if (parallel && perpendicular) {
        const qreal rotation = qRadiansToDegrees(std::atan2(p1.y() - p0.y(), p1.x() - p0.x()));
        guess.kind = ShapeKind::RECTANGLE;
        guess.box = BoxOf(vertices);
        guess.rotation = IsAxisAligned(rotation) ? 0.0 : rotation;
        return guess;
    }
    // 菱形也是平行四边形，先按「四边等长 + 对角线贴轴」认菱形，再退平行四边形。
    if (NearlyEqualEdges(vertices, 0.02)) {
        const qreal diagonal0 = qRadiansToDegrees(std::atan2(p2.y() - p0.y(), p2.x() - p0.x()));
        const qreal diagonal1 = qRadiansToDegrees(std::atan2(p3.y() - p1.y(), p3.x() - p1.x()));
        if (IsAxisAligned(diagonal0) && IsAxisAligned(diagonal1 - 90.0)) {
            guess.kind = ShapeKind::DIAMOND;
            guess.box = BoxOf(vertices);
            return guess;
        }
    }
    if (parallel) {
        const qreal rotation = qRadiansToDegrees(std::atan2(p1.y() - p0.y(), p1.x() - p0.x()));
        guess.kind = ShapeKind::PARALLELOGRAM;
        guess.box = BoxOf(vertices);
        guess.rotation = IsAxisAligned(rotation) ? 0.0 : rotation;
        return guess;
    }
    return guess;
}

ShapeGuess GuessPolygon(const QVector<QPointF>& ring)
{
    ShapeGuess guess;
    const QVector<QPointF> vertices = RingVertices(ring);
    if (vertices.size() == 3) {
        guess.kind = ShapeKind::TRIANGLE;
        guess.box = BoxOf(vertices);
        guess.vertices = 3;
        return guess;
    }
    if (vertices.size() == 4) {
        ShapeGuess quad = GuessQuad(vertices);
        quad.vertices = 4;
        return quad;
    }
    if (vertices.size() == 6 && NearlyEqualEdges(vertices, 0.03)) {
        const QPointF center =
            (vertices.at(0) + vertices.at(1) + vertices.at(2) + vertices.at(3) + vertices.at(4) + vertices.at(5)) / 6.0;
        qreal shortest = 1e9;
        qreal longest = 0.0;
        for (const QPointF& vertex : vertices) {
            const qreal radius = QLineF(center, vertex).length();
            shortest = qMin(shortest, radius);
            longest = qMax(longest, radius);
        }
        if (shortest > 4.0 && longest / shortest <= 1.03) {
            guess.kind = ShapeKind::HEXAGON;
            guess.box = BoxOf(vertices);
        }
    }
    guess.vertices = int(vertices.size());
    return guess;
}

} // namespace

ShapeGuess ClassifyLine(const QVector<QPointF>& points)
{
    ShapeGuess guess = GuessLine(points);
    if (guess.kind != ShapeKind::NONE) {
        return guess;
    }
    // 正弦排在圆弧前：正弦至少有两侧极值，半圆弧没有内部极值，两者不会互抢。
    guess = GuessSine(points);
    if (guess.kind != ShapeKind::NONE) {
        return guess;
    }
    return GuessArc(points);
}

ShapeGuess ClassifyFace(const QVector<QPointF>& ring)
{
    if (ring.size() < 4) {
        return ShapeGuess(); // 抽稀后不足 4 点，连三角形都构不成
    }
    if (QLineF(ring.constFirst(), ring.constLast()).length() > 4.0) {
        return ShapeGuess(); // 开口链不参与面族识别
    }
    ShapeGuess guess = GuessEllipse(ring);
    if (guess.kind != ShapeKind::NONE) {
        return guess;
    }
    guess = GuessSector(ring);
    if (guess.kind != ShapeKind::NONE) {
        return guess;
    }
    return GuessPolygon(ring);
}

} // namespace FunctionPlot
