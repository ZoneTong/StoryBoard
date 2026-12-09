#include "items/CanvasItem.h"
#include "items/CanvasItemVisitor.h"
#include "items/lines/CurveItem.h"
#include "items/lines/LineAbstractItem.h"
#include "items/text/TextItem.h"
#include "scene/CanvasScene.h"
#include "scene/Commands.h"
#include "scene/ItemNameService.h"
#include "scene/ItemTypeConversion.h"
#include "scene/SceneConstants.h"

#include <QLineF>
#include <QSet>
#include <algorithm>
#include <utility>

namespace {

// 曲线简化只属于手绘曲线（含图片线稿）：用 Visitor 定点访问，描线基类不再带能力位。
// apply=false 时只探测“有没有可简化的曲线”，不改几何（用于菜单可用性）。
class CurveSimplifyVisitor : public CanvasItemVisitor {
  public:
    CurveSimplifyVisitor(qreal tolerance, bool apply) : m_tolerance(tolerance), m_apply(apply) {}

    void VisitCurve(CurveItem& curve) override
    {
        if (!curve.CanSimplify()) {
            return;
        }
        m_canSimplify = true;
        if (!m_apply) {
            return;
        }
        const LineAbstractItem::GeometryState before = curve.geometryState();
        if (!curve.SimplifyCurve(m_tolerance)) {
            return;
        }
        m_curves.append(&curve);
        m_before.append(before);
        m_after.append(curve.geometryState());
    }

    bool CanSimplify() const { return m_canSimplify; }
    const QList<CurveItem*>& Curves() const { return m_curves; }
    const QList<LineAbstractItem::GeometryState>& BeforeStates() const { return m_before; }
    const QList<LineAbstractItem::GeometryState>& AfterStates() const { return m_after; }

  private:
    qreal m_tolerance = 2.0;
    bool m_apply = false;
    bool m_canSimplify = false;
    QList<CurveItem*> m_curves;
    QList<LineAbstractItem::GeometryState> m_before;
    QList<LineAbstractItem::GeometryState> m_after;
};

bool NearlyEqual(qreal a, qreal b)
{
    return qAbs(a - b) < 0.01;
}

bool SameGeometry(const ItemPlacement& a, const ItemPlacement& b)
{
    return NearlyEqual(a.pos.x(), b.pos.x()) && NearlyEqual(a.pos.y(), b.pos.y()) &&
           NearlyEqual(a.size.width(), b.size.width()) && NearlyEqual(a.size.height(), b.size.height());
}

} // namespace

QList<CanvasItem*> CanvasScene::CanvasItems() const
{
    QList<CanvasItem*> result;
    const QList<QGraphicsItem*> allItems = items(Qt::AscendingOrder);
    result.reserve(allItems.size());
    for (QGraphicsItem* graphicsItem : allItems) {
        if (auto* item = qgraphicsitem_cast<CanvasItem*>(graphicsItem)) {
            result.append(item);
        }
    }
    return result;
}

int CanvasScene::CanvasItemCount() const
{
    return CanvasItems().size();
}

QList<CanvasItem*> CanvasScene::SelectedCanvasItems() const
{
    QList<CanvasItem*> result;
    const QList<QGraphicsItem*> graphicsItems = selectedItems();
    for (QGraphicsItem* graphicsItem : graphicsItems) {
        if (auto* item = qgraphicsitem_cast<CanvasItem*>(graphicsItem)) {
            result.append(item);
        }
    }
    return result;
}

void CanvasScene::RefreshViewDependentGeometry()
{
    const QList<CanvasItem*> items = CanvasItems();
    for (CanvasItem* item : items) {
        if (item) {
            item->RefreshViewDependentGeometry();
        }
    }
}

bool CanvasScene::CanSmoothSelectedStrokes() const
{
    if (m_mode != ToolMode::EDIT) {
        return false;
    }
    CurveSimplifyVisitor probe(2.0, false);
    for (CanvasItem* item : SelectedCanvasItems()) {
        if (item && IsItemEditable(item)) {
            item->Accept(probe);
            if (probe.CanSimplify()) {
                return true;
            }
        }
    }
    return false;
}

