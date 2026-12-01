#include "items/polygon/PolygonItem.h"

#include "app/I18n.h"
#include "items/CanvasItemVisitor.h"
#include "items/geometry/ShapeHitGeometry.h"
#include "items/geometry/ShapePainter.h"

#include <QPainter>
#include <QPainterPathStroker>
#include <QTransform>
#include <algorithm>
#include <cmath>

namespace {

// 顶点旋钮的显示上限：轮廓点很多（手绘闭合转换来的多边形可能有上百个拐点）时，
// 只挑这么多旋钮，句柄 id 仍按全量顶点下标编号，挑选不影响命中语义。
constexpr int MAX_VERTEX_KNOBS = 32;
// 每个环（外轮廓 / 孔洞）至少留三个旋钮，否则这个环就调不动形状了。
constexpr int MIN_KNOBS_PER_RING = 3;
// 两个旋钮的最小间距（按旋钮尺寸的倍数）：命中按"点在哪块方块上"定归属，
// 挤在一起的方块必然有一个抓不到，所以宁可少画几个，也要保证画出来的都能拖。
constexpr qreal KNOB_SPACING_FACTOR = 1.7;

// 顶点转角（0 表示与前后共线）：越尖的拐点越值得给旋钮。
qreal TurnAngle(const QPointF& previous, const QPointF& current, const QPointF& next)
{
    const QPointF before = current - previous;
    const QPointF after = next - current;
    const qreal beforeLength = std::hypot(before.x(), before.y());
    const qreal afterLength = std::hypot(after.x(), after.y());
    if (beforeLength < 1e-6 || afterLength < 1e-6) {
        return 0.0;
    }
    const qreal cross = (before.x() * after.y() - before.y() * after.x()) / (beforeLength * afterLength);
    const qreal dot = (before.x() * after.x() + before.y() * after.y()) / (beforeLength * afterLength);
    return std::abs(std::atan2(cross, dot));
}

// 挑旋钮：先挑最尖的拐点，再按最小间距过滤，最后补足每环下限。
// 返回按顶点下标升序排列，保证同一个顶点在拖动前后拿到同一个句柄 id。
QVector<int> PickKnobs(const QPolygonF& ring, int allowed, qreal minSpacing)
{
    const int count = ring.size();
    QVector<qreal> angles(count, 0.0);
    QVector<int> order;
    order.reserve(count);
    for (int i = 0; i < count; ++i) {
        angles[i] = TurnAngle(ring.at((i + count - 1) % count), ring.at(i), ring.at((i + 1) % count));
        order.append(i);
    }
    std::stable_sort(order.begin(), order.end(),
                     [&angles](int first, int second) { return angles.at(first) > angles.at(second); });

    QVector<int> picked;
    for (int index : std::as_const(order)) {
        if (picked.size() >= allowed) {
            break;
        }
        bool tooClose = false;
        for (int existing : std::as_const(picked)) {
            if (QLineF(ring.at(index), ring.at(existing)).length() < minSpacing) {
                tooClose = true;
                break;
            }
        }
        if (!tooClose) {
            picked.append(index);
        }
    }
    // 间距筛完还不够下限（环很密 / 很小）时按顺序补，宁可挨一点也不让这个环调不动。
    const int floor = qMin(MIN_KNOBS_PER_RING, count);
    for (int i = 0; i < count && picked.size() < floor; ++i) {
        if (!picked.contains(i)) {
            picked.append(i);
        }
    }
    std::sort(picked.begin(), picked.end());
    return picked;
}

// 环几何：去掉子路径末尾与首点重合的闭合点，避免"拖了闭合点只动了一条边"。
QList<QPolygonF> RingPolygons(const QPainterPath& path)
{
    QList<QPolygonF> rings;
    for (const QPolygonF& polygon : path.toSubpathPolygons()) {
        QPolygonF ring;
        for (const QPointF& point : polygon) {
            if (!ring.isEmpty() && ring.constLast() == point) {
                continue;
            }
            ring.append(point);
        }
        if (ring.size() >= 2 && ring.constFirst() == ring.constLast()) {
            ring.removeLast();
        }
        if (ring.size() >= 3) {
            rings.append(ring);
        }
    }
    return rings;
}

QPainterPath PathFromRings(const QList<QPolygonF>& rings)
{
    QPainterPath path;
    path.setFillRule(Qt::OddEvenFill);
    for (const QPolygonF& ring : rings) {
        path.addPolygon(ring);
        path.closeSubpath();
    }
    return path;
}

} // namespace

