#include "scene/Commands.h"

#include "items/CanvasItem.h"
#include "items/lines/LineAbstractItem.h"
#include "items/lines/StraightLineItem.h"
#include "items/polygon/PolygonItem.h"
#include "scene/CanvasScene.h"

#include <QColor>
#include <QFont>
#include <QGraphicsScene>
#include <QImage>
#include <QLineF>
#include <QSet>
#include <QStringList>
#include <QtMath>
#include <algorithm>
#include <utility>

namespace {

QString LogNumber(qreal value)
{
    if (qFuzzyIsNull(value)) {
        return QStringLiteral("0");
    }
    QString text = QString::number(value, 'f', 1);
    if (text.endsWith(QStringLiteral(".0"))) {
        text.chop(2);
    }
    return text;
}

QString PropertyLabel(PropertyKey key)
{
    if (!key.IsCommon()) {
        return key.StorageKey();
    }
    switch (key.CommonProperty()) {
    case ItemProperty::TEXT_CONTENT:
        return QStringLiteral("text");
    case ItemProperty::TEXT_COLOR:
        return QStringLiteral("text color");
    case ItemProperty::TEXT_FONT:
        return QStringLiteral("font");
    case ItemProperty::FILL_STYLE:
        return QStringLiteral("fill style");
    case ItemProperty::FILL_COLOR:
        return QStringLiteral("fill color");
    case ItemProperty::FILL_IMAGE:
        return QStringLiteral("fill image");
    case ItemProperty::FILL_IMAGE_MODE:
        return QStringLiteral("image mode");
    case ItemProperty::STROKE_STYLE:
        return QStringLiteral("stroke style");
    case ItemProperty::STROKE_COLOR:
        return QStringLiteral("stroke color");
    case ItemProperty::STROKE_WIDTH:
        return QStringLiteral("stroke width");
    case ItemProperty::OPACITY:
        return QStringLiteral("opacity");
    case ItemProperty::CORNER_RADIUS:
        return QStringLiteral("corner radius");
    case ItemProperty::START_ANGLE:
        return QStringLiteral("start angle");
    case ItemProperty::SWEEP_ANGLE:
        return QStringLiteral("sweep angle");
    case ItemProperty::MAJOR_AXIS:
        return QStringLiteral("major axis");
    case ItemProperty::MINOR_AXIS:
        return QStringLiteral("minor axis");
    case ItemProperty::SINE_CYCLES:
        return QStringLiteral("cycle count");
    case ItemProperty::SINE_AMPLITUDE:
        return QStringLiteral("amplitude");
    case ItemProperty::BOTTOM_ANGLE1:
        return QStringLiteral("base angle A");
    case ItemProperty::BOTTOM_ANGLE2:
        return QStringLiteral("base angle B");
    case ItemProperty::PARALLELOGRAM_ANGLE:
        return QStringLiteral("inner angle A");
    case ItemProperty::ARROW_START:
        return QStringLiteral("start arrow");
    case ItemProperty::ARROW_END:
        return QStringLiteral("end arrow");
    case ItemProperty::NAME:
        return QStringLiteral("name");
    case ItemProperty::REMARK:
        return QStringLiteral("remark");
    case ItemProperty::LAYER:
        return QStringLiteral("layer");
    case ItemProperty::HEIGHT:
        return QStringLiteral("height in layer");
    case ItemProperty::POSITION:
        return QStringLiteral("position");
    case ItemProperty::SIZE:
        return QStringLiteral("size");
    case ItemProperty::ROTATION:
        return QStringLiteral("rotation");
    case ItemProperty::CENTER:
        return QStringLiteral("center");
    }
    return key.StorageKey();
}

QString LogColor(const QColor& color)
{
    if (!color.isValid()) {
        return QStringLiteral("transparent");
    }
    return color.name(color.alpha() == 255 ? QColor::HexRgb : QColor::HexArgb);
}

QString LogStrokeStyle(int style)
{
    switch (static_cast<Qt::PenStyle>(style)) {
    case Qt::NoPen:
        return QStringLiteral("no stroke");
    case Qt::SolidLine:
        return QStringLiteral("solid");
    case Qt::DashLine:
        return QStringLiteral("dashed");
    case Qt::DotLine:
        return QStringLiteral("dotted");
    case Qt::DashDotLine:
        return QStringLiteral("dash-dot");
    case Qt::DashDotDotLine:
        return QStringLiteral("dash-dot-dot");
    case Qt::CustomDashLine:
        return QStringLiteral("custom dash");
    default:
        break;
    }
    return QStringLiteral("style %1").arg(style);
}

QString LogFillStyle(int style)
{
    const FillStyle fillStyle = static_cast<FillStyle>(style);
    return FillStyles::LogName(fillStyle);
}

QString LogImageMode(int mode)
{
    switch (static_cast<ImageFill::Mode>(mode)) {
    case ImageFill::Mode::FIT:
        return QStringLiteral("fit");
    case ImageFill::Mode::TILE:
        return QStringLiteral("tile");
    case ImageFill::Mode::STRETCH:
        return QStringLiteral("stretch");
    }
    return QStringLiteral("mode %1").arg(mode);
}

bool IsNumericMetaType(int typeId)
{
    switch (static_cast<QMetaType::Type>(typeId)) {
    case QMetaType::Int:
    case QMetaType::UInt:
    case QMetaType::LongLong:
    case QMetaType::ULongLong:
    case QMetaType::Double:
    case QMetaType::Float:
    case QMetaType::Short:
    case QMetaType::UShort:
    case QMetaType::Char:
    case QMetaType::SChar:
    case QMetaType::UChar:
        return true;
    default:
        return false;
    }
}

bool SamePropertyValue(const QVariant& oldValue, const QVariant& newValue)
{
    const int oldType = oldValue.metaType().id();
    const int newType = newValue.metaType().id();
    if (oldType == QMetaType::QPixmap && newType == QMetaType::QPixmap) {
        return oldValue.value<QPixmap>().toImage() == newValue.value<QPixmap>().toImage();
    }
    if (oldType == QMetaType::QImage && newType == QMetaType::QImage) {
        return oldValue.value<QImage>() == newValue.value<QImage>();
    }
    // 同一个属性在两次快照里可能一边是 int、一边是 double；按数值比较，
    // 避免 64 与 64.0 被当成变化而写出「64.0->64.0」。
    if (IsNumericMetaType(oldType) && IsNumericMetaType(newType)) {
        return qFuzzyCompare(oldValue.toDouble() + 1.0, newValue.toDouble() + 1.0);
    }
    return oldValue == newValue;
}

QString LogPropertyValue(PropertyKey key, const QVariant& value)
{
    if (!value.isValid()) {
        return QStringLiteral("none");
    }
    const int typeId = value.metaType().id();
    if (typeId == QMetaType::QColor) {
        return LogColor(value.value<QColor>());
    }
    if (key.IsCommon()) {
        switch (key.CommonProperty()) {
        case ItemProperty::FILL_STYLE:
            return LogFillStyle(value.toInt());
        case ItemProperty::STROKE_STYLE:
            return LogStrokeStyle(value.toInt());
        case ItemProperty::FILL_IMAGE_MODE:
            return LogImageMode(value.toInt());
        case ItemProperty::OPACITY:
            return QStringLiteral("%1%").arg(qRound(value.toDouble() * 100.0));
        default:
            break;
        }
    }
    if (typeId == QMetaType::QPointF) {
        const QPointF point = value.toPointF();
        return QStringLiteral("(%1,%2)").arg(LogNumber(point.x()), LogNumber(point.y()));
    }
    if (typeId == QMetaType::QSizeF) {
        const QSizeF size = value.toSizeF();
        return QStringLiteral("%1x%2").arg(LogNumber(size.width()), LogNumber(size.height()));
    }
    if (typeId == QMetaType::QPixmap || typeId == QMetaType::QImage) {
        const QImage image = typeId == QMetaType::QPixmap ? value.value<QPixmap>().toImage() : value.value<QImage>();
        if (image.isNull()) {
            return QStringLiteral("no image");
        }
        return QStringLiteral("image %1x%2").arg(image.width()).arg(image.height());
    }
    const bool angle =
        key.IsCommon() &&
        (key.CommonProperty() == ItemProperty::START_ANGLE || key.CommonProperty() == ItemProperty::SWEEP_ANGLE ||
         key.CommonProperty() == ItemProperty::BOTTOM_ANGLE1 || key.CommonProperty() == ItemProperty::BOTTOM_ANGLE2 ||
         key.CommonProperty() == ItemProperty::PARALLELOGRAM_ANGLE || key.CommonProperty() == ItemProperty::ROTATION);
    if (key.IsCommon() &&
        (key.CommonProperty() == ItemProperty::ARROW_START || key.CommonProperty() == ItemProperty::ARROW_END)) {
        return ArrowStyles::LogName(static_cast<ArrowStyle>(value.toInt()));
    }
    if (typeId == QMetaType::Double || typeId == QMetaType::Float) {
        return angle ? LogNumber(value.toDouble()) + QStringLiteral("deg") : LogNumber(value.toDouble());
    }
    QString text = value.toString().simplified();
    if (text.size() > 24) {
        text = text.left(24) + QStringLiteral("...");
    }
    return text.isEmpty() ? QStringLiteral("empty") : text;
}

QString DescribeGeometryChange(const ItemPlacementList& before, const ItemPlacementList& after)
{
    QStringList parts;
    int changed = 0;
    for (int i = 0; i < before.size() && i < after.size(); ++i) {
        const ItemPlacement& oldPlacement = before.at(i);
        const ItemPlacement& newPlacement = after.at(i);
        if (!oldPlacement.item || !newPlacement.item || oldPlacement.item != newPlacement.item) {
            continue;
        }
        QStringList itemParts;
        if (oldPlacement.pos != newPlacement.pos) {
            itemParts.append(QStringLiteral("position (%1,%2)->(%3,%4)")
                                 .arg(LogNumber(oldPlacement.pos.x()), LogNumber(oldPlacement.pos.y()),
                                      LogNumber(newPlacement.pos.x()), LogNumber(newPlacement.pos.y())));
        }
        if (oldPlacement.size != newPlacement.size) {
            itemParts.append(QStringLiteral("size %1x%2->%3x%4")
                                 .arg(LogNumber(oldPlacement.size.width()), LogNumber(oldPlacement.size.height()),
                                      LogNumber(newPlacement.size.width()), LogNumber(newPlacement.size.height())));
        }
        if (itemParts.isEmpty()) {
            continue;
        }
        ++changed;
        if (changed == 1) {
            parts = itemParts;
        }
    }
    if (changed > 1) {
        parts.append(QStringLiteral("%1 items").arg(changed));
    }
    return parts.join(QStringLiteral(", "));
}

} // namespace

