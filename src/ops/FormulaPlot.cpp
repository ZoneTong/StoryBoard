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

void SampleBranch(const Branch& branch, int index, const SampleOptions& options, QVector<Piece>* pieces)
{
    const double length = branch.upper - branch.lower;
    const double density = qBound(0.25, options.densityPerPixel, 4.0);
    int count = int(std::ceil(length * options.pixelsPerUnit * density));
    count = qBound(16, count, options.maxSamplesPerBranch);
    const double clip = options.maxSpanCells * 8.0; // 只砍奇点爆炸，振幅缩放交给后面统一处理

    Piece current;
    current.segment = index;
    // 渐近线两侧会采到一大一小、也可能同号的两个超大值：相邻两点跨过 8 格就复核中点，
    // 中点的值比两端更远离 0 说明中间真的有个极点（连续陡坡的中点只会落在两端之间）。
    // 漏判会让一根竖线把包围盒撑爆，整条曲线被等比缩到看不见。
    const qreal poleLimit = 8.0 * options.pixelsPerUnit;
    // 发散可能落在任一坐标轴上：x = tan(y) 炸的是 x，y = tan(x) 炸的是 y，判定必须两轴一起看。
    const auto beyondPole = [poleLimit](const QPointF& point) {
        return qAbs(point.x()) > poleLimit || qAbs(point.y()) > poleLimit;
    };
    QPointF previous;
    double previousT = 0.0;
    bool hasPrevious = false;
    bool skipSpike = false;
    const auto endPiece = [&]() {
        // 断在极点上的那一端留着个几格高的尖点，一并剪掉，免得包围盒还是被撑大。
        while (current.points.size() > 1 && beyondPole(current.points.constLast())) {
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
        if (hasPrevious && (qAbs(point.x() - previous.x()) > poleLimit || qAbs(point.y() - previous.y()) > poleLimit)) {
            bool middleOk = false;
            const QPointF middle = EvaluatePoint(branch, 0.5 * (previousT + t), options.pixelsPerUnit, clip, &middleOk);
            // 连续陡坡的中点只会落在两端之间；渐近线不是把中点甩到区间之外一大截，
            // 就是干脆越过裁剪上限（middleOk 直接失败），两种都当极点断链。两轴取更远的那个。
            const qreal loX = qMin(previous.x(), point.x());
            const qreal hiX = qMax(previous.x(), point.x());
            const qreal loY = qMin(previous.y(), point.y());
            const qreal hiY = qMax(previous.y(), point.y());
            const auto outsideOf = [](qreal value, qreal lo, qreal hi) {
                return value < lo ? lo - value : (value > hi ? value - hi : 0.0);
            };
            const qreal outside = qMax(outsideOf(middle.x(), loX, hiX), outsideOf(middle.y(), loY, hiY));
            if (!middleOk || outside > poleLimit) {
                if (current.points.size() > 1) {
                    current.points.removeLast();
                }
                endPiece();
                continue;
            }
        }
        if (skipSpike && beyondPole(point)) {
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
    // 两端都在 8 格以外的"邻近"多半是隔着一个极点对望，连起来就是一根跨区直线。
    // 两轴都要看：x 向奇点隔开的两片在 y 上可能贴得很近。
    const qreal poleLimit = 8.0 * options.pixelsPerUnit;
    const auto farOnSameAxis = [poleLimit](const QPointF& lhs, const QPointF& rhs) {
        return (qAbs(lhs.x()) > poleLimit && qAbs(rhs.x()) > poleLimit) ||
               (qAbs(lhs.y()) > poleLimit && qAbs(rhs.y()) > poleLimit);
    };
    const auto joins = [poleLimit, &options, &farOnSameAxis](const QPointF& lhs, const QPointF& rhs) {
        return Near(lhs, rhs, options.joinTolerance) && !farOnSameAxis(lhs, rhs);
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
        result.issue.code = ErrorCode::EXPRESSION;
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
