#include "ops/FormulaPlot.h"

#include "ops/FormulaPlotInternal.h"

#include <QLineF>
#include <QtGlobal>
#include <algorithm>
#include <cmath>

namespace FunctionPlot {
namespace {

// 闭合门槛：与画笔收笔同一口径，固定 6px 直线距离，不看描线宽度。
constexpr qreal CLOSE_GAP = 6.0;

struct Piece {
    QVector<QPointF> points;
    int segment = 0;
};

QPointF EvaluatePoint(const Branch& branch, double t, qreal unit, double clip, bool* ok)
{
    double a = 0.0;
    double b = t;
    switch (branch.form) {
    case Form::EXPLICIT_Y: {
        double value = 0.0;
        *ok = EvaluateProgram(branch.first, t, &value);
        a = t;
        b = value;
        break;
    }
    case Form::EXPLICIT_X: {
        double value = 0.0;
        *ok = EvaluateProgram(branch.first, t, &value);
        a = value;
        b = t;
        break;
    }
    case Form::PARAMETRIC:
        *ok = EvaluateProgram(branch.first, t, &a) && EvaluateProgram(branch.second, t, &b);
        break;
    case Form::POLAR: {
        double radius = 0.0;
        *ok = EvaluateProgram(branch.first, t, &radius);
        a = radius * std::cos(t);
        b = radius * std::sin(t);
        break;
    }
    }
    if (!*ok || !std::isfinite(a) || !std::isfinite(b) || std::fabs(a) > clip || std::fabs(b) > clip) {
        // 越界点必须报失败：只返回 (0,0) 而不清 ok，调用方会把它当成合法采样点收下。
        *ok = false;
        return QPointF();
    }
    // 逻辑坐标的 y 就是屏幕向下的 y：公式算出多少落多少，不取负、不二次翻转。
    return QPointF(a * unit, b * unit);
}

// 极点口径只在这里写一遍：什么算发散、什么时候断链、什么情况不许拼接。
// 采样断链与拼接守卫共用同一份判断，免得改了一轴忘了另一轴
// （x = tan(y) 曾因为只认 y 而连成一条横线横穿全图）。
// 阈值统一取 8 格：渐近线两侧的采样点会落在好几格之外，连续陡坡不会。
struct PoleRule {
    qreal limit = 0.0;

    bool Beyond(qreal value) const { return qAbs(value) > limit; }

    // 发散可能落在任一坐标轴上：x = tan(y) 炸的是 x，y = tan(x) 炸的是 y。
    bool Beyond(const QPointF& point) const { return Beyond(point.x()) || Beyond(point.y()); }

    // 相邻两点在任一轴上跳得比阈值还远：可能是极点，要中点复核。
    bool Jumped(const QPointF& lhs, const QPointF& rhs) const
    {
        return Beyond(lhs.x() - rhs.x()) || Beyond(lhs.y() - rhs.y());
    }

    // 中点复核：连续陡坡的中点只会落在两端之间；渐近线不是把中点甩到区间之外一大截，
    // 就是干脆越过裁剪上限（middleOk 直接失败）。两轴取更远的那个。
    bool IsPole(const QPointF& lhs, const QPointF& rhs, const QPointF& middle, bool middleOk) const
    {
        if (!middleOk) {
            return true;
        }
        const auto outsideOf = [](qreal value, qreal lo, qreal hi) {
            return value < lo ? lo - value : (value > hi ? value - hi : 0.0);
        };
        const qreal outsideX = outsideOf(middle.x(), qMin(lhs.x(), rhs.x()), qMax(lhs.x(), rhs.x()));
        const qreal outsideY = outsideOf(middle.y(), qMin(lhs.y(), rhs.y()), qMax(lhs.y(), rhs.y()));
        return qMax(outsideX, outsideY) > limit;
    }