RotationCommand::RotationCommand(CanvasScene* scene, const QList<CanvasItem*>& items, const QList<qreal>& before,
                                 const QList<qreal>& after, const QString& text,
                                 const ItemPlacementList& geometryBefore, const ItemPlacementList& geometryAfter)
    : m_scene(scene), m_before(before), m_after(after), m_geometryBefore(geometryBefore), m_geometryAfter(geometryAfter)
{
    setText(text);
    for (CanvasItem* item : items) {
        m_items.append(QPointer<CanvasItem>(item));
    }
}

void RotationCommand::undo()
{
    Apply(m_before, m_geometryBefore);
}

void RotationCommand::redo()
{
    Apply(m_after, m_geometryAfter);
}

QString RotationCommand::LogDetail(bool reverse) const
{
    const QList<qreal>& oldAngles = reverse ? m_after : m_before;
    const QList<qreal>& newAngles = reverse ? m_before : m_after;
    if (oldAngles.isEmpty() || newAngles.isEmpty()) {
        return {};
    }
    QString detail = QStringLiteral("rotation %1deg->%2deg")
                         .arg(LogNumber(oldAngles.constFirst()), LogNumber(newAngles.constFirst()));
    if (qMax(m_items.size(), oldAngles.size()) > 1) {
        detail += QStringLiteral(" (%1 items)").arg(qMax(m_items.size(), oldAngles.size()));
    }
    return detail;
}

void RotationCommand::Apply(const QList<qreal>& angles, const ItemPlacementList& geometry)
{
    for (const ItemPlacement& entry : geometry) {
        if (!entry.item) {
            continue;
        }
        entry.item->setPos(entry.pos);
        entry.item->SetContentSize(entry.size);
    }
    const int count = qMin(m_items.size(), angles.size());
    for (int i = 0; i < count; ++i) {
        if (m_items.at(i)) {
            m_items.at(i)->SetRotationAngle(angles.at(i));
        }
    }
    if (m_scene) {
        // 旋转只改这批图元的外包，同样不必重算整个场景的内容包围框。
        QList<CanvasItem*> touched;
        touched.reserve(m_items.size());
        for (const QPointer<CanvasItem>& item : std::as_const(m_items)) {
            if (item) {
                touched.append(item.data());
            }
        }
        m_scene->UpdateSceneExtentForItems(touched);
        m_scene->update();
    }
}

ConvertItemCommand::ConvertItemCommand(CanvasScene* scene, CanvasItem* before, CanvasItem* after,
                                       const QList<TextItem*>& containerTexts, const QString& text)
    : m_scene(scene), m_before(before), m_after(after)
{
    for (TextItem* item : containerTexts) {
        m_containerTexts.append(item);
    }
    setText(text);
}

// 换类型命令被挤出上限后，被替换掉的旧图元（以及撤销后的新图元）都无法再恢复，
// 处在孤儿状态的那个就地释放。
ConvertItemCommand::~ConvertItemCommand()
{
    if (!m_scene) {
        return;
    }
    if (m_before) {
        m_scene->ReleaseOrphan(m_before);
    }
    if (m_after) {
        m_scene->ReleaseOrphan(m_after);
    }
}

void ConvertItemCommand::undo()
{
    Swap(m_after, m_before);
}

void ConvertItemCommand::redo()
{
    Swap(m_before, m_after);
}

void ConvertItemCommand::Swap(CanvasItem* detach, CanvasItem* attach)
{
    if (!m_scene || !attach) {
        return;
    }
    if (detach) {
        m_scene->DetachItem(detach);
    }
    m_scene->AttachItem(attach);
    // 容器文字跟着新图元的 uid 走：换类型新建了对象，旧 uid 不复活会留下指向不存在图元的文字。
    for (const QPointer<TextItem>& text : std::as_const(m_containerTexts)) {
        if (!text) {
            continue;
        }
        text->SetContainerUid(attach->Uid());
        m_scene->SyncContainerText(text);
    }
    attach->setSelected(true);
    m_scene->update();
}

