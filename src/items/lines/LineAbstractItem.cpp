#include "items/lines/LineAbstractItem.h"

#include "items/CanvasItemVisitor.h"
#include "items/geometry/StrokeGeometry.h"
#include "items/geometry/StrokeSmoothing.h"
#include "scene/CanvasScene.h"

#include <QJsonArray>
#include <QJsonObject>
#include <QLineF>
#include <QPainter>
#include <QPainterPathStroker>
#include <QTransform>
#include <QtMath>

LineAbstractItem::LineAbstractItem(QGraphicsItem* parent) : CanvasItem(parent)
{
    setZValue(0.0);
}

void LineAbstractItem::Accept(CanvasItemVisitor& visitor)
{
    visitor.VisitLine(*this);
}

bool LineAbstractItem::GeometryState::operator==(const GeometryState& other) const
{
    if (hasDot != other.hasDot || segments.size() != other.segments.size() ||
        !StrokeSmoothing::SamePoint(dotCenter, other.dotCenter)) {
        return false;
    }
    for (int i = 0; i < segments.size(); ++i) {
        if (segments.at(i) != other.segments.at(i)) {
            return false;
        }
    }
    return qAbs(pos.x() - other.pos.x()) < StrokeSmoothing::STATE_EPSILON &&
           qAbs(pos.y() - other.pos.y()) < StrokeSmoothing::STATE_EPSILON &&
           qAbs(contentSize.width() - other.contentSize.width()) < StrokeSmoothing::STATE_EPSILON &&
           qAbs(contentSize.height() - other.contentSize.height()) < StrokeSmoothing::STATE_EPSILON &&
           qAbs(baseSize.width() - other.baseSize.width()) < StrokeSmoothing::STATE_EPSILON &&
           qAbs(baseSize.height() - other.baseSize.height()) < StrokeSmoothing::STATE_EPSILON;
}

ItemPropertySet LineAbstractItem::Properties() const
{
    // 描线三件套对五个形态统一生效；箭头 / 角度 / 波形参数由各自的子型追加。
    return CanvasItem::Properties().United(
        ItemPropertySet{ItemProperty::STROKE_STYLE, ItemProperty::STROKE_COLOR, ItemProperty::STROKE_WIDTH});
}

QVariant LineAbstractItem::PropertyValue(ItemProperty property) const
{
    switch (property) {
    case ItemProperty::STROKE_STYLE:
        return static_cast<int>(StrokeStyle());
    case ItemProperty::STROKE_COLOR:
        return m_strokeColor;
    case ItemProperty::STROKE_WIDTH:
        return m_strokeWidth;
    default:
        return CanvasItem::PropertyValue(property);
    }
}

void LineAbstractItem::SetPropertyValue(ItemProperty property, const QVariant& value)
{
    switch (property) {
    case ItemProperty::STROKE_STYLE:
        SetStrokePattern(static_cast<Qt::PenStyle>(value.toInt()));
        break;
    case ItemProperty::STROKE_COLOR:
        SetStrokeColor(value.value<QColor>());
        break;
    case ItemProperty::STROKE_WIDTH:
        SetStrokeWidth(value.toDouble());
        break;
    default:
        CanvasItem::SetPropertyValue(property, value);
        break;
    }
}

QColor LineAbstractItem::StrokeColorOrDefault(const QColor& color) const
{
    return color.isValid() ? color : QColor(30, 41, 59);
}

void LineAbstractItem::SetStrokeColor(const QColor& color)
{
    StrokeAttributes::SetStrokeColor(color);
}

void LineAbstractItem::SetStrokeWidth(qreal width)
{
    const qreal resolved = qBound<qreal>(0.5, width, 48.0);
    if (qFuzzyCompare(m_strokeWidth + 1.0, resolved + 1.0)) {
        return;
    }
    m_strokeWidth = resolved;
    m_strokePadding = m_strokeWidth / 2.0 + 2.0;
    RebuildPath();
    prepareGeometryChange();
    update();
}

void LineAbstractItem::SetStrokePattern(Qt::PenStyle style)
{
    StrokeAttributes::SetStrokePattern(style);
}