    // 两端各自都远离原点（同一轴）：多半是隔着一个极点对望，连起来就是一根跨区直线。
    bool FarOnSameAxis(const QPointF& lhs, const QPointF& rhs) const
    {
        return (Beyond(lhs.x()) && Beyond(rhs.x())) || (Beyond(lhs.y()) && Beyond(rhs.y()));
    }
};

void SampleBranch(const Branch& branch, int index, const SampleOptions& options, QVector<Piece>* pieces)
{
    const double length = branch.upper - branch.lower;
    const double density = qBound(0.25, options.densityPerPixel, 4.0);
    int count = int(std::ceil(length * options.pixelsPerUnit * density));
    count = qBound(16, count, options.maxSamplesPerBranch);
    const double clip = options.maxSpanCells * 8.0; // 只砍奇点爆炸，振幅缩放交给后面统一处理

    Piece current;
    current.segment = index;
    const PoleRule pole{8.0 * options.pixelsPerUnit};
    QPointF previous;
    double previousT = 0.0;
    bool hasPrevious = false;
    bool skipSpike = false;
    const auto endPiece = [&]() {
        // 断在极点上的那一端留着个几格高的尖点，一并剪掉，免得包围盒还是被撑大。
        while (current.points.size() > 1 && pole.Beyond(current.points.constLast())) {
            current.points.removeLast();
        }
        if (current.points.size() >= 2) {
            pieces->append(current);
        }
        current.points.clear();
        hasPrevious = false;
        skipSpike = true;
    };
    for (int i = 0; i <= count; ++i) {
        const double t = branch.lower + length * double(i) / double(count);
        bool ok = false;
        const QPointF point = EvaluatePoint(branch, t, options.pixelsPerUnit, clip, &ok);
        if (!ok) {
            endPiece();
            continue;
        }
        if (hasPrevious && pole.Jumped(previous, point)) {
            bool middleOk = false;
            const QPointF middle = EvaluatePoint(branch, 0.5 * (previousT + t), options.pixelsPerUnit, clip, &middleOk);
            if (pole.IsPole(previous, point, middle, middleOk)) {
                if (current.points.size() > 1) {
                    current.points.removeLast();
                }
                endPiece();
                continue;
            }
        }
        if (skipSpike && pole.Beyond(point)) {
            continue;
        }
        skipSpike = false;
        current.points.append(point);
        previous = point;
        previousT = t;
        hasPrevious = true;
    }
    if (current.points.size() >= 2) {
        pieces->append(current);
    }
}

bool Near(const QPointF& lhs, const QPointF& rhs, qreal tolerance)
{
    return std::fabs(lhs.x() - rhs.x()) <= tolerance && std::fabs(lhs.y() - rhs.y()) <= tolerance;
}

QVector<QPointF> Reversed(const QVector<QPointF>& points)
{
    QVector<QPointF> out;
    out.reserve(points.size());
    for (int i = points.size() - 1; i >= 0; --i) {
        out.append(points.at(i));
    }
    return out;
}

void AppendTail(QVector<QPointF>* target, const QVector<QPointF>& tail)
{
    for (int i = 1; i < tail.size(); ++i) {
        target->append(tail.at(i));
    }
}

void PrependHead(QVector<QPointF>* target, const QVector<QPointF>& head)
{
    QVector<QPointF> merged;
    merged.reserve(target->size() + head.size());
    for (int i = 0; i < head.size() - 1; ++i) {
        merged.append(head.at(i));
    }
    merged += *target;
    *target = merged;
}

QVector<Chain> ChainPieces(const QVector<Piece>& pieces, const SampleOptions& options)
{
    const PoleRule pole{8.0 * options.pixelsPerUnit};
    const auto joins = [&pole, &options](const QPointF& lhs, const QPointF& rhs) {
        return Near(lhs, rhs, options.joinTolerance) && !pole.FarOnSameAxis(lhs, rhs);
    };
    QVector<bool> used(pieces.size(), false);
    QVector<Chain> chains;
    for (int i = 0; i < pieces.size(); ++i) {
        if (used.at(i)) {
            continue;
        }
        Chain chain;
        chain.points = pieces.at(i).points;
        chain.segments.append(pieces.at(i).segment);
        used[i] = true;

        bool extended = true;
        while (extended) {
            extended = false;
            for (int j = 0; j < pieces.size(); ++j) {
                if (used.at(j)) {
                    continue;
                }
                const QVector<QPointF>& candidate = pieces.at(j).points;
                if (joins(chain.points.constLast(), candidate.constFirst())) {
                    AppendTail(&chain.points, candidate);
                } else if (joins(chain.points.constLast(), candidate.constLast())) {
                    AppendTail(&chain.points, Reversed(candidate));
                } else if (joins(chain.points.constFirst(), candidate.constLast())) {
                    PrependHead(&chain.points, candidate);
                } else if (joins(chain.points.constFirst(), candidate.constFirst())) {
                    PrependHead(&chain.points, Reversed(candidate));
                } else {
                    continue;
                }
                chain.segments.append(pieces.at(j).segment);
                used[j] = true;
                extended = true;
                break;
            }
        }

        // 闭合判定与画笔完全同一口径：首尾直线距离 ≤ 6px，两处都不看笔宽。
        // 函数的端点误差来自区间本身（通常为 0），这个门槛只兜采样抖动，
        // 不能放宽——放得越宽，越容易把用户故意留的开口补成闭合面。
        if (chain.points.size() >= 8) {
            chain.closed = QLineF(chain.points.constFirst(), chain.points.constLast()).length() <= CLOSE_GAP;
        }
        chains.append(chain);
    }
    return chains;
}

qreal PerpendicularDistance(const QPointF& point, const QPointF& start, const QPointF& end)
{
    const qreal dx = end.x() - start.x();
    const qreal dy = end.y() - start.y();
    const qreal length = std::hypot(dx, dy);
    if (length < 1e-9) {
        return QLineF(point, start).length();
    }
    return std::fabs(dy * (point.x() - start.x()) - dx * (point.y() - start.y())) / length;
}

QVector<QPointF> DouglasPeucker(const QVector<QPointF>& points, qreal tolerance)
{
    if (points.size() < 3) {
        return points;
    }
    QVector<bool> keep(points.size(), false);
    keep[0] = true;
    keep[points.size() - 1] = true;
    QVector<QPair<int, int>> pending;
    pending.append({0, points.size() - 1});
    while (!pending.isEmpty()) {
        const QPair<int, int> span = pending.takeLast();
        qreal farthest = 0.0;
        int index = -1;
        for (int i = span.first + 1; i < span.second; ++i) {
            const qreal distance = PerpendicularDistance(points.at(i), points.at(span.first), points.at(span.second));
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
    QVector<QPointF> out;
    out.reserve(points.size());
    for (int i = 0; i < points.size(); ++i) {
        if (keep.at(i)) {
            out.append(points.at(i));
        }
    }
    return out;
}

QVector<QPointF> Simplify(const QVector<QPointF>& points, qreal tolerance, int maxNodes)
{
    qreal current = tolerance;
    QVector<QPointF> out = DouglasPeucker(points, current);
    for (int attempt = 0; attempt < 6 && out.size() > maxNodes; ++attempt) {
        current *= 2.0;
        out = DouglasPeucker(points, current);
    }
    if (out.size() > maxNodes) {
        const int stride = int(std::ceil(double(out.size()) / double(maxNodes)));
        QVector<QPointF> decimated;
        for (int i = 0; i < out.size(); i += stride) {
            decimated.append(out.at(i));
        }
        if (decimated.constLast() != out.constLast()) {
            decimated.append(out.constLast());
        }
        out = decimated;
    }
    return out;
}

void ScaleChains(QVector<Chain>* chains, qreal factor)
{
    for (Chain& chain : *chains) {
        for (QPointF& point : chain.points) {
            point *= factor;
        }
    }
}

QRectF BoundsOf(const QVector<Chain>& chains)
{
    QRectF bounds;
    bool first = true;
    for (const Chain& chain : chains) {
        for (const QPointF& point : chain.points) {
            if (first) {
                bounds = QRectF(point, QSizeF(0.0, 0.0));
                first = false;
            } else {
                bounds.setLeft(qMin(bounds.left(), point.x()));
                bounds.setTop(qMin(bounds.top(), point.y()));
                bounds.setRight(qMax(bounds.right(), point.x()));
                bounds.setBottom(qMax(bounds.bottom(), point.y()));
            }
        }
    }
    return bounds;
}

} // namespace

Result Sample(const QString& text, const SampleOptions& options)
{
    Result result;
    QVector<Branch> branches;
    if (!ParseDocument(text, options, &branches, &result.canonical, &result.issue)) {
        return result;
    }
    result.segmentCount = branches.size();

    QVector<Piece> pieces;
    for (int i = 0; i < branches.size(); ++i) {
        SampleBranch(branches.at(i), i, options, &pieces);
    }
    if (pieces.isEmpty()) {
        // 解析已经过了，这里是「合法但画不出来」：值越界或被奇点全剪掉。
        result.issue.code = ErrorCode::NOTHING_TO_DRAW;
        return result;
    }
    result.anyValid = true;
    result.chains = ChainPieces(pieces, options);

    QRectF bounds = BoundsOf(result.chains);
    const qreal limit = options.maxSpanCells * options.pixelsPerUnit;
    const qreal widest = qMax(bounds.width(), bounds.height());
    if (widest > limit && widest > 0.0) {
        result.scale = limit / widest;
        result.scaled = true;
        ScaleChains(&result.chains, result.scale);
    }

    for (Chain& chain : result.chains) {
        chain.points = Simplify(chain.points, options.simplifyTolerance, options.maxNodesPerChain);
    }
    result.bounds = BoundsOf(result.chains);
    result.ok = !result.chains.isEmpty();
    return result;
}

} // namespace FunctionPlot