LineRouteCommand::LineRouteCommand(CanvasScene* scene, StraightLineItem* line, int beforeRoute,
                                   const LineAbstractItem::GeometryState& beforeGeometry, int afterRoute,
                                   const LineAbstractItem::GeometryState& afterGeometry, const QString& text)
    : m_scene(scene), m_line(line), m_beforeRoute(beforeRoute), m_afterRoute(afterRoute),
      m_beforeGeometry(beforeGeometry), m_afterGeometry(afterGeometry)
{
    setText(text);
}

void LineRouteCommand::undo()
{
    Apply(m_beforeRoute, m_beforeGeometry);
}

void LineRouteCommand::redo()
{
    Apply(m_afterRoute, m_afterGeometry);
}

void LineRouteCommand::Apply(int route, const LineAbstractItem::GeometryState& geometry)
{
    if (!m_scene || !m_line) {
        return;
    }
    if (auto* line = dynamic_cast<StraightLineItem*>(m_line.data())) {
        line->SetLineRoute(static_cast<StraightLineItem::RouteMode>(route));
        line->ApplyGeometryState(geometry);
        m_scene->update();
    }
}

TextContainerCommand::TextContainerCommand(CanvasScene* scene, TextItem* text, const QString& beforeUid,
                                           const TextItemState& beforeState, const QString& afterUid,
                                           const TextItemState& afterState, const QString& label)
    : m_scene(scene), m_text(text), m_beforeUid(beforeUid), m_beforeState(beforeState), m_afterUid(afterUid),
      m_afterState(afterState)
{
    setText(label);
}

void TextContainerCommand::undo()
{
    Apply(m_beforeUid, m_beforeState);
}

void TextContainerCommand::redo()
{
    Apply(m_afterUid, m_afterState);
}

void TextContainerCommand::Apply(const QString& uid, const TextItemState& state)
{
    if (!m_scene || !m_text) {
        return;
    }
    m_text->SetContainerUid(uid);
    m_text->ApplyState(state);
    // 仍归属图形时按容器当前位置重排一次：撤销 / 重做期间容器可能已经被移动或缩放。
    if (!uid.isEmpty()) {
        m_scene->SyncContainerText(m_text);
    }
    m_scene->update();
}

MirrorCommand::MirrorCommand(CanvasScene* scene, const QList<MirrorItemState>& before,
                             const QList<MirrorItemState>& after, const QString& text)
    : m_scene(scene), m_before(before), m_after(after)
{
    setText(text);
}

void MirrorCommand::undo()
{
    Apply(m_before);
}

void MirrorCommand::redo()
{
    Apply(m_after);
}

void MirrorCommand::Apply(const QList<MirrorItemState>& states)
{
    for (const MirrorItemState& state : states) {
        if (!state.item) {
            continue;
        }
        state.item->setPos(state.pos);
        state.item->SetRotationAngle(state.rotation);
        state.item->SetFlips(state.flipX, state.flipY);
    }
    if (m_scene) {
        m_scene->UpdateSceneExtent();
        m_scene->update();
    }
}

AddItemCommand::AddItemCommand(CanvasScene* scene, CanvasItem* item, const QString& text) : m_scene(scene), m_item(item)
{
    setText(text);
}

void AddItemCommand::undo()
{
    if (m_scene && m_item) {
        m_scene->DetachItem(m_item);
    }
}

void AddItemCommand::redo()
{
    if (m_scene && m_item) {
        m_scene->AttachItem(m_item);
    }
}

AddItemsCommand::AddItemsCommand(CanvasScene* scene, const QList<CanvasItem*>& items, const QString& text,
                                 const GroupState& groupsBefore, const GroupState& groupsAfter)
    : m_scene(scene), m_groupsBefore(groupsBefore), m_groupsAfter(groupsAfter),
      m_groupTouched(groupsBefore != groupsAfter)
{
    setText(text);
    for (CanvasItem* item : items) {
        m_items.append(QPointer<CanvasItem>(item));
    }
}

void AddItemsCommand::undo()
{
    if (!m_scene) {
        return;
    }
    CanvasScene::DeferredUpdateScope scope(m_scene);
    for (const QPointer<CanvasItem>& item : std::as_const(m_items)) {
        if (item) {
            m_scene->DetachItem(item);
        }
    }
    if (m_groupTouched) {
        // 复制 / 粘贴顺手建出来的组随图元一起消失，重做时再按 after 恢复。
        m_scene->ApplyGroupRecords(m_groupsBefore);
    }
}

void AddItemsCommand::redo()
{
    if (!m_scene) {
        return;
    }
    CanvasScene::DeferredUpdateScope scope(m_scene);
    for (const QPointer<CanvasItem>& item : std::as_const(m_items)) {
        if (item) {
            m_scene->AttachItem(item);
        }
    }
    if (m_groupTouched) {
        m_scene->ApplyGroupRecords(m_groupsAfter);
    }
}

RemoveItemsCommand::RemoveItemsCommand(CanvasScene* scene, const QList<CanvasItem*>& items, const QString& text)
    : m_scene(scene)
{
    setText(text);
    for (CanvasItem* item : items) {
        m_items.append(QPointer<CanvasItem>(item));
    }
    if (m_scene) {
        m_groupsBefore = m_scene->GroupSnapshot();
        m_groupsAfter = m_groupsBefore;
    }
}

// 删除命令被挤出上限后，被删的图元不可能再撤销回来，析构时释放孤儿。
// 撤销栈从栈底开始销毁命令，所以走到这里时更早的命令（包括新增它的那条）已经
// 没了；更晚的命令拿不到场景外的图元，不会再有谁能把它挂回去。
RemoveItemsCommand::~RemoveItemsCommand()
{
    if (!m_scene) {
        return;
    }
    for (const QPointer<CanvasItem>& item : std::as_const(m_items)) {
        if (item) {
            m_scene->ReleaseOrphan(item);
        }
    }
}

void RemoveItemsCommand::undo()
{
    if (!m_scene) {
        return;
    }

    // 批量恢复只刷新一次场景包围框，逐个 AttachItem 各自刷新会让撤销变成平方级。
    CanvasScene::DeferredUpdateScope scope(m_scene);
    for (const QPointer<CanvasItem>& item : std::as_const(m_items)) {
        if (!item) {
            continue;
        }
        m_scene->AttachItem(item);
        if (m_scene->IsItemEditable(item)) {
            item->setSelected(true);
        }
    }
    // 撤销删除时把组名 / 父子关系与空组状态一并恢复（§7.4、D17）。
    m_scene->ApplyGroupRecords(m_groupsBefore);
}

void RemoveItemsCommand::redo()
{
    if (!m_scene) {
        return;
    }

    CanvasScene::DeferredUpdateScope scope(m_scene);
    for (const QPointer<CanvasItem>& item : std::as_const(m_items)) {
        if (item) {
            m_scene->DetachItem(item);
        }
    }
    // 删除后清理因此变空的组，避免保存后留下孤儿组记录。
    m_scene->PruneEmptyGroups();
}