void PolygonItem::Accept(CanvasItemVisitor& visitor)
{
    visitor.VisitPolygon(*this);
}

// 把路径里每个子路径显式闭合：布尔运算（交集 / 拆块）产生的路径与序列化
// 重建的路径都不带 closeSubpath 标记，描边时收尾一条边会缺失（需求 11）。
QPainterPath PolygonItem::ClosedSubpaths(const QPainterPath& path)
{
    QPainterPath closed;
    bool hasDraw = false;
    for (int i = 0; i < path.elementCount(); ++i) {
        const QPainterPath::Element element = path.elementAt(i);
        switch (element.type) {
        case QPainterPath::MoveToElement:
            if (hasDraw) {
                closed.closeSubpath();
            }
            closed.moveTo(element);
            hasDraw = false;
            break;
        case QPainterPath::LineToElement:
            closed.lineTo(element);
            hasDraw = true;
            break;
        case QPainterPath::CurveToElement:
            // 曲线段占三个元素：c1 在 i，c2 / 终点紧随其后。
            closed.cubicTo(element, path.elementAt(i + 1), path.elementAt(i + 2));
            i += 2;
            hasDraw = true;
            break;
        default:
            break;
        }
    }
    if (hasDraw) {
        closed.closeSubpath();
    }
    return closed;
}

PolygonItem::PolygonItem(const QList<Layer>& layers, FillStyle fillStyle, Qt::PenStyle strokeStyle)
    : ShapeAbstractItem(), m_layers(layers)
{
    m_fillStyle = fillStyle;
    m_strokeStyle = strokeStyle;
    UpdateBoundsFromLayers();
}

QColor PolygonItem::FillColor() const
{
    for (const Layer& layer : m_layers) {
        if (layer.role == LayerRole::FILLED_AREA && layer.filled) {
            return layer.fill;
        }
    }
    for (const Layer& layer : m_layers) {
        if (layer.filled) {
            return layer.fill;
        }
    }
    return QColor();
}

QColor PolygonItem::StrokeColor() const
{
    for (const Layer& layer : m_layers) {
        if (layer.role == LayerRole::FILLED_AREA && layer.strokeWidth > 0.0) {
            return layer.stroke;
        }
    }
    for (const Layer& layer : m_layers) {
        // 纯直线 / 曲线合并没有面积层，线宽带的填充色就是描线色。
        if (layer.role == LayerRole::STROKE_BAND) {
            return layer.fill;
        }
    }
    return FillColor();
}

qreal PolygonItem::StrokeWidth() const
{
    for (const Layer& layer : m_layers) {
        if (layer.role == LayerRole::FILLED_AREA && layer.strokeWidth > 0.0) {
            return layer.strokeWidth;
        }
    }
    return 0.0;
}

void PolygonItem::SetFillColor(const QColor& color)
{
    SetFill(color, m_fillStyle);
}

void PolygonItem::SetFill(const QColor& color, FillStyle style)
{
    if (!color.isValid()) {
        return;
    }
    m_fillStyle = style;
    for (Layer& layer : m_layers) {
        // 文字字形跟多边形填充色一起变化；线宽带属于描线，不在这里改。
        if (layer.role == LayerRole::FILLED_AREA || layer.role == LayerRole::TEXT) {
            layer.fill = color;
        }
    }
    update();
}

void PolygonItem::SetFillStyle(FillStyle style)
{
    m_fillStyle = style;
    update();
}

void PolygonItem::SetStrokeColor(const QColor& color)
{
    SetStroke(color, StrokeWidth());
}

void PolygonItem::SetStrokeWidth(qreal width)
{
    SetStroke(StrokeColor(), width);
}

void PolygonItem::SetStroke(const QColor& color, qreal width)
{
    if (!color.isValid()) {
        return;
    }
    const qreal effectiveWidth = qMax(0.0, width);
    for (Layer& layer : m_layers) {
        if (layer.role == LayerRole::FILLED_AREA) {
            layer.stroke = color;
            if (effectiveWidth > 0.0) {
                layer.strokeWidth = effectiveWidth;
            }
        } else if (layer.role == LayerRole::STROKE_BAND) {
            // 零面积图元的线宽由自身几何决定，换色只改填充，避免再次描边加粗。
            layer.fill = color;
        }
    }
    update();
}

void PolygonItem::SetFillImage(const QPixmap& image, ImageFill::Mode mode)
{
    if (image.isNull()) {
        ClearFillImage();
        return;
    }
    m_fillImage = image;
    m_fillImageMode = mode;
    m_fillImageId.clear();
    update();
}

