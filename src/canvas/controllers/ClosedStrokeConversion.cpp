#include "canvas/controllers/ClosedStrokeConversion.h"

#include "items/lines/CurveItem.h"
#include "items/polygon/PolygonItem.h"
#include "ops/PathRegions.h"

#include <QLineF>
#include <QList>
#include <QPolygonF>
#include <QTransform>
#include <QtMath>

namespace {

// 首尾间距：口径是"端点靠拢才算收上"。缺口肉眼可见的笔画不靠这个门槛兜底，
// 而是靠下面的回穿判定接住，所以这里只留一个尽量小的容差。
constexpr qreal MIN_GAP = 6.0;
constexpr qreal GAP_WIDTH_FACTOR = 1.5;
// 小于一个笔宽见方的面积只是笔尖抖动，不生成多边形。
constexpr qreal MIN_AREA_BASE = 9.0;
// 外接框任一边小于图元最小尺寸（8px）时，缩放与顶点拖动都没有可操作空间。
constexpr qreal MIN_SIDE = 8.0;
// 轮廓元素上限：超过这个量级说明笔迹本身已经异常，直接回退，避免拆块卡住界面。
constexpr int MAX_ELEMENTS = 4000;
// 单块轮廓的顶点上限：超出后按等间隔抽稀，保证命中判定与布尔运算不会被上万个点拖慢。
constexpr int MAX_RING_VERTICES = 512;

// 首尾点距：路径元素的首点与末点就是笔迹的起止点。
bool EndPointGap(const QPainterPath& path, qreal* gap)
{
    const int count = path.elementCount();
    if (count < 2) {
        return false;
    }
    const QPointF first = path.elementAt(0);
    const QPointF last = path.elementAt(count - 1);
    *gap = QLineF(first, last).length();
    return true;
}

// 线段相交判定：只认两段都落在彼此范围内的情况，端点接触也算。
bool SegmentHit(const QPointF& firstFrom, const QPointF& firstTo, const QPointF& secondFrom, const QPointF& secondTo,
                QPointF* hit)
{
    QLineF first(firstFrom, firstTo);
    QLineF second(secondFrom, secondTo);
    QPointF point;
    if (first.intersects(second, &point) != QLineF::BoundedIntersection) {
        return false;
    }
    *hit = point;
    return true;
}

// 收笔回头穿过之前轨迹也算闭合：只看末段，交点为闭合点，之后的尾巴丢掉。
// 窗口取后四分之一：画过去再绕回来时尾巴可能很长，只盯最后三段会漏掉交点。
// 只查末段回头，是为了接住手绘常见的画过头，而不是把中途自交的笔迹也当闭合。
bool TailCrossing(const QPainterPath& path, QPolygonF* ring, int* tailIndex, QPointF* hit)
{
    const QList<QPolygonF> rings = path.toSubpathPolygons();
    if (rings.isEmpty()) {
        return false;
    }
    const QPolygonF* longest = &rings.constFirst();
    for (const QPolygonF& candidate : rings) {
        if (candidate.size() > longest->size()) {
            longest = &candidate;
        }
    }
    const int count = longest->size();
    if (count < 4) {
        return false;
    }
    const int firstTail = qMax(1, count / 4);
    for (int i = count - 2; i >= firstTail; --i) {
        for (int j = 0; j <= i - 2; ++j) {
            if (SegmentHit(longest->at(i), longest->at(i + 1), longest->at(j), longest->at(j + 1), hit)) {
                *ring = *longest;
                *tailIndex = i;
                return true;
            }
        }
    }
    return false;
}

// 用交点把笔迹截断成闭合环：起点走到交点，再闭合回起点。
QPainterPath ClosedAtCrossing(const QPolygonF& ring, int tailIndex, const QPointF& hit)
{
    QPainterPath closed;
    closed.setFillRule(Qt::OddEvenFill);
    closed.moveTo(ring.at(0));
    for (int i = 1; i <= tailIndex; ++i) {
        closed.lineTo(ring.at(i));
    }
    closed.lineTo(hit);
    closed.closeSubpath();
    return closed;
}

// 重建纯折线填充路径：simplified() 的结果按子路径拍平成多边形，并显式闭合，
// 保证 PolygonItem 的偶奇填充与描边都能用同一条路径。
QPainterPath PolylineFill(const QPainterPath& path, int* elements)
{
    QPainterPath poly;
    poly.setFillRule(Qt::OddEvenFill);
    int count = 0;
    for (const QPolygonF& ring : path.toSubpathPolygons()) {
        if (ring.size() < 3) {
            continue;
        }
        poly.addPolygon(ring);
        poly.closeSubpath();
        count += ring.size();
    }
    if (elements) {
        *elements = count;
    }
    return poly;
}

// 顶点过多时按等间隔抽稀：每环保留不超过 maxVertices 个点，孔洞与外环各自独立。
QPainterPath DecimateRings(const QPainterPath& path, int maxVertices, int* vertices)
{
    QPainterPath result;
    result.setFillRule(Qt::OddEvenFill);
    int total = 0;
    for (const QPolygonF& ring : path.toSubpathPolygons()) {
        if (ring.size() < 3) {
            continue;
        }
        const int stride = qMax(1, (ring.size() + maxVertices - 1) / maxVertices);
        QPolygonF decimated;
        for (int i = 0; i < ring.size(); i += stride) {
            decimated.append(ring.at(i));
        }
        if (decimated.size() < 3) {
            decimated = ring;
        }
        result.addPolygon(decimated);
        result.closeSubpath();
        total += decimated.size();
    }
    if (vertices) {
        *vertices = total;
    }
    return result;
}

// 取面积最大的一块连通区域；角点接触不算连通（由 PathRegions 保证）。
QPainterPath LargestPart(const QList<QPainterPath>& parts, qreal* area)
{
    QPainterPath best;
    qreal bestArea = -1.0;
    for (const QPainterPath& part : parts) {
        const qreal partArea = PathRegions::Area(part);
        if (partArea > bestArea) {
            bestArea = partArea;
            best = part;
        }
    }
    if (area) {
        *area = bestArea;
    }
    return best;
}

// 只留轮廓：多边形只拿围出面积的那一圈外环，笔迹自交、回头或毛刺留下的内圈
// 属于非轮廓部分，既不扣洞也不再多画一道描线。
QPainterPath OuterRingOnly(const QPainterPath& part, qreal* area)
{
    QPolygonF best;
    qreal bestArea = -1.0;
    // 圈内再画一圈时孔洞会被内联进同一个多边形，先按填充多边形拆环再逐圈取面积最大的那一圈。
    for (const QPolygonF& polygon : part.toFillPolygons()) {
        for (const QPolygonF& ring : PathRegions::SplitRingLoops(polygon)) {
            if (ring.size() < 3) {
                continue;
            }
            QPainterPath candidate;
            candidate.setFillRule(Qt::OddEvenFill);
            candidate.addPolygon(ring);
            candidate.closeSubpath();
            const qreal ringArea = qAbs(PathRegions::Area(candidate));
            if (ringArea > bestArea) {
                bestArea = ringArea;
                best = ring;
            }
        }
    }
    QPainterPath outline;
    outline.setFillRule(Qt::OddEvenFill);
    if (!best.isEmpty()) {
        outline.addPolygon(best);
        outline.closeSubpath();
    }
    if (area) {
        *area = bestArea < 0.0 ? 0.0 : bestArea;
    }
    return outline;
}

} // namespace