GeometryCommand::GeometryCommand(CanvasScene* scene, const ItemPlacementList& before, const ItemPlacementList& after,
                                 const QString& text)
    : m_scene(scene), m_before(before), m_after(after)
{
    setText(text);
}

void GeometryCommand::undo()
{
    Apply(m_before);
}

void GeometryCommand::redo()
{
    Apply(m_after);
}

QString GeometryCommand::LogDetail(bool reverse) const
{
    const ItemPlacementList& oldPlacements = reverse ? m_after : m_before;
    const ItemPlacementList& newPlacements = reverse ? m_before : m_after;
    return DescribeGeometryChange(oldPlacements, newPlacements);
}

void GeometryCommand::SetMergeId(const QString& id)
{
    m_mergeId = id;
}

int GeometryCommand::id() const
{
    return m_mergeId.isEmpty() ? -1 : GEOMETRY_NUDGE_COMMAND_ID;
}

bool GeometryCommand::mergeWith(const QUndoCommand* other)
{
    // 合并条件：同为 nudge 标记，且作用的是同一批图元（指针与顺序一致）。
    // 满足时新命令并入旧命令：撤销回到最早的 before，重做到最新的 after。
    const auto* geometry = dynamic_cast<const GeometryCommand*>(other);
    if (!geometry || geometry->m_mergeId.isEmpty() || geometry->m_mergeId != m_mergeId) {
        return false;
    }
    if (geometry->m_before.size() != m_before.size() || geometry->m_after.size() != m_after.size()) {
        return false;
    }
    for (int i = 0; i < m_before.size(); ++i) {
        if (geometry->m_before.at(i).item != m_before.at(i).item ||
            geometry->m_after.at(i).item != m_after.at(i).item) {
            return false;
        }
    }
    // 合并后这条命令要覆盖「最早起点 → 最新终态」：before 保持本条的起点不动，
    // after 接上新命令的终态。写成 m_before = geometry->m_before 会把起点挪到中间态，
    // 连续 nudge 的撤销就此回不到原位、重做也停在中间。
    m_after = geometry->m_after;
    setText(geometry->text());
    return true;
}

void GeometryCommand::Apply(const ItemPlacementList& geometry)
{
    // 位移小的（拖动、方向键微调）走包围框快速路径：全场景内容包围框要 50ms 上下，
    // 松手 / 按住方向键时每一次都重算会明显发黏。
    constexpr qreal FAST_EXTENT_MAX_SHIFT = 600.0;
    qreal maxShift = 0.0;
    QList<CanvasItem*> touched;
    touched.reserve(geometry.size());
    for (const ItemPlacement& entry : geometry) {
        if (!entry.item) {
            continue;
        }
        const QPointF oldPos = entry.item->pos();
        const QSizeF oldSize = entry.item->ContentSize();
        maxShift = qMax(maxShift, QLineF(oldPos, entry.pos).length());
        maxShift = qMax(maxShift,
                        qMax(qAbs(oldSize.width() - entry.size.width()), qAbs(oldSize.height() - entry.size.height())));
        entry.item->setPos(entry.pos);
        entry.item->SetContentSize(entry.size);
        touched.append(entry.item);
    }
    if (m_scene) {
        if (maxShift <= FAST_EXTENT_MAX_SHIFT) {
            m_scene->UpdateSceneExtentForItems(touched);
        } else {
            m_scene->UpdateSceneExtent();
        }
        m_scene->update();
    }
}

PolygonPathCommand::PolygonPathCommand(CanvasScene* scene, PolygonItem* item, const PolygonPathState& before,
                                       const PolygonPathState& after, const QString& text)
    : m_scene(scene), m_item(item), m_before(before), m_after(after)
{
    setText(text);
}

void PolygonPathCommand::undo()
{
    Apply(m_before);
}

void PolygonPathCommand::redo()
{
    Apply(m_after);
}

void PolygonPathCommand::Apply(const PolygonPathState& state)
{
    if (!m_item) {
        return;
    }
    m_item->ApplyPathState(state);
    if (m_scene) {
        m_scene->UpdateSceneExtent();
        m_scene->update();
    }
}

GroupCommand::GroupCommand(CanvasScene* scene, const QList<CanvasItem*>& items, const QList<int>& before,
                           const QList<int>& after, const QString& text, const GroupState& groupsBefore,
                           const GroupState& groupsAfter)
    : m_scene(scene), m_before(before), m_after(after), m_groupsBefore(groupsBefore), m_groupsAfter(groupsAfter)
{
    setText(text);
    for (CanvasItem* item : items) {
        m_items.append(QPointer<CanvasItem>(item));
    }
}

void GroupCommand::undo()
{
    Apply(m_before, m_groupsBefore);
}

void GroupCommand::redo()
{
    Apply(m_after, m_groupsAfter);
}

void GroupCommand::Apply(const QList<int>& groupIds, const GroupState& groups)
{
    if (!m_scene) {
        return;
    }
    QList<CanvasItem*> items;
    items.reserve(m_items.size());
    for (const QPointer<CanvasItem>& item : std::as_const(m_items)) {
        if (item) {
            items.append(item.data());
        }
    }
    m_scene->ApplyGroupIds(items, groupIds);
    m_scene->ApplyGroupRecords(groups);
}

GroupRenameCommand::GroupRenameCommand(CanvasScene* scene, int groupId, const QString& before, const QString& after,
                                       const QString& text)
    : m_scene(scene), m_groupId(groupId), m_before(before), m_after(after)
{
    setText(text);
}

void GroupRenameCommand::undo()
{
    Apply(m_before);
}

void GroupRenameCommand::redo()
{
    Apply(m_after);
}

void GroupRenameCommand::Apply(const QString& name)
{
    if (!m_scene || m_groupId <= 0) {
        return;
    }
    QHash<int, QString> names = m_scene->GroupNames();
    if (name.trimmed().isEmpty()) {
        names.remove(m_groupId);
    } else {
        names.insert(m_groupId, name);
    }
    m_scene->ApplyGroupNames(names);
}

StrokeSmoothCommand::StrokeSmoothCommand(CanvasScene* scene, const QList<LineAbstractItem*>& items,
                                         const QList<LineAbstractItem::GeometryState>& before,
                                         const QList<LineAbstractItem::GeometryState>& after, const QString& text,
                                         const QList<QPointF>& beforeKnots, const QList<QPointF>& afterKnots)
    : m_scene(scene), m_before(before), m_after(after), m_beforeKnots(beforeKnots), m_afterKnots(afterKnots)
{
    setText(text);
    for (LineAbstractItem* item : items) {
        m_items.append(QPointer<LineAbstractItem>(item));
    }
}

void StrokeSmoothCommand::undo()
{
    Apply(m_before);
}

void StrokeSmoothCommand::redo()
{
    Apply(m_after);
}

void StrokeSmoothCommand::Apply(const QList<LineAbstractItem::GeometryState>& states)
{
    if (states.size() != m_items.size()) {
        return;
    }
    for (int i = 0; i < m_items.size(); ++i) {
        if (m_items.at(i)) {
            m_items.at(i)->ApplyGeometryState(states.at(i));
        }
    }
    if (m_scene) {
        m_scene->UpdateSceneExtent();
        m_scene->update();
    }
}