void LineAbstractItem::SetArrowStyles(ArrowStyle start, ArrowStyle end)
{
    if (m_startArrow == start && m_endArrow == end) {
        return;
    }
    m_startArrow = start;
    m_endArrow = end;
    update();
}

void LineAbstractItem::SetStrokePoints(const QVector<QPointF>& scenePoints, const QColor& color, qreal width,
                                       qreal tolerance, bool polyline)
{
    m_strokeColor = StrokeColorOrDefault(color);
    m_strokeWidth = qMax<qreal>(0.5, width);
    m_strokePadding = m_strokeWidth / 2.0 + 2.0;
    m_polyline = polyline;
    m_segments.clear();

    if (scenePoints.isEmpty()) {
        m_path = QPainterPath();
        update();
        return;
    }

    const QPointF origin = scenePoints.constFirst();
    setPos(origin);
    QVector<QPointF> local;
    local.reserve(scenePoints.size());
    for (const QPointF& point : scenePoints) {
        local.append(point - origin);
    }

    m_segments = CurveGeometry::FitSegments(local, tolerance, polyline);
    NormalizeGeometry();
    RebuildPath();
    update();
}

QVector<QPointF> LineAbstractItem::StrokePoints() const
{
    return CurveGeometry::Knots(m_segments);
}

bool LineAbstractItem::MoveEndpoint(bool start, const QPointF& scenePoint)
{
    if (m_segments.isEmpty()) {
        return false;
    }
    CurveSegment& segment = start ? m_segments.first() : m_segments.last();
    // 控制柄落在弦上的段是纯直线（直线图元每段都是三等分弦）：端点移动后要按新弦重排
    // 控制柄，否则只挪一端的控制柄会把直线掰弯，箭头尖端也会偏离笔迹方向。
    const QPointF chord = segment.p1 - segment.p0;
    const qreal chordLength = qSqrt(chord.x() * chord.x() + chord.y() * chord.y());
    bool straight = chordLength > 0.0;
    if (straight) {
        auto offChord = [&](const QPointF& point) {
            return qAbs((point.x() - segment.p0.x()) * chord.y() - (point.y() - segment.p0.y()) * chord.x()) /
                   chordLength;
        };
        straight = offChord(segment.c1) <= 1e-3 && offChord(segment.c2) <= 1e-3;
    }
    // 场景 → 内容坐标（mapFromScene 已含旋转与图层缩放），再换回基坐标：
    // 1) 先剥掉镜像（自反变换），否则翻转过的图元拖左会跑到右边；
    // 2) 再按 content/base 的缩放倒推，否则改过尺寸的图元会跳：NormalizeGeometry
    //    会把 baseSize 重置成新包围盒、ContentSize=baseSize，缩放比突然变 1，
    //    拖拽第一帧的落点就与指针错开。
    QPointF local = mapFromScene(scenePoint);
    if (FlipX() || FlipY()) {
        local = MirrorTransform().map(local);
    }
    const QSizeF content = ContentSize();
    if (!m_baseSize.isEmpty() && content.width() > 0.0 && content.height() > 0.0) {
        local.setX(local.x() * m_baseSize.width() / content.width());
        local.setY(local.y() * m_baseSize.height() / content.height());
    }
    if (start) {
        const QPointF delta = local - segment.p0;
        segment.p0 = local;
        segment.c1 += delta;
    } else {
        const QPointF delta = local - segment.p1;
        segment.p1 = local;
        segment.c2 += delta;
    }
    if (straight) {
        const QPointF newChord = segment.p1 - segment.p0;
        segment.c1 = segment.p0 + newChord / 3.0;
        segment.c2 = segment.p0 + newChord * (2.0 / 3.0);
    }
    NormalizeGeometry();
    RebuildPath();
    update();
    return true;
}