ClosedStroke::Result ClosedStroke::Convert(const CurveItem& stroke, const Style& style)
{
    Result result;
    result.gapLimit = qMax(MIN_GAP, GAP_WIDTH_FACTOR * stroke.StrokeWidth());
    result.minArea = qMax(MIN_AREA_BASE, style.strokeWidth * style.strokeWidth);

    const QPainterPath centerline = stroke.SceneCenterline();
    if (centerline.isEmpty() || !EndPointGap(centerline, &result.gap)) {
        result.reason = QStringLiteral("degeneratePath");
        return result;
    }
    result.length = centerline.length();

    // 两种闭合口径：首尾靠拢，或收笔回头穿过之前的轨迹（画过头）。
    QPainterPath closed;
    if (result.gap <= result.gapLimit) {
        closed = centerline;
        closed.closeSubpath();
    } else {
        QPolygonF ring;
        int tailIndex = -1;
        QPointF hit;
        if (!TailCrossing(centerline, &ring, &tailIndex, &hit)) {
            result.reason = QStringLiteral("notClosed");
            return result;
        }
        result.crossed = true;
        closed = ClosedAtCrossing(ring, tailIndex, hit);
    }

    // 闭合后先合并自交、把曲线拍平，再按子路径重建纯折线：后面拆块与取面积都只认折线。
    const QPainterPath simplified = closed.simplified();
    if (simplified.isEmpty() || simplified.elementCount() < 3) {
        result.reason = QStringLiteral("degeneratePath");
        return result;
    }
    if (simplified.elementCount() > MAX_ELEMENTS) {
        result.reason = QStringLiteral("tooManyElements");
        return result;
    }

    int elements = 0;
    const QPainterPath fill = PolylineFill(simplified, &elements);
    result.elements = elements;
    if (fill.isEmpty()) {
        result.reason = QStringLiteral("degeneratePath");
        return result;
    }

    const QList<QPainterPath> parts = PathRegions::SplitDisjoint(fill);
    result.parts = parts.size();
    if (parts.isEmpty()) {
        result.reason = QStringLiteral("emptyRegion");
        return result;
    }

    const QPainterPath part = LargestPart(parts, nullptr);
    const QPainterPath largest = OuterRingOnly(part, &result.area);
    if (largest.isEmpty() || result.area <= 0.0) {
        result.reason = QStringLiteral("emptyRegion");
        return result;
    }
    if (result.area < result.minArea) {
        result.reason = QStringLiteral("tinyArea");
        return result;
    }

    int vertices = 0;
    const QPainterPath outline = DecimateRings(largest, MAX_RING_VERTICES, &vertices);
    if (outline.isEmpty() || vertices < 3) {
        result.reason = QStringLiteral("degeneratePath");
        return result;
    }
    result.vertices = vertices;
    result.rings = outline.toSubpathPolygons().size();
    result.bounds = outline.boundingRect();
    if (result.bounds.width() < MIN_SIDE || result.bounds.height() < MIN_SIDE) {
        result.reason = QStringLiteral("boundsTooSmall");
        return result;
    }

    PolygonItem::Layer layer;
    layer.path = outline;
    layer.fill = style.fillColor.isValid() ? style.fillColor : style.strokeColor;
    layer.stroke = style.strokeColor;
    layer.strokeWidth = qMax<qreal>(0.5, style.strokeWidth);
    layer.filled = true;
    layer.role = PolygonItem::LayerRole::FILLED_AREA;
    // 一个多边形一层：路径里只有外轮廓，偶奇填充与描线都只作用于这一圈。
    result.item = new PolygonItem({layer}, style.fillStyle, style.strokeStyle);
    result.reason = QStringLiteral("ok");
    return result;
}

QString ClosedStroke::Describe(const Result& result)
{
    const QRectF& bounds = result.bounds;
    return QStringLiteral("reason=%1 gap=%2/%3 elements=%4 len=%5 area=%6/%7 parts=%8 rings=%9 vertices=%10 "
                          "bounds=%11,%12 %13x%14 converted=%15 crossed=%16")
        .arg(result.reason)
        .arg(result.gap, 0, 'f', 1)
        .arg(result.gapLimit, 0, 'f', 1)
        .arg(result.elements)
        .arg(result.length, 0, 'f', 1)
        .arg(result.area, 0, 'f', 1)
        .arg(result.minArea, 0, 'f', 1)
        .arg(result.parts)
        .arg(result.rings)
        .arg(result.vertices)
        .arg(bounds.x(), 0, 'f', 1)
        .arg(bounds.y(), 0, 'f', 1)
        .arg(bounds.width(), 0, 'f', 1)
        .arg(bounds.height(), 0, 'f', 1)
        .arg(result.item ? QStringLiteral("true") : QStringLiteral("false"))
        .arg(result.crossed ? QStringLiteral("true") : QStringLiteral("false"));
}