ArrowBindingCommand::ArrowBindingCommand(CanvasScene* scene, const QList<LineAbstractItem*>& items,
                                         const QList<ArrowBindingState>& before, const QList<ArrowBindingState>& after,
                                         const QString& text)
    : m_scene(scene), m_before(before), m_after(after)
{
    setText(text);
    for (LineAbstractItem* item : items) {
        m_items.append(QPointer<LineAbstractItem>(item));
    }
}

void ArrowBindingCommand::undo()
{
    Apply(m_before);
}

void ArrowBindingCommand::redo()
{
    Apply(m_after);
}

void ArrowBindingCommand::Apply(const QList<ArrowBindingState>& states)
{
    if (states.size() != m_items.size()) {
        return;
    }
    for (int i = 0; i < m_items.size(); ++i) {
        LineAbstractItem* item = m_items.at(i);
        if (!item) {
            continue;
        }
        item->SetStartBinding(states.at(i).start);
        item->SetEndBinding(states.at(i).end);
        item->update();
    }
    if (m_scene) {
        m_scene->update();
    }
}

BackgroundCommand::BackgroundCommand(CanvasScene* scene, const CanvasBackground& before, const CanvasBackground& after,
                                     const QString& text)
    : m_scene(scene), m_before(before), m_after(after)
{
    setText(text);
}

void BackgroundCommand::undo()
{
    if (m_scene) {
        m_scene->SetCanvasBackground(m_before);
    }
}

void BackgroundCommand::redo()
{
    if (m_scene) {
        m_scene->SetCanvasBackground(m_after);
    }
}

CanvasSizeCommand::CanvasSizeCommand(CanvasScene* scene, const QRectF& before, const QRectF& after, const QString& text)
    : m_scene(scene), m_before(before), m_after(after)
{
    setText(text);
}

void CanvasSizeCommand::undo()
{
    if (m_scene) {
        m_scene->ApplyCanvasRect(m_before);
    }
}

void CanvasSizeCommand::redo()
{
    if (m_scene) {
        m_scene->ApplyCanvasRect(m_after);
    }
}

ItemStackCommand::ItemStackCommand(CanvasScene* scene, const ItemStackList& before, const ItemStackList& after,
                                   const QString& text)
    : m_scene(scene), m_before(before), m_after(after)
{
    setText(text);
}

void ItemStackCommand::undo()
{
    if (m_scene) {
        m_scene->ApplyItemStack(m_before);
    }
}

void ItemStackCommand::redo()
{
    if (m_scene) {
        m_scene->ApplyItemStack(m_after);
    }
}

TextItemCommand::TextItemCommand(CanvasScene* scene, TextItem* item, const TextItemState& before,
                                 const TextItemState& after, const QString& text)
    : m_scene(scene), m_item(item), m_before(before), m_after(after)
{
    setText(text);
}

void TextItemCommand::undo()
{
    if (m_scene && m_item) {
        m_scene->ApplyTextState(m_item, m_before);
    }
}

void TextItemCommand::redo()
{
    if (m_scene && m_item) {
        m_scene->ApplyTextState(m_item, m_after);
    }
}

LayerStateCommand::LayerStateCommand(CanvasScene* scene, const LayerStackState& before, const LayerStackState& after,
                                     const QString& text)
    : m_scene(scene), m_before(before), m_after(after)
{
    setText(text);
}

void LayerStateCommand::undo()
{
    if (m_scene) {
        m_scene->ApplyLayerState(m_before);
    }
}

void LayerStateCommand::redo()
{
    if (m_scene) {
        m_scene->ApplyLayerState(m_after);
    }
}

// 透明度对图形、笔画、文字、图片等所有图元都生效。
// 属性表命令：一次编辑把同一组属性值写回所有目标图元，只占一条撤销记录。
// 替代原先按图元类型分拆的样式命令，读写都走 Properties()/PropertyValue()/SetPropertyValue()。
ItemPropertyCommand::ItemPropertyCommand(CanvasScene* scene, const QList<CanvasItem*>& items,
                                         const QList<QMap<PropertyKey, QVariant>>& before,
                                         const QList<QMap<PropertyKey, QVariant>>& after, const QString& text)
    : m_scene(scene), m_before(before), m_after(after)
{
    setText(text);
    for (CanvasItem* item : items) {
        m_items.append(QPointer<CanvasItem>(item));
    }
}

ItemFlagsCommand::ItemFlagsCommand(CanvasScene* scene, const QList<ItemFlagState>& before,
                                   const QList<ItemFlagState>& after, const QString& text)
    : m_scene(scene), m_before(before), m_after(after)
{
    setText(text);
}

void ItemFlagsCommand::undo()
{
    Apply(m_before);
}

void ItemFlagsCommand::redo()
{
    Apply(m_after);
}

void ItemFlagsCommand::Apply(const QList<ItemFlagState>& states)
{
    for (const ItemFlagState& state : states) {
        if (!state.item) {
            continue;
        }
        state.item->SetLocked(state.locked);
        state.item->SetLink(state.link);
    }
    if (m_scene) {
        m_scene->update();
    }
}
void ItemPropertyCommand::undo()
{
    Apply(m_before);
}

void ItemPropertyCommand::redo()
{
    Apply(m_after);
}

QString ItemPropertyCommand::LogDetail(bool reverse) const
{
    if (m_before.isEmpty() || m_after.isEmpty()) {
        return {};
    }
    QStringList parts;
    bool lineOnly = !m_items.isEmpty();
    for (const QPointer<CanvasItem>& item : m_items) {
        if (!item || !dynamic_cast<const LineAbstractItem*>(item.data())) {
            lineOnly = false;
            break;
        }
    }
    const int count = qMin(m_before.size(), m_after.size());
    for (int index = 0; index < count; ++index) {
        const QMap<PropertyKey, QVariant>& oldValues = reverse ? m_after.at(index) : m_before.at(index);
        const QMap<PropertyKey, QVariant>& newValues = reverse ? m_before.at(index) : m_after.at(index);
        for (auto it = newValues.constBegin(); it != newValues.constEnd(); ++it) {
            const auto oldIt = oldValues.constFind(it.key());
            const QVariant oldValue = oldIt == oldValues.constEnd() ? QVariant() : oldIt.value();
            if (oldIt != oldValues.constEnd() && SamePropertyValue(oldValue, it.value())) {
                continue;
            }
            if (lineOnly && it.key().IsCommon()) {
                const ItemProperty property = it.key().CommonProperty();
                // 线条的主状态是端点 / 长度 / 角度；包围盒位置、尺寸与旋转是派生值，
                // 再由属性命令写一遍只会和端点位移重复。
                if (property == ItemProperty::POSITION || property == ItemProperty::SIZE ||
                    property == ItemProperty::ROTATION) {
                    continue;
                }
            }
            const QString part = QStringLiteral("%1 %2->%3")
                                     .arg(PropertyLabel(it.key()), LogPropertyValue(it.key(), oldValue),
                                          LogPropertyValue(it.key(), it.value()));
            if (!parts.contains(part)) {
                parts.append(part);
            }
        }
    }
    if (m_items.size() > 1) {
        parts.append(QStringLiteral("%1 items").arg(m_items.size()));
    }
    return parts.join(QStringLiteral(", "));
}