bool LineAbstractItem::DragEndpointWithBinding(bool start, const QPointF& scenePoint)
{
    if (!MoveEndpoint(start, scenePoint)) {
        return false;
    }
    CanvasScene* canvas = canvasScene();
    if (!canvas) {
        return true;
    }
    // Excalidraw 口径：端点落进图形或贴边 12px 内就吸附到边缘并写入绑定，拖离则清空。
    CanvasItem* target = canvas->BindableShapeAt(scenePoint, 12.0);
    canvas->SetBindingHighlight(target);
    QJsonObject binding;
    if (target) {
        // 以这一端自己的落点找边：吸到离拖动位置最近的真实轮廓点（矩形角、椭圆弧、
        // 多边形边都能吸），不沿用另一端方向，否则拖到右下角时会被拉去另一端朝向的那条边。
        const QPointF attached = CanvasScene::AttachmentPoint(target, scenePoint, 4.0);
        binding.insert(QStringLiteral("elementId"), target->Uid());
        binding.insert(QStringLiteral("focus"), CanvasScene::OutlineFocusForPoint(target, attached));
        binding.insert(QStringLiteral("gap"), 4.0);
        MoveEndpoint(start, attached);
    }
    if (start) {
        SetStartBinding(binding);
    } else {
        SetEndBinding(binding);
    }
    return true;
}

QRectF LineAbstractItem::SegmentBounds() const
{
    qreal minX = 0.0;
    qreal minY = 0.0;
    qreal maxX = 0.0;
    qreal maxY = 0.0;
    bool hasBounds = false;
    auto include = [&](const QPointF& point) {
        if (!hasBounds) {
            minX = maxX = point.x();
            minY = maxY = point.y();
            hasBounds = true;
            return;
        }
        minX = qMin(minX, point.x());
        minY = qMin(minY, point.y());
        maxX = qMax(maxX, point.x());
        maxY = qMax(maxY, point.y());
    };
    for (const CurveSegment& segment : std::as_const(m_segments)) {
        include(segment.p0);
        include(segment.c1);
        include(segment.c2);
        include(segment.p1);
    }
    if (!hasBounds) {
        return QRectF();
    }
    return QRectF(QPointF(minX, minY), QPointF(maxX, maxY));
}

void LineAbstractItem::NormalizeGeometry()
{
    const QRectF bounds = SegmentBounds();
    if (bounds.isNull()) {
        return;
    }

    const bool singlePoint = IsSinglePointGeometry();
    QPointF shift;
    if (singlePoint) {
        shift = QPointF(m_strokePadding - bounds.center().x(), m_strokePadding - bounds.center().y());
        m_baseSize = QSizeF(2.0 * m_strokePadding, 2.0 * m_strokePadding);
    } else {
        shift = QPointF(m_strokePadding - bounds.left(), m_strokePadding - bounds.top());
        m_baseSize = QSizeF(bounds.width() + 2.0 * m_strokePadding, bounds.height() + 2.0 * m_strokePadding);
    }
    m_baseSize = QSizeF(qMax<qreal>(1.0, m_baseSize.width()), qMax<qreal>(1.0, m_baseSize.height()));

    if (!shift.isNull()) {
        for (CurveSegment& segment : m_segments) {
            segment.p0 += shift;
            segment.c1 += shift;
            segment.c2 += shift;
            segment.p1 += shift;
        }
        setPos(pos() - shift);
    }

    RebuildPath();
    SetContentSize(m_baseSize);
}

void LineAbstractItem::RebuildPath()
{
    m_path = CurveGeometry::BuildPath(m_segments);
}

void LineAbstractItem::PaintContent(QPainter* painter)
{
    StrokeGeometry::Render(painter, m_path, m_baseSize, ContentSize(), m_strokeColor, m_strokeWidth, m_strokeStyle);

    // 两端箭头：端点取贝塞尔段的首尾节点，与描线共用同一套基坐标 → 内容尺寸缩放，
    // 箭头随描线一起缩放；单点笔迹没有方向，不画箭头。
    if (!ArrowsAvailable() || (!ArrowStyleIsHead(m_startArrow) && !ArrowStyleIsHead(m_endArrow)) ||
        m_segments.isEmpty() || m_baseSize.isEmpty() || m_baseSize.width() <= 0.0 || m_baseSize.height() <= 0.0) {
        return;
    }
    const QVector<QPointF> knots = CurveGeometry::Knots(m_segments);
    if (knots.size() < 2) {
        return;
    }
    const qreal scaleX = ContentSize().width() / m_baseSize.width();
    const qreal scaleY = ContentSize().height() / m_baseSize.height();
    painter->save();
    painter->scale(scaleX, scaleY);
    PaintArrowHead(painter, knots.constFirst(), knots.at(1), m_strokeWidth, m_strokeColor, m_startArrow);
    PaintArrowHead(painter, knots.constLast(), knots.at(knots.size() - 2), m_strokeWidth, m_strokeColor, m_endArrow);
    painter->restore();
}