void PolygonItem::ClearFillImage()
{
    if (m_fillImage.isNull()) {
        return;
    }
    m_fillImage = QPixmap();
    m_fillImageId.clear();
    update();
}

void PolygonItem::SetStrokeStyle(Qt::PenStyle style)
{
    m_strokeStyle = style;
    update();
}

QString PolygonItem::DisplayName() const
{
    return UiText(QStringLiteral("Polygon"));
}

QString PolygonItem::TypeDisplayName() const
{
    return UiText(QStringLiteral("Polygon"));
}

void PolygonItem::UpdateBoundsFromLayers()
{
    QRectF bounds;
    for (const Layer& layer : m_layers) {
        const QRectF rect = layer.path.boundingRect();
        if (rect.isNull()) {
            continue;
        }
        bounds = bounds.isNull() ? rect : bounds.united(rect);
    }
    if (bounds.isNull()) {
        m_baseSize = QSizeF(1.0, 1.0);
        SetContentSize(QSizeF(1.0, 1.0));
        return;
    }
    // 路径统一挪到 (0,0) 起点，绘制时只按内容尺寸缩放。
    if (!qFuzzyIsNull(bounds.left()) || !qFuzzyIsNull(bounds.top())) {
        for (Layer& layer : m_layers) {
            layer.path.translate(-bounds.left(), -bounds.top());
        }
    }
    m_baseSize = QSizeF(qMax(1.0, bounds.width()), qMax(1.0, bounds.height()));
    SetContentSize(m_baseSize);
    setPos(bounds.topLeft());
}

QTransform PolygonItem::LayerTransform() const
{
    QTransform transform;
    const QRectF rect = ContentRect();
    if (rect.width() <= 0.0 || rect.height() <= 0.0 || m_baseSize.width() <= 0.0 || m_baseSize.height() <= 0.0) {
        return transform;
    }
    transform.scale(rect.width() / m_baseSize.width(), rect.height() / m_baseSize.height());
    return transform;
}

bool PolygonItem::IsVertexEditable() const
{
    // 多层多边形（合并结果）各层共边，挪一个顶点会撕开交界；含圆弧的层（圆柱体）
    // 也没有"拐点"概念，两类都不开放顶点编辑。
    if (m_layers.size() != 1) {
        return false;
    }
    const Layer& layer = m_layers.constFirst();
    if (layer.role != LayerRole::FILLED_AREA) {
        return false;
    }
    const QPainterPath& path = layer.path;
    if (path.elementCount() < 3) {
        return false;
    }
    for (int i = 0; i < path.elementCount(); ++i) {
        const QPainterPath::Element element = path.elementAt(i);
        if (element.type != QPainterPath::MoveToElement && element.type != QPainterPath::LineToElement) {
            return false;
        }
    }
    return true;
}

HandleSpecList PolygonItem::CustomHandles() const
{
    HandleSpecList specs;
    if (!IsVertexEditable()) {
        return specs;
    }
    const QList<QPolygonF> rings = RingPolygons(m_layers.constFirst().path);
    if (rings.isEmpty()) {
        return specs;
    }

    int total = 0;
    for (const QPolygonF& ring : rings) {
        total += ring.size();
    }
    const QTransform toItem = LayerTransform();
    // 间距按当前缩放下的旋钮尺寸算：命中的方块一重叠，就必然有一个抓不到。
    const qreal minSpacing = KNOB_SPACING_FACTOR * HandleSize() * 0.8;
    int offset = 0;
    for (const QPolygonF& ring : rings) {
        const int count = ring.size();
        const int allowed =
            qBound(MIN_KNOBS_PER_RING, qMax(MIN_KNOBS_PER_RING, MAX_VERTEX_KNOBS * count / total), count);
        for (int i : PickKnobs(ring, allowed, minSpacing)) {
            HandleSpec spec;
            // 句柄 id 按全量顶点下标编号：挑选只影响显示，不会让同一个顶点换 id。
            spec.id = CanvasItem::CUSTOM_0 + offset + i;
            spec.position = toItem.map(ring.at(i));
            spec.behavior = HandleBehavior::STATIC;
            spec.cursor = Qt::SizeAllCursor;
            spec.sizeScale = 0.8;
            // 顶点与角上的缩放手柄只隔几像素：旋钮给一点额外命中留白。
            spec.hitPadding = 4.0;
            specs.append(spec);
        }
        offset += count;
    }
    return specs;
}