void ItemPropertyCommand::Apply(const QList<QMap<PropertyKey, QVariant>>& states)
{
    // 先换层、再定层内高度，最后写位置/尺寸与其余属性；避免换层时先按旧层归一化高度。
    // 文字正文会重算自然尺寸，先写正文/字体，再回放位置与尺寸。
    static const QList<PropertyKey> ORDER = {
        ItemProperty::LAYER,      ItemProperty::HEIGHT,   ItemProperty::TEXT_CONTENT, ItemProperty::TEXT_FONT,
        ItemProperty::TEXT_COLOR, ItemProperty::POSITION, ItemProperty::SIZE,         ItemProperty::ROTATION};
    ItemStackList stack;
    for (int index = 0; index < m_items.size() && index < states.size(); ++index) {
        CanvasItem* item = m_items.at(index);
        if (!item) {
            continue;
        }
        const QMap<PropertyKey, QVariant>& values = states.at(index);
        for (const PropertyKey& property : ORDER) {
            const auto it = values.constFind(property);
            if (it != values.constEnd()) {
                item->SetPropertyValueByKey(property, it.value());
            }
        }
        for (auto it = values.constBegin(); it != values.constEnd(); ++it) {
            if (!ORDER.contains(it.key())) {
                item->SetPropertyValueByKey(it.key(), it.value());
            }
        }
        if (values.contains(ItemProperty::LAYER) && values.contains(ItemProperty::HEIGHT)) {
            stack.append({item, item->LayerId(), item->ZOrder()});
        }
    }
    if (!m_scene) {
        return;
    }
    if (stack.isEmpty()) {
        m_scene->update();
    } else {
        m_scene->ApplyItemStack(stack);
    }
}
namespace {

QString LogText(const QString& text, int limit = 24)
{
    QString value = text.simplified();
    if (value.size() > limit) {
        value = value.left(limit) + QStringLiteral("...");
    }
    return value.isEmpty() ? QStringLiteral("empty") : value;
}

QVector<QPointF> GeometryKnots(const LineAbstractItem::GeometryState& state)
{
    if (state.hasDot) {
        return {state.dotCenter};
    }
    return CurveGeometry::Knots(state.segments);
}

qreal PolylineLength(const QVector<QPointF>& knots)
{
    qreal length = 0.0;
    for (int i = 1; i < knots.size(); ++i) {
        length += QLineF(knots.at(i - 1), knots.at(i)).length();
    }
    return length;
}

QString DescribeLineGeometryChange(const LineAbstractItem::GeometryState& before,
                                   const LineAbstractItem::GeometryState& after)
{
    const QVector<QPointF> oldKnots = GeometryKnots(before);
    const QVector<QPointF> newKnots = GeometryKnots(after);
    if (oldKnots.isEmpty() || newKnots.isEmpty()) {
        return {};
    }
    QStringList parts;
    if (oldKnots.size() != newKnots.size()) {
        parts.append(QStringLiteral("nodes %1->%2").arg(oldKnots.size()).arg(newKnots.size()));
    }
    if (oldKnots.size() >= 2 && newKnots.size() >= 2) {
        const qreal oldLength = PolylineLength(oldKnots);
        const qreal newLength = PolylineLength(newKnots);
        if (!qFuzzyCompare(oldLength + 1.0, newLength + 1.0)) {
            parts.append(QStringLiteral("length %1->%2").arg(LogNumber(oldLength), LogNumber(newLength)));
        }
        const QPointF oldLocalStart = oldKnots.constFirst();
        const QPointF oldLocalEnd = oldKnots.constLast();
        const QPointF newLocalStart = newKnots.constFirst();
        const QPointF newLocalEnd = newKnots.constLast();
        const qreal oldAngle =
            qRadiansToDegrees(qAtan2(oldLocalEnd.y() - oldLocalStart.y(), oldLocalEnd.x() - oldLocalStart.x()));
        const qreal newAngle =
            qRadiansToDegrees(qAtan2(newLocalEnd.y() - newLocalStart.y(), newLocalEnd.x() - newLocalStart.x()));
        if (!qFuzzyCompare(oldAngle + 1.0, newAngle + 1.0)) {
            parts.append(QStringLiteral("angle %1deg->%2deg").arg(LogNumber(oldAngle), LogNumber(newAngle)));
        }
    }
    return parts.join(QStringLiteral(", "));
}

QString DescribeTextStateChange(const TextItemState& before, const TextItemState& after)
{
    QStringList parts;
    if (before.text != after.text) {
        parts.append(QStringLiteral("text \"%1\"->\"%2\"").arg(LogText(before.text), LogText(after.text)));
    }
    if (before.font != after.font) {
        const auto fontText = [](const QFont& font) {
            return QStringLiteral("%1 %2pt").arg(font.family()).arg(LogNumber(font.pointSizeF()));
        };
        parts.append(QStringLiteral("font %1->%2").arg(fontText(before.font), fontText(after.font)));
    }
    if (before.color != after.color) {
        parts.append(QStringLiteral("text color %1->%2").arg(LogColor(before.color), LogColor(after.color)));
    }
    if (before.pos != after.pos) {
        parts.append(QStringLiteral("position (%1,%2)->(%3,%4)")
                         .arg(LogNumber(before.pos.x()), LogNumber(before.pos.y()), LogNumber(after.pos.x()),
                              LogNumber(after.pos.y())));
    }
    if (before.size != after.size) {
        parts.append(QStringLiteral("size %1x%2->%3x%4")
                         .arg(LogNumber(before.size.width()), LogNumber(before.size.height()),
                              LogNumber(after.size.width()), LogNumber(after.size.height())));
    }
    return parts.join(QStringLiteral(", "));
}

QString BackgroundTypeLabel(BackgroundType type)
{
    switch (type) {
    case BackgroundType::NONE:
        return QStringLiteral("none");
    case BackgroundType::COLOR:
        return QStringLiteral("color");
    case BackgroundType::IMAGE:
        return QStringLiteral("image");
    }
    return QStringLiteral("unknown");
}

QString DescribeLayerStackChange(const LayerStackState& before, const LayerStackState& after)
{
    QStringList parts;
    QSet<int> ids;
    for (const CanvasLayer& layer : before.layers) {
        ids.insert(layer.id);
    }
    for (const CanvasLayer& layer : after.layers) {
        ids.insert(layer.id);
    }
    for (int id : ids) {
        const auto oldIt = std::find_if(before.layers.cbegin(), before.layers.cend(),
                                        [id](const CanvasLayer& layer) { return layer.id == id; });
        const auto newIt = std::find_if(after.layers.cbegin(), after.layers.cend(),
                                        [id](const CanvasLayer& layer) { return layer.id == id; });
        if (oldIt == before.layers.cend()) {
            parts.append(QStringLiteral("add layer #%1").arg(newIt->id));
        } else if (newIt == after.layers.cend()) {
            parts.append(QStringLiteral("remove layer #%1").arg(oldIt->id));
        } else {
            if (oldIt->name != newIt->name) {
                parts.append(QStringLiteral("layer #%1 name \"%2\"->\"%3\"").arg(id).arg(oldIt->name, newIt->name));
            }
            if (oldIt->visible != newIt->visible) {
                parts.append(QStringLiteral("layer #%1 visible %2->%3")
                                 .arg(id)
                                 .arg(oldIt->visible ? QStringLiteral("yes") : QStringLiteral("no"),
                                      newIt->visible ? QStringLiteral("yes") : QStringLiteral("no")));
            }
            if (oldIt->locked != newIt->locked) {
                parts.append(QStringLiteral("layer #%1 locked %2->%3")
                                 .arg(id)
                                 .arg(oldIt->locked ? QStringLiteral("yes") : QStringLiteral("no"),
                                      newIt->locked ? QStringLiteral("yes") : QStringLiteral("no")));
            }
        }
    }
    if (before.activeLayerId != after.activeLayerId) {
        parts.append(QStringLiteral("active layer #%1->#%2").arg(before.activeLayerId).arg(after.activeLayerId));
    }
    return parts.join(QStringLiteral(", "));
}

} // namespace