int CanvasScene::SmoothSelectedStrokes(qreal tolerance)
{
    if (m_mode != ToolMode::EDIT) {
        return 0;
    }

    // 参数 0 只关闭“收尾自动平滑”；手动按钮即使在该设置下也执行一次轻量平滑。
    const qreal effectiveTolerance = qMax<qreal>(2.0, tolerance);
    CurveSimplifyVisitor visitor(effectiveTolerance, true);
    for (CanvasItem* item : SelectedCanvasItems()) {
        if (item && IsItemEditable(item)) {
            item->Accept(visitor);
        }
    }
    if (visitor.Curves().isEmpty()) {
        return 0;
    }

    const QList<CurveItem*> curves = visitor.Curves();
    QList<LineAbstractItem*> lines;
    lines.reserve(curves.size());
    for (CurveItem* curve : curves) {
        lines.append(curve);
    }
    if (m_undoStack) {
        m_undoStack->push(new StrokeSmoothCommand(this, lines, visitor.BeforeStates(), visitor.AfterStates(),
                                                  tr("Smooth selected strokes")));
    } else {
        for (int i = 0; i < lines.size(); ++i) {
            lines.at(i)->ApplyGeometryState(visitor.AfterStates().at(i));
        }
        UpdateSceneExtent();
        update();
        emit contentChanged();
    }
    return lines.size();
}

QString CanvasScene::UniqueItemName(const QString& base, const CanvasItem* except) const
{
    return ItemNameService::Unique(CanvasItems(), base, except);
}

bool CanvasScene::IsItemNameAvailable(const QString& name, const CanvasItem* except) const
{
    return ItemNameService::IsAvailable(CanvasItems(), name, except);
}

QString CanvasScene::UniqueItemNameFor(const QString& requested, const CanvasItem* except) const
{
    return ItemNameService::UniqueFor(CanvasItems(), requested, except);
}

QString CanvasScene::UniqueItemNameFor(const QString& requested, const CanvasItem* except,
                                       const QSet<QString>& reserved) const
{
    return ItemNameService::UniqueFor(CanvasItems(), requested, except, reserved);
}

void CanvasScene::AssignAutoItemNames()
{
    ItemNameService::AssignAutoNames(CanvasItems());
}

void CanvasScene::SelectAllItems()
{
    if (m_mode != ToolMode::EDIT) {
        return;
    }
    const QList<CanvasItem*> allItems = CanvasItems();
    DeferredUpdateScope scope(this);
    for (CanvasItem* item : allItems) {
        if (IsItemEditable(item)) {
            item->setSelected(true);
        }
    }
}

void CanvasScene::PushGeometry(const ItemPlacementList& before, const ItemPlacementList& after, const QString& text,
                               const QString& mergeId)
{
    if (before.size() != after.size()) {
        return;
    }

    ItemPlacementList filteredBefore;
    ItemPlacementList filteredAfter;
    // 位移总量决定走快速路径还是全量重算：小幅拖动 / 微调用前者，远距离搬运
    // 仍按内容包围框重算，避免滚动范围一路变大不回收。
    qreal maxShift = 0.0;
    // 动画模式的拖动是"摆当前帧姿势"，不该产生文档级几何命令；只有尺寸变化才值得入栈。
    bool anySizeChanged = false;
    for (int i = 0; i < before.size(); ++i) {
        if (!before.at(i).item || !after.at(i).item) {
            continue;
        }
        if (SameGeometry(before.at(i), after.at(i))) {
            continue;
        }
        filteredBefore.append(before.at(i));
        filteredAfter.append(after.at(i));
        const qreal shift = QLineF(before.at(i).pos, after.at(i).pos).length();
        const qreal sizeShift = qMax(qAbs(before.at(i).size.width() - after.at(i).size.width()),
                                     qAbs(before.at(i).size.height() - after.at(i).size.height()));
        maxShift = qMax(maxShift, qMax(shift, sizeShift));
        anySizeChanged = anySizeChanged || sizeShift > 0.0001;
    }
    if (filteredBefore.isEmpty()) {
        return;
    }

    const bool poseOnly = m_mode == ToolMode::ANIMATION && !anySizeChanged;
    if (poseOnly) {
        // 不压栈：live 已经是拖动结果，这里只补一次位置，防止合并路径留下半截值。
        for (const ItemPlacement& geometry : std::as_const(filteredAfter)) {
            if (geometry.item) {
                geometry.item->setPos(geometry.pos);
            }
        }
        // 动画模式没有 undo 命令来通知面板，姿态本身就是结果：自己喊一声让 X/Y 跟上手指。
        SetPoseEdited();
        emit PoseChanged();
    } else if (m_undoStack) {
        auto* command = new GeometryCommand(this, filteredBefore, filteredAfter, text);
        if (!mergeId.isEmpty()) {
            command->SetMergeId(mergeId);
        }
        m_undoStack->push(command);
    } else {
        for (const ItemPlacement& geometry : std::as_const(filteredAfter)) {
            if (!geometry.item) {
                continue;
            }
            geometry.item->setPos(geometry.pos);
            geometry.item->SetContentSize(geometry.size);
        }
    }

    // 命令自己的 redo() 已经更新过包围框；这里再走一遍快速判断只为覆盖合并路径
    // （nudge 相邻两次被 mergeWith 并成一条时不会重跑 redo）。
    if (maxShift <= 600.0) {
        QList<CanvasItem*> moved;
        moved.reserve(filteredAfter.size());
        for (const ItemPlacement& geometry : std::as_const(filteredAfter)) {
            moved.append(geometry.item);
        }
        UpdateSceneExtentForItems(moved);
    } else {
        UpdateSceneExtent();
    }
}