bool PolygonItem::BeginCustomHandleDrag(int handle, const QPointF& scenePos)
{
    Q_UNUSED(scenePos);
    m_vertexDragActive = false;
    if (!IsVertexEditable() || handle < CanvasItem::CUSTOM_0) {
        return false;
    }
    const QList<QPolygonF> rings = RingPolygons(m_layers.constFirst().path);
    int offset = handle - CanvasItem::CUSTOM_0;
    for (int ring = 0; ring < rings.size(); ++ring) {
        const int count = rings.at(ring).size();
        if (offset < count) {
            m_vertexDragBefore = PathState();
            m_vertexRing = ring;
            m_vertexIndex = offset;
            m_vertexDragActive = true;
            return true;
        }
        offset -= count;
    }
    return false;
}

bool PolygonItem::ApplyCustomHandleDrag(int handle, const QPointF& scenePos)
{
    Q_UNUSED(handle);
    if (!m_vertexDragActive || !IsVertexEditable()) {
        return false;
    }
    const QList<QPolygonF> beforeRings = RingPolygons(m_layers.constFirst().path);
    if (m_vertexRing < 0 || m_vertexRing >= beforeRings.size()) {
        return false;
    }
    const QPolygonF& beforeRing = beforeRings.at(m_vertexRing);
    if (m_vertexIndex < 0 || m_vertexIndex >= beforeRing.size()) {
        return false;
    }

    // 场景坐标 → 内容区局部：先剥掉镜像（自反变换），再走图层缩放。
    QPointF local = mapFromScene(scenePos);
    if (FlipX() || FlipY()) {
        local = MirrorTransform().map(local);
    }
    bool invertible = false;
    const QTransform inverse = LayerTransform().inverted(&invertible);
    if (invertible) {
        local = inverse.map(local);
    }

    QList<QPolygonF> rings = beforeRings;
    rings[m_vertexRing][m_vertexIndex] = local;
    const QPainterPath rebuilt = PathFromRings(rings);
    const QRectF bounds = rebuilt.boundingRect();
    // 缩到最小尺寸以下就拒绝这一次移动：保留上一次合法的几何，不把图元拖没。
    const QSizeF minimum = CanvasItem::MinimumSize();
    if (bounds.width() < minimum.width() || bounds.height() < minimum.height()) {
        return false;
    }

    // 归一化：路径挪回 (0,0)，内容尺寸按同一比例放大，这样图层缩放矩阵不变，
    // 除被拖顶点外的其余顶点场景坐标原样保持。
    const int anchorIndex = (m_vertexIndex + 1) % beforeRing.size();
    const QPointF anchorSceneBefore = mapToScene(LayerTransform().map(beforeRing.at(anchorIndex)));
    const QPointF shift = bounds.topLeft();
    const QPointF anchorLocalAfter = rings.at(m_vertexRing).at(anchorIndex) - shift;
    const QPointF anchorSceneAfter = mapToScene(LayerTransform().map(anchorLocalAfter));

    const QSizeF oldBase = m_baseSize;
    const QSizeF oldContent = ContentSize();
    const QSizeF newBase(qMax<qreal>(1.0, bounds.width()), qMax<qreal>(1.0, bounds.height()));
    const QSizeF newContent(oldContent.width() * newBase.width() / qMax<qreal>(1.0, oldBase.width()),
                            oldContent.height() * newBase.height() / qMax<qreal>(1.0, oldBase.height()));

    QPainterPath normalized = rebuilt;
    normalized.translate(-shift.x(), -shift.y());
    // 路径先换掉、尺寸后写：SetContentSize 在尺寸没变化时不会发 prepareGeometryChange，
    // 那种情况下路径已经变了却没人通知场景，画面上会留下旧边界的残影。
    prepareGeometryChange();
    m_layers[0].path = normalized;
    m_baseSize = newBase;
    SetContentSize(newContent);
    setPos(pos() + (anchorSceneBefore - anchorSceneAfter));
    update();
    return true;
}

QString PolygonItem::CustomHandleActionText(int handle) const
{
    Q_UNUSED(handle);
    // 撤销记录文案与图元显示名同走 uiText 清单，不为单个类新开翻译上下文。
    return UiText(QStringLiteral("Move vertex"));
}

PolygonPathState PolygonItem::PathState() const
{
    PolygonPathState state;
    state.paths.reserve(m_layers.size());
    for (const Layer& layer : m_layers) {
        state.paths.append(layer.path);
    }
    state.pos = pos();
    state.contentSize = ContentSize();
    state.baseSize = m_baseSize;
    return state;
}