QString GroupCommand::LogDetail(bool reverse) const
{
    const QList<int>& oldIds = reverse ? m_after : m_before;
    const QList<int>& newIds = reverse ? m_before : m_after;
    if (oldIds.isEmpty() || newIds.isEmpty()) {
        return {};
    }
    QStringList parts;
    for (int i = 0; i < oldIds.size() && i < newIds.size(); ++i) {
        if (oldIds.at(i) == newIds.at(i)) {
            continue;
        }
        const QString oldGroup =
            oldIds.at(i) == 0 ? QStringLiteral("none") : QStringLiteral("group #%1").arg(oldIds.at(i));
        const QString newGroup =
            newIds.at(i) == 0 ? QStringLiteral("none") : QStringLiteral("group #%1").arg(newIds.at(i));
        parts.append(QStringLiteral("group %1->%2").arg(oldGroup, newGroup));
        break;
    }
    if (parts.isEmpty()) {
        return {};
    }
    if (m_items.size() > 1) {
        parts.append(QStringLiteral("%1 items").arg(m_items.size()));
    }
    return parts.join(QStringLiteral(", "));
}

QString GroupRenameCommand::LogDetail(bool reverse) const
{
    const QString oldName = reverse ? m_after : m_before;
    const QString newName = reverse ? m_before : m_after;
    return oldName == newName ? QString() : QStringLiteral("group name \"%1\"->\"%2\"").arg(oldName, newName);
}

QString BackgroundCommand::LogDetail(bool reverse) const
{
    const CanvasBackground& before = reverse ? m_after : m_before;
    const CanvasBackground& after = reverse ? m_before : m_after;
    if (before == after) {
        return {};
    }
    QStringList parts;
    if (before.type != after.type) {
        parts.append(QStringLiteral("background type %1->%2")
                         .arg(BackgroundTypeLabel(before.type), BackgroundTypeLabel(after.type)));
    }
    if (before.color != after.color) {
        parts.append(QStringLiteral("background color %1->%2").arg(LogColor(before.color), LogColor(after.color)));
    }
    if (before.mode != after.mode) {
        parts.append(QStringLiteral("background mode %1->%2")
                         .arg(BackgroundModeToString(before.mode), BackgroundModeToString(after.mode)));
    }
    if (before.image.isNull() != after.image.isNull() ||
        (!before.image.isNull() && before.image.toImage() != after.image.toImage())) {
        parts.append(QStringLiteral("background image %1->%2")
                         .arg(before.image.isNull()
                                  ? QStringLiteral("none")
                                  : QStringLiteral("%1x%2").arg(before.image.width()).arg(before.image.height()),
                              after.image.isNull()
                                  ? QStringLiteral("none")
                                  : QStringLiteral("%1x%2").arg(after.image.width()).arg(after.image.height())));
    }
    return parts.join(QStringLiteral(", "));
}

QString CanvasSizeCommand::LogDetail(bool reverse) const
{
    const QRectF before = reverse ? m_after : m_before;
    const QRectF after = reverse ? m_before : m_after;
    if (qFuzzyCompare(before.width() + 1.0, after.width() + 1.0) &&
        qFuzzyCompare(before.height() + 1.0, after.height() + 1.0)) {
        return {};
    }
    return QStringLiteral("canvas size %1x%2->%3x%4")
        .arg(LogNumber(before.width()), LogNumber(before.height()), LogNumber(after.width()),
             LogNumber(after.height()));
}

QString ItemStackCommand::LogDetail(bool reverse) const
{
    const ItemStackList& before = reverse ? m_after : m_before;
    const ItemStackList& after = reverse ? m_before : m_after;
    QStringList parts;
    for (int i = 0; i < before.size() && i < after.size(); ++i) {
        if (!before.at(i).item || !after.at(i).item || before.at(i).item != after.at(i).item) {
            continue;
        }
        if (before.at(i).layerId != after.at(i).layerId) {
            parts.append(QStringLiteral("layer #%1->#%2").arg(before.at(i).layerId).arg(after.at(i).layerId));
        }
        if (before.at(i).height != after.at(i).height) {
            parts.append(QStringLiteral("height in layer %1->%2").arg(before.at(i).height).arg(after.at(i).height));
        }
    }
    if (parts.isEmpty()) {
        return {};
    }
    if (before.size() > 1) {
        parts.append(QStringLiteral("%1 items").arg(before.size()));
    }
    return parts.join(QStringLiteral(", "));
}

QString TextItemCommand::LogDetail(bool reverse) const
{
    return DescribeTextStateChange(reverse ? m_after : m_before, reverse ? m_before : m_after);
}

QString TextContainerCommand::LogDetail(bool reverse) const
{
    const QString oldUid = reverse ? m_afterUid : m_beforeUid;
    const QString newUid = reverse ? m_beforeUid : m_afterUid;
    QStringList parts;
    if (oldUid != newUid) {
        parts.append(QStringLiteral("container %1->%2")
                         .arg(oldUid.isEmpty() ? QStringLiteral("none") : oldUid,
                              newUid.isEmpty() ? QStringLiteral("none") : newUid));
    }
    const QString stateChange =
        DescribeTextStateChange(reverse ? m_afterState : m_beforeState, reverse ? m_beforeState : m_afterState);
    if (!stateChange.isEmpty()) {
        parts.append(stateChange);
    }
    return parts.join(QStringLiteral(", "));
}

QString ConvertItemCommand::LogDetail(bool reverse) const
{
    const CanvasItem* before = reverse ? m_after : m_before;
    const CanvasItem* after = reverse ? m_before : m_after;
    if (!before || !after || before->Kind() == after->Kind()) {
        return {};
    }
    return QStringLiteral("type %1->%2").arg(before->LogTypeName(), after->LogTypeName());
}

QString LineRouteCommand::LogDetail(bool reverse) const
{
    const int beforeRoute = reverse ? m_afterRoute : m_beforeRoute;
    const int afterRoute = reverse ? m_beforeRoute : m_afterRoute;
    const auto routeName = [](int route) {
        return route == static_cast<int>(StraightLineItem::RouteMode::ORTHOGONAL) ? QStringLiteral("orthogonal")
                                                                                  : QStringLiteral("direct");
    };
    QStringList parts;
    if (beforeRoute != afterRoute) {
        parts.append(QStringLiteral("route %1->%2").arg(routeName(beforeRoute), routeName(afterRoute)));
    }
    const QString geometry = DescribeLineGeometryChange(reverse ? m_afterGeometry : m_beforeGeometry,
                                                        reverse ? m_beforeGeometry : m_afterGeometry);
    if (!geometry.isEmpty()) {
        parts.append(geometry);
    }
    return parts.join(QStringLiteral(", "));
}