void CanvasScene::PushRotation(CanvasItem* item, qreal before, qreal after, const QString& text)
{
    if (!item || qAbs(before - after) < 0.0001) {
        return;
    }

    // 动画模式只摆姿势不入栈：旋转没有尺寸分量，整条跳过。
    if (m_mode == ToolMode::ANIMATION) {
        item->SetRotationAngle(after);
        UpdateSceneExtentForItems({item});
        SetPoseEdited();
        emit PoseChanged();
        return;
    }

    if (m_undoStack) {
        m_undoStack->push(new RotationCommand(this, {item}, {before}, {after}, text));
    } else {
        item->SetRotationAngle(after);
    }
    UpdateSceneExtentForItems({item});
}

void CanvasScene::PushGroupRotation(const QList<CanvasItem*>& items, const QList<qreal>& anglesBefore,
                                    const QList<qreal>& anglesAfter, const ItemPlacementList& geometryBefore,
                                    const ItemPlacementList& geometryAfter, const QString& text)
{
    if (items.isEmpty() || anglesBefore.size() != items.size() || anglesAfter.size() != items.size()) {
        return;
    }
    if (m_mode == ToolMode::ANIMATION) {
        for (const ItemPlacement& entry : std::as_const(geometryAfter)) {
            if (entry.item) {
                entry.item->setPos(entry.pos);
                entry.item->SetContentSize(entry.size);
            }
        }
        for (int i = 0; i < items.size(); ++i) {
            if (items.at(i)) {
                items.at(i)->SetRotationAngle(anglesAfter.at(i));
            }
        }
        UpdateSceneExtentForItems(items);
        SetPoseEdited();
        emit PoseChanged();
        return;
    }
    if (m_undoStack) {
        m_undoStack->push(
            new RotationCommand(this, items, anglesBefore, anglesAfter, text, geometryBefore, geometryAfter));
    } else {
        for (const ItemPlacement& entry : std::as_const(geometryAfter)) {
            if (entry.item) {
                entry.item->setPos(entry.pos);
                entry.item->SetContentSize(entry.size);
            }
        }
        for (int i = 0; i < items.size(); ++i) {
            if (items.at(i)) {
                items.at(i)->SetRotationAngle(anglesAfter.at(i));
            }
        }
    }
    UpdateSceneExtentForItems(items);
}

int CanvasScene::RotateSelected(qreal degrees, const QString& commandText)
{
    const QList<CanvasItem*> items = SelectedCanvasItems();
    QList<CanvasItem*> changed;
    QList<qreal> before;
    QList<qreal> after;
    for (CanvasItem* item : items) {
        if (!item || !IsItemEditable(item)) {
            continue;
        }
        const qreal start = item->RotationAngle();
        const qreal target = CanvasItem::NormalizeRotation(start + degrees);
        if (qAbs(start - target) < 0.0001) {
            continue;
        }
        changed.append(item);
        before.append(start);
        after.append(target);
    }
    if (changed.isEmpty()) {
        return 0;
    }

    const QString text = commandText.isEmpty() ? tr("Rotate items") : commandText;
    if (m_undoStack) {
        m_undoStack->push(new RotationCommand(this, changed, before, after, text));
    } else {
        for (int i = 0; i < changed.size(); ++i) {
            changed.at(i)->SetRotationAngle(after.at(i));
        }
    }
    UpdateSceneExtent();
    update();
    return changed.size();
}