void PolygonItem::ApplyPathState(const PolygonPathState& state)
{
    if (state.paths.size() != m_layers.size() || state.baseSize.isEmpty()) {
        return;
    }
    prepareGeometryChange();
    for (int i = 0; i < m_layers.size(); ++i) {
        m_layers[i].path = state.paths.at(i);
    }
    m_baseSize = state.baseSize;
    SetContentSize(state.contentSize);
    setPos(state.pos);
    update();
}

QPainterPath PolygonItem::MapLayerPath(const QPainterPath& localPath) const
{
    return LayerTransform().map(localPath);
}

QPainterPath PolygonItem::GeometryPaintedShape() const
{
    QPainterPath shape;
    for (const Layer& layer : m_layers) {
        // 每层按自己能不能遮住下层来算：填充层看填充样式（无填充 / 网格纹理都不遮内部），
        // 描线层只遮描边扫过的一条带。旧写法只看 filled，无填充的多边形会整块挡住
        // 下面的图元，点在空白处也会选中它。
        const FillStyle layerFill = layer.filled ? m_fillStyle : FillStyle::NONE;
        shape.addPath(ShapeHitGeometry::PaintedShape(layer.path, shapeType(), layerFill, layer.fill, layer.strokeWidth,
                                                     m_strokeStyle));
    }
    return LayerTransform().map(shape);
}

QPainterPath PolygonItem::GeometryOutline() const
{
    QPainterPath shape;
    for (const Layer& layer : m_layers) {
        shape.addPath(layer.path);
    }
    return LayerTransform().map(shape);
}

QPainterPath PolygonItem::shape() const
{
    // 命中范围沿用画布图元的规则（内容矩形 + 手柄），不用单一形状类型的轮廓。
    return CanvasItem::shape();
}

QPainterPath PolygonItem::CurrentPath(const QRectF& rect) const
{
    QPainterPath unionPath;
    for (const Layer& layer : m_layers) {
        unionPath.addPath(layer.path);
    }
    const QRectF content = ContentRect();
    if (content.isEmpty() || m_baseSize.isEmpty() || rect == content) {
        return LayerTransform().map(unionPath);
    }
    QTransform transform;
    transform.translate(rect.center().x(), rect.center().y());
    transform.scale(rect.width() / content.width(), rect.height() / content.height());
    transform.translate(-content.center().x(), -content.center().y());
    return transform.map(LayerTransform().map(unionPath));
}

void PolygonItem::SetStyle(const QColor& strokeColor, const QColor& fillColor, qreal strokeWidth)
{
    SetStroke(strokeColor, strokeWidth);
    SetFill(fillColor, fillStyle());
}

ShapeItemState PolygonItem::State() const
{
    ShapeItemState result;
    // 属性基类按虚函数读取，多边形的取色来自内部图层，因此这里同样拿到图层颜色。
    result.fill = FillState();
    result.stroke = StrokeState();
    result.opacity = ItemOpacity();
    result.pos = pos();
    result.size = ContentSize();
    return result;
}

void PolygonItem::ApplyState(const ShapeItemState& state)
{
    ApplyFillState(state.fill);
    ApplyStrokeState(state.stroke);
    SetItemOpacity(state.opacity);
    setPos(state.pos);
    SetContentSize(state.size.isEmpty() ? ContentSize() : state.size);
    update();
}

