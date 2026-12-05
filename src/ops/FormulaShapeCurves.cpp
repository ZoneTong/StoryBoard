#include "ops/FormulaShapeInternal.h"

#include <QVector>

// 曲线族的两种参数化识别：正弦（开口链）与扇形（闭合环）。
// 判据都建立在「整条链能被同一个解析式解释」上，残差超容差就不认。
namespace FunctionPlot {
namespace detail {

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

} // namespace detail
} // namespace FunctionPlot