int CanvasScene::MirrorSelected(bool horizontal, const QString& commandText)
{
    const QList<CanvasItem*> items = SelectedCanvasItems();
    QRectF box;
    for (const CanvasItem* item : items) {
        if (!item || !IsItemEditable(item)) {
            continue;
        }
        const QRectF bounds = item->mapToScene(item->ContentRect()).boundingRect();
        box = box.isNull() ? bounds : box.united(bounds);
    }
    if (box.isNull()) {
        return 0;
    }

    QList<MirrorItemState> before;
    QList<MirrorItemState> after;
    for (CanvasItem* item : items) {
        if (!item || !IsItemEditable(item)) {
            continue;
        }
        const QPointF origin = item->RotationOrigin();
        QPointF pos = item->pos();
        if (horizontal) {
            // 世界框心 = pos + origin；镜像后新 pos 再减回同一个本地原点。
            pos.setX(2.0 * box.center().x() - pos.x() - 2.0 * origin.x());
        } else {
            pos.setY(2.0 * box.center().y() - pos.y() - 2.0 * origin.y());
        }
        MirrorItemState start;
        start.item = QPointer<CanvasItem>(item);
        start.pos = item->pos();
        start.rotation = item->RotationAngle();
        start.flipX = item->FlipX();
        start.flipY = item->FlipY();
        before.append(start);

        MirrorItemState target = start;
        target.pos = pos;
        // 镜像与旋转的交换律：S∘R(θ) = R(-θ)∘S，所以角度取反、翻转位取反即可等价。
        target.rotation = CanvasItem::NormalizeRotation(-start.rotation);
        if (horizontal) {
            target.flipX = !start.flipX;
        } else {
            target.flipY = !start.flipY;
        }
        after.append(target);
    }
    if (after.isEmpty()) {
        return 0;
    }

    const QString text = commandText.isEmpty() ? tr("Mirror items") : commandText;
    if (m_undoStack) {
        m_undoStack->push(new MirrorCommand(this, before, after, text));
    } else {
        for (const MirrorItemState& state : std::as_const(after)) {
            if (state.item) {
                state.item->setPos(state.pos);
                state.item->SetRotationAngle(state.rotation);
                state.item->SetFlips(state.flipX, state.flipY);
            }
        }
    }
    UpdateSceneExtent();
    update();
    return after.size();
}

CanvasItem* CanvasScene::ConvertItemType(CanvasItem* item, const QString& targetKind)
{
    if (!item || !IsItemEditable(item)) {
        return nullptr;
    }
    const QString type = ItemTypeConversion::TypeOf(item);
    if (type.isEmpty() || type == targetKind) {
        return nullptr;
    }
    CanvasItem* converted = ItemTypeConversion::CreateConverted(item, targetKind);
    if (!converted) {
        return nullptr;
    }
    // 互换是"原地换壳"：新对象从 CanvasItem 默认值出发（layerId=0 / zOrder=-1 / groupId=0），
    // AttachItem 的兜底会把它塞进活动层顶层，看起来就是图元跳层、跳叠放、甚至脱组。
    // 这里把层、层内高度、组归属原样带过去，DetachItem 之后位置正好空着。
    converted->SetLayerId(item->LayerId());
    converted->SetZOrder(item->ZOrder());
    converted->SetGroupId(item->GroupId());
    // 原图元带容器文字：转换是新建对象、uid 变了，文字必须一起改指到新 uid，
    // 否则会留下指向不存在图元的孤儿文字。
    QList<TextItem*> containerTexts;
    for (CanvasItem* canvasItem : CanvasItems()) {
        if (auto* text = dynamic_cast<TextItem*>(canvasItem)) {
            if (text->ContainerUid() == item->Uid()) {
                containerTexts.append(text);
            }
        }
    }
    const QString text = tr("Convert to %1").arg(ItemTypeConversion::DisplayNameOf(targetKind));
    // 备注只记最近一跳：旧类型 → 新类型，不继承上一段历史。
    converted->SetRemark(
        tr("Convert: %1 → %2")
            .arg(ItemTypeConversion::DisplayNameOf(type), ItemTypeConversion::DisplayNameOf(targetKind)));
    if (m_undoStack) {
        // 先 DetachItem 再 AttachItem：AddItemsWithUndo 会重新规划层内高度，互换不该改叠放。
        m_undoStack->push(new ConvertItemCommand(this, item, converted, containerTexts, text));
    } else {
        DetachItem(item);
        AttachItem(converted);
        for (TextItem* containerText : std::as_const(containerTexts)) {
            containerText->SetContainerUid(converted->Uid());
            SyncContainerText(containerText);
        }
        converted->setSelected(true);
    }
    UpdateSceneExtent();
    update();
    return converted;
}