void PolygonItem::PaintContent(QPainter* painter)
{
    if (m_layers.isEmpty()) {
        return;
    }

    painter->save();
    painter->setTransform(LayerTransform(), true);
    const int count = m_layers.size();

    // 填充取色：优先级从低到高逐层绘制，但只有“填充可见”的高层才遮挡低层。
    // 高层填充完全透明时不参与遮挡，重叠区自然落到次优先级图元的颜色，以此类推。
    for (int i = 0; i < count; ++i) {
        const Layer& layer = m_layers.at(i);
        QPainterPath maskedByHigher;
        for (int j = i + 1; j < count; ++j) {
            const Layer& higher = m_layers.at(j);
            // 高层为不透明填充时直接覆盖下层即可；若先把下层挖掉再填，会在
            // 两层的抗锯齿边缘露出画布底色，形成文字 / 图形边上的白色重影。
            if (higher.filled && higher.fill.alpha() > 0 && higher.fill.alpha() < 255) {
                maskedByHigher = maskedByHigher.isEmpty() ? higher.path : maskedByHigher.united(higher.path);
            }
        }
        if (!layer.filled || layer.fill.alpha() <= 0) {
            continue;
        }
        const QPainterPath visible = maskedByHigher.isEmpty() ? layer.path : layer.path.subtracted(maskedByHigher);
        if (visible.isEmpty()) {
            continue;
        }
        if (layer.role == LayerRole::FILLED_AREA && m_fillStyle == FillStyle::NONE) {
            continue;
        }
        painter->setPen(Qt::NoPen);
        if (layer.role == LayerRole::FILLED_AREA && ShapePainter::IsPatternFill(m_fillStyle)) {
            ShapePainter::PaintPatternFill(painter, visible, visible.boundingRect(), layer.fill, m_fillStyle);
        } else {
            painter->setBrush(layer.fill);
            painter->drawPath(visible);
        }
    }

    // 需求 15：图片填充只铺在有面积层围成的区域内，孔洞与描线带外自然留空。
    if (!m_fillImage.isNull()) {
        QPainterPath area;
        qreal borderWidth = 0.0;
        for (const Layer& layer : m_layers) {
            if (layer.role != LayerRole::FILLED_AREA || !layer.filled) {
                continue;
            }
            area = area.isEmpty() ? layer.path : area.united(layer.path);
            borderWidth = qMax(borderWidth, layer.strokeWidth);
        }
        if (!area.isEmpty()) {
            if (borderWidth > 0.0) {
                QPainterPathStroker stroker;
                stroker.setJoinStyle(Qt::MiterJoin);
                stroker.setWidth(borderWidth);
                area = area.subtracted(stroker.createStroke(area));
            }
            ImageFill::Paint(painter, m_fillImage, m_fillImageMode, QRectF(QPointF(0.0, 0.0), m_baseSize), area);
        }
    }

    // 描边：只保留多边形整体外轮廓（含孔洞边界）上的部分。
    // 落在图形内部的交界轮廓不再绘制，由填充色盖住（无填充时透出相邻像素）。
    bool overlapping = false;
    for (int i = 0; i < count && !overlapping; ++i) {
        for (int j = i + 1; j < count; ++j) {
            const QRectF bound = m_layers.at(i).path.boundingRect().intersected(m_layers.at(j).path.boundingRect());
            if (bound.isNull()) {
                continue;
            }
            // 拆分结果的各块可能共边，共边会生成零面积的退化交集；
            // 只有真正有面积的重叠才算“重叠层”，否则会把块间交界线误裁掉。
            const QRectF common = m_layers.at(i).path.intersected(m_layers.at(j).path).boundingRect();
            if (common.width() * common.height() > 1.0) {
                overlapping = true;
                break;
            }
        }
    }

    qreal maxWidth = 0.0;
    for (const Layer& layer : m_layers) {
        if (layer.stroke.alpha() > 0) {
            maxWidth = qMax(maxWidth, layer.strokeWidth);
        }
    }

    if (overlapping && maxWidth > 0.0) {
        // 用整体并集的外轮廓做一条描边带，把各层描边裁到这条带上：
        // 外轮廓按贡献它的图元颜色描边，内部交界线被裁掉。
        QPainterPath merged;
        for (const Layer& layer : m_layers) {
            merged = merged.isEmpty() ? layer.path : merged.united(layer.path);
        }
        QPainterPathStroker stroker;
        stroker.setJoinStyle(Qt::MiterJoin);
        stroker.setWidth(qMax(2.0, maxWidth + 2.0));
        const QPainterPath band = stroker.createStroke(merged);
        painter->setClipPath(band, Qt::IntersectClip);
    }

    for (const Layer& layer : m_layers) {
        if (layer.stroke.alpha() <= 0 || layer.strokeWidth <= 0.0) {
            continue;
        }
        QPen pen(layer.stroke, layer.strokeWidth, m_strokeStyle);
        pen.setJoinStyle(Qt::MiterJoin);
        painter->setPen(pen);
        painter->setBrush(Qt::NoBrush);
        // 需求 11：有面积层与文字字形必须按闭合轮廓描边（收尾边不能缺）；
        // 线宽带本身是开放笔画，保持原样。
        painter->drawPath(layer.role == LayerRole::STROKE_BAND ? layer.path : ClosedSubpaths(layer.path));
    }

    painter->restore();
}

bool PolygonItem::HasFillAreaLayer() const
{
    for (const Layer& layer : m_layers) {
        if (layer.role == LayerRole::FILLED_AREA && !layer.path.isEmpty()) {
            return true;
        }
    }
    return false;
}