QRectF LineAbstractItem::ArrowSceneBounds() const
{
    if (!ArrowsAvailable() || (!ArrowStyleIsHead(m_startArrow) && !ArrowStyleIsHead(m_endArrow)) ||
        m_segments.isEmpty() || m_baseSize.width() <= 0.0 || m_baseSize.height() <= 0.0) {
        return QRectF();
    }
    const QVector<QPointF> knots = CurveGeometry::Knots(m_segments);
    if (knots.size() < 2) {
        return QRectF();
    }
    // 箭头在基坐标里按内容尺寸缩放后再画，与 PaintContent 用同一套比例。
    const qreal scaleX = ContentSize().width() / m_baseSize.width();
    const qreal scaleY = ContentSize().height() / m_baseSize.height();
    QTransform scale;
    scale.scale(scaleX, scaleY);

    QPainterPath head;
    if (ArrowStyleIsHead(m_startArrow)) {
        head.addPath(scale.map(ArrowHeadPath(knots.constFirst(), knots.at(1), m_strokeWidth, m_startArrow)));
    }
    if (ArrowStyleIsHead(m_endArrow)) {
        head.addPath(
            scale.map(ArrowHeadPath(knots.constLast(), knots.at(knots.size() - 2), m_strokeWidth, m_endArrow)));
    }
    if (head.isEmpty()) {
        return QRectF();
    }
    // 箭头是「几何轮廓 + 同色描边」：实心三角的尖角带 MiterJoin，描边会沿角分线
    // 再伸出一段（最多约一个线宽），只按半线宽外扩会少算，导出时尖角被切。
    // 这里用与 PaintArrowHead 相同的笔参数做一次描边，取几何轮廓与描边轮廓的并集。
    QPainterPathStroker stroker;
    stroker.setWidth(qMax<qreal>(1.0, m_strokeWidth));
    stroker.setJoinStyle(Qt::MiterJoin);
    stroker.setCapStyle(Qt::FlatCap);
    stroker.setMiterLimit(2.0);
    head = head.united(stroker.createStroke(head));
    return sceneTransform().map(head).boundingRect();
}

QPainterPath LineAbstractItem::GeometryOutline() const
{
    return StrokeGeometry::Outline(m_path, m_baseSize, ContentSize());
}

QPainterPath LineAbstractItem::SceneCenterline() const
{
    QPainterPath path = m_path;
    if (path.isEmpty() || m_baseSize.isEmpty()) {
        return QPainterPath();
    }
    // 与 StrokeGeometry::Render 同一条链：基坐标 → 内容尺寸缩放 → 镜像 → 场景。
    QTransform scaleTransform;
    scaleTransform.scale(ContentSize().width() / m_baseSize.width(), ContentSize().height() / m_baseSize.height());
    path = scaleTransform.map(path);
    path = MirrorTransform().map(path);
    return mapToScene(path);
}

QPainterPath LineAbstractItem::GeometryPaintedShape() const
{
    // 完全透明的描线画不出东西，也就不该算作遮挡。
    if (m_strokeColor.alpha() == 0) {
        return QPainterPath();
    }
    return StrokeGeometry::Painted(m_path, m_baseSize, ContentSize(), m_strokeWidth);
}

QPainterPath LineAbstractItem::shape() const
{
    QPainterPath result = StrokeGeometry::HitScaled(m_path, m_baseSize, ContentSize(), m_strokeWidth, ViewScale());

    // 手柄与旋转钮落在内容框角上或框外，描线本身不会经过它们；统一并入命中形状，
    // 否则曲线族的旋转钮、弧线端点这类自定义手柄点不到（§D11）。
    // 用 united 而不是 addPath：子路径叠加在重叠处会互相挖洞，端点手柄正好压在
    // 描线带与角柄的重叠区上，挖洞后就成了“看得见、点不到”。
    result = result.united(SelectionHandleShape());
    return result;
}

