#include "ops/LineSplitPieces.h"

#include "items/CanvasItem.h"
#include "items/geometry/CurveGeometry.h"
#include "items/lines/CurveItem.h"
#include "items/lines/LineAbstractItem.h"
#include "items/lines/StraightLineItem.h"

#include <QLineF>
#include <QPainterPath>
#include <algorithm>
#include <cmath>

namespace {

// 小于这个长度（场景 px）的残段不值得单独成图元，按这条交点无效处理。
constexpr qreal MIN_PIECE_LENGTH = 0.5;

// 平行判定的叉积阈值：两条近乎共线的线段没有明确交点，重叠段不当作切断。
constexpr qreal PARALLEL_EPSILON = 1e-9;

// 线段 a→b 与 c→d 求交，交点参数写在 t（落在 a→b 上）。平行 / 不跨越返回 false。
bool SegmentCrossing(const QPointF& a, const QPointF& b, const QPointF& c, const QPointF& d, qreal* t)
{
    const QPointF r = b - a;
    const QPointF s = d - c;
    const qreal denominator = r.x() * s.y() - r.y() * s.x();
    if (qAbs(denominator) < PARALLEL_EPSILON) {
        return false;
    }
    const QPointF offset = c - a;
    const qreal subjectT = (offset.x() * s.y() - offset.y() * s.x()) / denominator;
    const qreal knifeT = (offset.x() * r.y() - offset.y() * r.x()) / denominator;
    if (subjectT < 0.0 || subjectT > 1.0 || knifeT < 0.0 || knifeT > 1.0) {
        return false;
    }
    *t = subjectT;
    return true;
}

qreal PolylineLength(const QVector<QPointF>& points)
{
    qreal total = 0.0;
    for (int i = 1; i < points.size(); ++i) {
        total += QLineF(points.at(i - 1), points.at(i)).length();
    }
    return total;
}

} // namespace

namespace LineSplitPieces {

QVector<QPointF> ScenePolyline(const LineAbstractItem* line)
{
    if (!line) {
        return {};
    }
    const QPainterPath centerline = line->SceneCenterline();
    if (centerline.isEmpty()) {
        return {};
    }
    return CurveGeometry::Flatten(centerline);
}

QList<QVector<QPointF>> Cut(const QVector<QPointF>& subject, const QVector<QPointF>& knife)
{
    QList<QVector<QPointF>> pieces;
    if (subject.size() < 2 || knife.size() < 2) {
        return pieces;
    }
    // 逐段收集交点参数：同一处被多段刀线穿到时只算一次，否则会切出零长残段。
    QVector<QList<qreal>> cuts(subject.size() - 1);
    for (int i = 0; i + 1 < subject.size(); ++i) {
        QList<qreal>& segmentCuts = cuts[i];
        for (int k = 0; k + 1 < knife.size(); ++k) {
            qreal t = 0.0;
            if (SegmentCrossing(subject.at(i), subject.at(i + 1), knife.at(k), knife.at(k + 1), &t)) {
                segmentCuts.append(t);
            }
        }
        std::sort(segmentCuts.begin(), segmentCuts.end());
        segmentCuts.erase(std::unique(segmentCuts.begin(), segmentCuts.end(),
                                      [](qreal left, qreal right) { return qAbs(left - right) < 1e-6; }),
                          segmentCuts.end());
    }

    QVector<QPointF> current{subject.constFirst()};
    for (int i = 0; i + 1 < subject.size(); ++i) {
        const QPointF start = subject.at(i);
        const QPointF end = subject.at(i + 1);
        for (qreal t : cuts.at(i)) {
            const QPointF point = start + (end - start) * t;
            if (QLineF(current.constLast(), point).length() < MIN_PIECE_LENGTH) {
                continue; // 交点贴在段的端头，不在这里断开
            }
            current.append(point);
            pieces.append(current);
            current = QVector<QPointF>{point};
        }
        current.append(end);
    }
    if (current.size() >= 2) {
        pieces.append(current);
    }
    if (pieces.size() <= 1) {
        return pieces;
    }
    // 过短的残段（刀线擦过端点附近的拐角）直接丢掉；丢完不足两段就当作没切断。
    QList<QVector<QPointF>> kept;
    for (const QVector<QPointF>& piece : pieces) {
        if (PolylineLength(piece) >= MIN_PIECE_LENGTH) {
            kept.append(piece);
        }
    }
    return kept.size() >= 2 ? kept : QList<QVector<QPointF>>();
}

CanvasItem* MakePiece(CanvasItem* source, const QVector<QPointF>& points, bool withStartArrow, bool withEndArrow)
{
    auto* line = dynamic_cast<LineAbstractItem*>(source);
    if (!line || points.size() < 2) {
        return nullptr;
    }
    LineAbstractItem* piece = nullptr;
    if (dynamic_cast<StraightLineItem*>(source)) {
        // 直线（含转折走线的箭头）仍产出直线：段内拐点交给同一条走线重建，
        // 否则带转折的箭头被切成曲线，端点绑定与转直角的手柄就丢了。
        auto* straight = new StraightLineItem();
        straight->ApplyRouteGeometry(points);
        straight->SetStrokeColor(line->StrokeColor());
        straight->SetStrokeWidth(line->StrokeWidth());
        piece = straight;
    } else {
        auto* curve = new CurveItem();
        curve->SetStrokePoints(points, line->StrokeColor(), line->StrokeWidth(), 0.0, true);
        piece = curve;
    }
    piece->SetStrokePattern(line->strokePattern());
    piece->SetArrowStyles(withStartArrow ? line->StartArrow() : ArrowStyle::NONE,
                          withEndArrow ? line->EndArrow() : ArrowStyle::NONE);
    return piece;
}

} // namespace LineSplitPieces
