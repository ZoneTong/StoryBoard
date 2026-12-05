#include "ops/FormulaPlot.h"

#include "ops/FormulaPlotInternal.h"

#include <QLineF>
#include <QtGlobal>
#include <algorithm>
#include <cmath>

namespace FunctionPlot {
namespace {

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
    for (int i = 0; i <= count; ++i) {
        const double t = branch.lower + length * double(i) / double(count);
        bool ok = false;
        const QPointF point = EvaluatePoint(branch, t, options.pixelsPerUnit, clip, &ok);
        if (!ok) {
            if (current.points.size() >= 2) {
                pieces->append(current);
            }
            current.points.clear();
            continue;
        }
        current.points.append(point);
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
                if (Near(chain.points.constLast(), candidate.constFirst(), options.joinTolerance)) {
                    AppendTail(&chain.points, candidate);
                } else if (Near(chain.points.constLast(), candidate.constLast(), options.joinTolerance)) {
                    AppendTail(&chain.points, Reversed(candidate));
                } else if (Near(chain.points.constFirst(), candidate.constLast(), options.joinTolerance)) {
                    PrependHead(&chain.points, candidate);
                } else if (Near(chain.points.constFirst(), candidate.constFirst(), options.joinTolerance)) {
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

        // 闭合判定与画笔同一口径：两个轴分别落在 0.25 格（16px）以内才算闭合，
        // 不能只看直线距离——长边错位一点、短边刚好靠上时，单距离会误判成闭合。
        if (chain.points.size() >= 8) {
            const QPointF gap = chain.points.constFirst() - chain.points.constLast();
            const qreal limit = options.joinTolerance;
            chain.closed = qAbs(gap.x()) <= limit && qAbs(gap.y()) <= limit;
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