LineAbstractItem::GeometryState LineAbstractItem::geometryState() const
{
    return GeometryState{m_segments, pos(), ContentSize(), m_baseSize, false, QPointF()};
}

void LineAbstractItem::ApplyGeometryState(const GeometryState& state)
{
    m_segments = state.segments;
    m_baseSize = state.baseSize;
    setPos(state.pos);
    SetContentSize(state.contentSize);
    RebuildPath();
    update();
}

QJsonObject LineAbstractItem::ToJson() const
{
    QJsonObject json = BaseJson();
    json.insert(QStringLiteral("color"), m_strokeColor.name(QColor::HexArgb));
    json.insert(QStringLiteral("width"), m_strokeWidth);
    json.insert(QStringLiteral("strokeStyle"), static_cast<int>(m_strokeStyle));
    json.insert(QStringLiteral("baseWidth"), m_baseSize.width());
    json.insert(QStringLiteral("baseHeight"), m_baseSize.height());
    json.insert(QStringLiteral("startArrow"), ArrowStyleToString(m_startArrow));
    json.insert(QStringLiteral("endArrow"), ArrowStyleToString(m_endArrow));
    if (!m_startBinding.isEmpty()) {
        json.insert(QStringLiteral("startBinding"), m_startBinding);
    }
    if (!m_endBinding.isEmpty()) {
        json.insert(QStringLiteral("endBinding"), m_endBinding);
    }
    if (m_polyline) {
        json.insert(QStringLiteral("polyline"), true);
    }

    QJsonArray segments;
    for (const CurveSegment& segment : std::as_const(m_segments)) {
        QJsonArray values;
        values.append(segment.p0.x());
        values.append(segment.p0.y());
        values.append(segment.c1.x());
        values.append(segment.c1.y());
        values.append(segment.c2.x());
        values.append(segment.c2.y());
        values.append(segment.p1.x());
        values.append(segment.p1.y());
        segments.append(values);
    }
    json.insert(QStringLiteral("segments"), segments);
    return json;
}

void LineAbstractItem::FromJson(const QJsonObject& json)
{
    m_strokeColor = QColor(json.value(QStringLiteral("color")).toString(QStringLiteral("#ff1e293b")));
    if (!m_strokeColor.isValid()) {
        m_strokeColor = QColor(30, 41, 59);
    }
    m_strokeWidth = qMax<qreal>(0.5, json.value(QStringLiteral("width")).toDouble(4.0));
    m_strokeStyle = static_cast<Qt::PenStyle>(json.value(QStringLiteral("strokeStyle")).toInt(Qt::SolidLine));
    m_strokePadding = m_strokeWidth / 2.0 + 2.0;
    m_startArrow = ArrowStyleFromString(json.value(QStringLiteral("startArrow")).toString());
    m_endArrow = ArrowStyleFromString(json.value(QStringLiteral("endArrow")).toString());
    m_startBinding = json.value(QStringLiteral("startBinding")).toObject();
    m_endBinding = json.value(QStringLiteral("endBinding")).toObject();
    m_polyline = json.value(QStringLiteral("polyline")).toBool(false);

    m_segments.clear();
    const QJsonArray segments = json.value(QStringLiteral("segments")).toArray();
    m_segments.reserve(segments.size());
    for (const QJsonValue& value : segments) {
        const QJsonArray values = value.toArray();
        if (values.size() >= 8) {
            m_segments.append(CurveSegment{QPointF(values.at(0).toDouble(), values.at(1).toDouble()),
                                           QPointF(values.at(2).toDouble(), values.at(3).toDouble()),
                                           QPointF(values.at(4).toDouble(), values.at(5).toDouble()),
                                           QPointF(values.at(6).toDouble(), values.at(7).toDouble())});
        }
    }

    const QSizeF storedBase(json.value(QStringLiteral("baseWidth")).toDouble(1.0),
                            json.value(QStringLiteral("baseHeight")).toDouble(1.0));
    m_baseSize = QSizeF(qMax<qreal>(1.0, storedBase.width()), qMax<qreal>(1.0, storedBase.height()));

    ApplyBaseJson(json);
    RebuildPath();
}