QString MirrorCommand::LogDetail(bool reverse) const
{
    const QList<MirrorItemState>& before = reverse ? m_after : m_before;
    const QList<MirrorItemState>& after = reverse ? m_before : m_after;
    QStringList parts;
    for (int i = 0; i < before.size() && i < after.size(); ++i) {
        if (!before.at(i).item || before.at(i).item != after.at(i).item) {
            continue;
        }
        if (before.at(i).flipX != after.at(i).flipX) {
            parts.append(QStringLiteral("horizontal flip %1->%2")
                             .arg(before.at(i).flipX ? QStringLiteral("on") : QStringLiteral("off"),
                                  after.at(i).flipX ? QStringLiteral("on") : QStringLiteral("off")));
        }
        if (before.at(i).flipY != after.at(i).flipY) {
            parts.append(QStringLiteral("vertical flip %1->%2")
                             .arg(before.at(i).flipY ? QStringLiteral("on") : QStringLiteral("off"),
                                  after.at(i).flipY ? QStringLiteral("on") : QStringLiteral("off")));
        }
        if (before.at(i).pos != after.at(i).pos) {
            parts.append(QStringLiteral("position (%1,%2)->(%3,%4)")
                             .arg(LogNumber(before.at(i).pos.x()), LogNumber(before.at(i).pos.y()),
                                  LogNumber(after.at(i).pos.x()), LogNumber(after.at(i).pos.y())));
        }
        if (before.at(i).rotation != after.at(i).rotation) {
            parts.append(QStringLiteral("rotation %1deg->%2deg")
                             .arg(LogNumber(before.at(i).rotation), LogNumber(after.at(i).rotation)));
        }
        if (!parts.isEmpty()) {
            break;
        }
    }
    return parts.join(QStringLiteral(", "));
}

QString StrokeSmoothCommand::LogDetail(bool reverse) const
{
    const QList<LineAbstractItem::GeometryState>& before = reverse ? m_after : m_before;
    const QList<LineAbstractItem::GeometryState>& after = reverse ? m_before : m_after;
    if (before.isEmpty() || after.isEmpty()) {
        return {};
    }
    QString detail = DescribeLineGeometryChange(before.constFirst(), after.constFirst());
    const QList<QPointF>& oldKnots = reverse ? m_afterKnots : m_beforeKnots;
    const QList<QPointF>& newKnots = reverse ? m_beforeKnots : m_afterKnots;
    if (oldKnots.size() == newKnots.size() && oldKnots.size() >= 2) {
        int changed = 0;
        QStringList positions;
        for (int i = 0; i < oldKnots.size(); ++i) {
            if (oldKnots.at(i) == newKnots.at(i)) {
                continue;
            }
            ++changed;
            if (changed > 3) {
                continue;
            }
            const QString label = i == 0 ? QStringLiteral("start point")
                                         : (i == oldKnots.size() - 1 ? QStringLiteral("end point")
                                                                     : QStringLiteral("knot #%1").arg(i + 1));
            positions.append(QStringLiteral("%1 (%2,%3)->(%4,%5)")
                                 .arg(label, LogNumber(oldKnots.at(i).x()), LogNumber(oldKnots.at(i).y()),
                                      LogNumber(newKnots.at(i).x()), LogNumber(newKnots.at(i).y())));
        }
        if (changed > 3) {
            positions.append(QStringLiteral("%1 node positions changed").arg(changed));
        }
        if (!positions.isEmpty()) {
            if (!detail.isEmpty()) {
                detail += QStringLiteral(", ");
            }
            detail += positions.join(QStringLiteral(", "));
        }
    }
    if (before.size() > 1) {
        if (!detail.isEmpty()) {
            detail += QStringLiteral(", ");
        }
        detail += QStringLiteral("%1 lines").arg(before.size());
    }
    return detail;
}

QString ArrowBindingCommand::LogDetail(bool reverse) const
{
    const QList<ArrowBindingState>& before = reverse ? m_after : m_before;
    const QList<ArrowBindingState>& after = reverse ? m_before : m_after;
    if (before.isEmpty() || after.isEmpty()) {
        return {};
    }
    const auto target = [](const QJsonObject& binding) {
        const QString uid = binding.value(QStringLiteral("elementId")).toString();
        return uid.isEmpty() ? QStringLiteral("none") : uid;
    };
    QStringList parts;
    if (target(before.constFirst().start) != target(after.constFirst().start)) {
        parts.append(QStringLiteral("start binding %1->%2")
                         .arg(target(before.constFirst().start), target(after.constFirst().start)));
    }
    if (target(before.constFirst().end) != target(after.constFirst().end)) {
        parts.append(
            QStringLiteral("end binding %1->%2").arg(target(before.constFirst().end), target(after.constFirst().end)));
    }
    if (parts.isEmpty()) {
        return {};
    }
    if (before.size() > 1) {
        parts.append(QStringLiteral("%1 lines").arg(before.size()));
    }
    return parts.join(QStringLiteral(", "));
}

QString LayerStateCommand::LogDetail(bool reverse) const
{
    return DescribeLayerStackChange(reverse ? m_after : m_before, reverse ? m_before : m_after);
}

ItemAnimationCommand::ItemAnimationCommand(CanvasScene* scene, CanvasItem* item, const animation::Clip& before,
                                           const animation::Clip& after, const QString& text)
    : QUndoCommand(text), m_scene(scene), m_item(item), m_before(before), m_after(after)
{
}

void ItemAnimationCommand::undo()
{
    Apply(m_before);
}

void ItemAnimationCommand::redo()
{
    Apply(m_after);
}

void ItemAnimationCommand::Apply(const animation::Clip& clip)
{
    CanvasItem* item = m_item;
    if (!item || !m_scene) {
        return;
    }
    item->SetAnimation(clip);
    // 轨道变了，live 必须按当前滑杆时刻重新对齐：否则撤销打帧后画面停在已删除的帧上。
    animation::ApplyPoseAt(item, clip, m_scene->AnimationTime());
    emit m_scene->AnimationChanged();
    m_scene->update();
}

QString ItemAnimationCommand::LogDetail(bool reverse) const
{
    const animation::Clip& clip = reverse ? m_before : m_after;
    return QStringLiteral("t=%1; pos %2, rotation %3, opacity %4")
        .arg(m_scene ? m_scene->AnimationTime() : 0.0, 0, 'f', 3)
        .arg(clip.FrameCount(animation::Prop::POS))
        .arg(clip.FrameCount(animation::Prop::ROTATION))
        .arg(clip.FrameCount(animation::Prop::OPACITY));
}

CanvasLoopCommand::CanvasLoopCommand(CanvasScene* scene, bool before, bool after, const QString& text)
    : QUndoCommand(text), m_scene(scene), m_before(before), m_after(after)
{
}

void CanvasLoopCommand::undo()
{
    if (!m_scene) {
        return;
    }
    m_scene->SetAnimationLoop(m_before);
    emit m_scene->AnimationChanged();
}

void CanvasLoopCommand::redo()
{
    if (!m_scene) {
        return;
    }
    m_scene->SetAnimationLoop(m_after);
    emit m_scene->AnimationChanged();
}

QString CanvasLoopCommand::LogDetail(bool reverse) const
{
    return QStringLiteral("loop=%1").arg((reverse ? m_before : m_after) ? QStringLiteral("on") : QStringLiteral("off"));
}
