#include "app/LifecycleLog.h"
#include "items/CanvasItem.h"
#include "items/lines/AngleItem.h"
#include "items/lines/ArcItem.h"
#include "items/lines/BraceItem.h"
#include "items/lines/CurveItem.h"
#include "items/lines/LineAbstractItem.h"
#include "items/lines/SineItem.h"
#include "items/lines/StraightLineItem.h"
#include "items/polygon/PolygonItem.h"
#include "items/shapes/ShapeAbstractItem.h"
#include "items/shapes/ShapeFactory.h"
#include "items/text/TextItem.h"
#include "scene/CanvasScene.h"
#include "scene/Commands.h"
#include "scene/SceneConstants.h"

#include <QHash>
#include <QJsonObject>
#include <QPointer>
#include <QSet>
#include <QUndoStack>
#include <algorithm>
#include <utility>

namespace {

// 删除图形时把指向它的箭头绑定清空；和删除命令放在同一条宏里，撤销能一起恢复。
class ClearArrowBindingsCommand : public QUndoCommand {
  public:
    ClearArrowBindingsCommand(CanvasScene* scene, const QList<LineAbstractItem*>& lines, const QString& text)
        : QUndoCommand(text), m_scene(scene)
    {
        for (LineAbstractItem* line : lines) {
            m_lines.append(line);
            m_before.append({line->StartBinding(), line->EndBinding()});
            m_after.append({QJsonObject(), QJsonObject()});
        }
    }

    void undo() override { Apply(m_before); }
    void redo() override { Apply(m_after); }

  private:
    struct Bindings {
        QJsonObject start;
        QJsonObject end;
    };

    void Apply(const QList<Bindings>& bindings)
    {
        for (int i = 0; i < m_lines.size() && i < bindings.size(); ++i) {
            if (!m_lines.at(i)) {
                continue;
            }
            m_lines.at(i)->SetStartBinding(bindings.at(i).start);
            m_lines.at(i)->SetEndBinding(bindings.at(i).end);
            m_lines.at(i)->update();
        }
        if (m_scene) {
            m_scene->update();
        }
    }

    CanvasScene* m_scene = nullptr;
    QList<QPointer<LineAbstractItem>> m_lines;
    QList<Bindings> m_before;
    QList<Bindings> m_after;
};

} // namespace

void CanvasScene::BeginDeferredUpdates()
{
    ++m_deferDepth;
}

void CanvasScene::EndDeferredUpdates()
{
    if (m_deferDepth <= 0) {
        return;
    }
    if (--m_deferDepth > 0) {
        return;
    }
    const bool contentTouched = m_deferredContentChanged;
    const bool selectionTouched = m_deferredSelectionChanged;
    if (!contentTouched && !selectionTouched) {
        return;
    }
    m_deferredContentChanged = false;
    m_deferredSelectionChanged = false;
    // 批量结束即丢弃索引，下一次批量按当时的图元集合重新建表，避免增量维护出错。
    m_deferredIndexReady = false;
    m_deferredUsedHeights.clear();
    m_deferredMaxHeights.clear();
    m_deferredNameIndex = ItemNameService::NameIndex();
    // 全选 / 框选上千件时，逐件 setSelected 每次都重建一次选中表是平方级；
    // 推迟到最后按当前选中集合重排一次即可。
    if (selectionTouched) {
        RefreshSelectionOrder();
    }
    if (contentTouched) {
        UpdateSceneExtent();
    }
    update();
    if (contentTouched) {
        emit contentChanged();
    }
    emit DeferredUpdatesFinished();
}

CanvasScene::DeferredUpdateScope::DeferredUpdateScope(CanvasScene* scene) : m_scene(scene)
{
    if (m_scene) {
        m_scene->BeginDeferredUpdates();
    }
}

CanvasScene::DeferredUpdateScope::~DeferredUpdateScope()
{
    if (m_scene) {
        m_scene->EndDeferredUpdates();
    }
}

void CanvasScene::EnsureDeferredIndexes(const CanvasItem* except)
{
    if (m_deferredIndexReady) {
        return;
    }
    m_deferredIndexReady = true;
    const QList<CanvasItem*> items = CanvasItems();
    m_deferredNameIndex.Rebuild(items, except);
    m_deferredUsedHeights.clear();
    m_deferredMaxHeights.clear();
    for (CanvasItem* other : items) {
        if (!other || other == except) {
            continue;
        }
        m_deferredUsedHeights[other->LayerId()].insert(other->ZOrder());
        int& maximum = m_deferredMaxHeights[other->LayerId()];
        maximum = qMax(maximum, other->ZOrder());
    }
}

int CanvasScene::NextDeferredHeight(int layerId, const QSet<int>& used) const
{
    const int maxHeight = scene_constants::MAX_ITEM_HEIGHT;
    const int aboveTop = m_deferredMaxHeights.value(layerId, 0) + 1;
    if (aboveTop <= maxHeight && !used.contains(aboveTop)) {
        return aboveTop;
    }
    for (int height = 0; height <= maxHeight; ++height) {
        if (!used.contains(height)) {
            return height;
        }
    }
    return -1;
}

void CanvasScene::AttachItem(CanvasItem* item)
{
    if (!item) {
        return;
    }

    m_orphans.removeAll(item);
    const bool newlyAttached = item->scene() != this;
    if (newlyAttached) {
        addItem(item);
    }
    if (!item->Uid().isEmpty()) {
        m_itemByUid.insert(item->Uid(), item);
    }

    if (!HasLayer(item->LayerId()) || item->LayerId() == BackgroundLayerId) {
        item->SetLayerId(m_layerDomain.ActiveLayerId());
    }
    const bool deferred = m_deferDepth > 0;
    if (deferred) {
        EnsureDeferredIndexes(item);
        QSet<int>& used = m_deferredUsedHeights[item->LayerId()];
        if (item->ZOrder() < 0 || item->ZOrder() > scene_constants::MAX_ITEM_HEIGHT || used.contains(item->ZOrder())) {
            const int height = NextDeferredHeight(item->LayerId(), used);
            item->SetZOrder(height >= 0 ? height : 0);
        }
        used.insert(item->ZOrder());
        int& maximum = m_deferredMaxHeights[item->LayerId()];
        maximum = qMax(maximum, item->ZOrder());
    } else if (item->ZOrder() < 0 || item->ZOrder() > scene_constants::MAX_ITEM_HEIGHT ||
               HeightUsedByOther(item->LayerId(), item->ZOrder(), item)) {
        const int height = NextHeight(item->LayerId());
        item->SetZOrder(height >= 0 ? height : 0);
    }
    const QString existingName = item->CustomName().trimmed();
    if (deferred) {
        // 批量挂载用索引查重，逐件线性扫描会把导入变回平方级。
        if (existingName.isEmpty()) {
            item->SetName(m_deferredNameIndex.Unique(item->TypeDisplayName()));
        } else if (!m_deferredNameIndex.IsAvailable(existingName)) {
            item->SetName(m_deferredNameIndex.UniqueFor(existingName));
        }
        m_deferredNameIndex.Insert(item->Name());
    } else if (existingName.isEmpty()) {
        item->SetName(UniqueItemName(item->TypeDisplayName(), item));
    } else if (!IsItemNameAvailable(existingName, item)) {
        item->SetName(UniqueItemNameFor(existingName, item));
    }
    ApplyItemStacking(item);
    ApplyItemInteraction(item);
    if (newlyAttached) {
        LifecycleLog::LogItem(LogUid(), m_logLabel, QStringLiteral("Create"), *item);
    }

    if (m_deferDepth > 0) {
        m_deferredContentChanged = true;
    } else {
        UpdateSceneExtent();
        update();
        emit contentChanged();
    }
}

void CanvasScene::RemoveItemsWithUndo(const QList<CanvasItem*>& items)
{
    // 锁定图元可以选中查看但不能删：与 DeleteSelected 同一口径。
    QList<CanvasItem*> targets;
    targets.reserve(items.size());
    for (CanvasItem* item : items) {
        if (item && item->scene() == this && IsItemEditable(item)) {
            targets.append(item);
        }
    }
    if (targets.isEmpty()) {
        return;
    }
    if (!m_undoStack) {
        for (CanvasItem* item : std::as_const(targets)) {
            DetachItem(item);
        }
        return;
    }
    m_undoStack->push(new RemoveItemsCommand(this, targets, tr("Delete item")));
}

void CanvasScene::DetachItem(CanvasItem* item)
{
    if (!item) {
        return;
    }

    if (item->scene() == this) {
        removeItem(item);
        LifecycleLog::LogItem(LogUid(), m_logLabel, QStringLiteral("Destroy"), *item);
    }
    if (!item->Uid().isEmpty()) {
        m_itemByUid.remove(item->Uid());
    }
    if (!m_orphans.contains(item)) {
        m_orphans.append(item);
    }
    item->setSelected(false);

    if (m_deferDepth > 0) {
        if (m_deferredIndexReady) {
            m_deferredNameIndex.Remove(item->Name());
            m_deferredUsedHeights[item->LayerId()].remove(item->ZOrder());
        }
        m_deferredContentChanged = true;
    } else {
        UpdateSceneExtent();
        update();
        emit contentChanged();
    }
}

void CanvasScene::DeleteSelected()
{
    QList<CanvasItem*> selected;
    const QList<QGraphicsItem*> graphicsSelection = selectedItems();
    for (QGraphicsItem* graphicsItem : graphicsSelection) {
        if (auto* item = qgraphicsitem_cast<CanvasItem*>(graphicsItem)) {
            // 锁定的图元可以选中查看，但不参与删除。
            if (IsItemEditable(item)) {
                selected.append(item);
            }
        }
    }
    if (selected.isEmpty()) {
        return;
    }

    // 容器文字跟着容器一起删：只选中容器时把归属它的文字补进同一条撤销记录，
    // 避免留下指向已删除容器的孤立文字。
    QSet<QString> containerUids;
    for (CanvasItem* item : std::as_const(selected)) {
        if (item->Category() == ItemCategory::SHAPE) {
            containerUids.insert(item->Uid());
        }
    }
    if (!containerUids.isEmpty()) {
        for (CanvasItem* item : CanvasItems()) {
            TextItem* text = dynamic_cast<TextItem*>(item);
            if (text && !text->isSelected() && containerUids.contains(text->ContainerUid())) {
                selected.append(text);
            }
        }
    }

    // 指向被删图形的箭头：清空绑定但保留箭头本身，和删除动作放在同一条撤销宏里。
    QList<LineAbstractItem*> boundArrows;
    if (!containerUids.isEmpty()) {
        for (CanvasItem* item : CanvasItems()) {
            LineAbstractItem* line = dynamic_cast<LineAbstractItem*>(item);
            if (!line || selected.contains(static_cast<CanvasItem*>(line))) {
                continue;
            }
            const QString startTarget = line->StartBinding().value(QStringLiteral("elementId")).toString();
            const QString endTarget = line->EndBinding().value(QStringLiteral("elementId")).toString();
            if (containerUids.contains(startTarget) || containerUids.contains(endTarget)) {
                boundArrows.append(line);
            }
        }
    }

    if (m_undoStack) {
        if (boundArrows.isEmpty()) {
            m_undoStack->push(new RemoveItemsCommand(this, selected, tr("Delete item")));
        } else {
            m_undoStack->beginMacro(tr("Delete item"));
            m_undoStack->push(new RemoveItemsCommand(this, selected, tr("Delete item")));
            m_undoStack->push(new ClearArrowBindingsCommand(this, boundArrows, tr("Unbind arrow")));
            m_undoStack->endMacro();
        }
    } else {
        for (CanvasItem* item : selected) {
            DetachItem(item);
        }
    }
}

int CanvasScene::DuplicateSelectedItems()
{
    if (m_mode != ToolMode::EDIT) {
        return 0;
    }

    QList<CanvasItem*> sources;
    for (CanvasItem* item : SelectedCanvasItems()) {
        if (item && IsItemEditable(item)) {
            sources.append(item);
        }
    }
    if (sources.isEmpty()) {
        return 0;
    }

    // 只有在整组成员都被复制时，副本才重新组成一个新组；只复制组内单个图元
    // 时副本保持未分组，避免副本和原组意外联动。
    QHash<int, QList<CanvasItem*>> groupMembers;
    for (CanvasItem* item : CanvasItems()) {
        if (item->GroupId() > 0) {
            groupMembers[item->GroupId()].append(item);
        }
    }
    QHash<int, int> selectedGroupCounts;
    for (CanvasItem* source : sources) {
        if (source->GroupId() > 0) {
            ++selectedGroupCounts[source->GroupId()];
        }
    }
    QHash<int, int> copyGroupIds;
    QHash<QString, QString> uidRemap;
    const GroupState groupsBefore = GroupSnapshot();
    GroupState groupsAfter = groupsBefore;

    QList<CanvasItem*> copies;
    QSet<QString> reservedNames;
    for (CanvasItem* source : sources) {
        CanvasItem* copy = CreateItemForJson(source->ToJson());
        if (!copy) {
            continue;
        }
        copy->FromJson(source->ToJson());
        // 与粘贴同一条规则：副本换新 uid，旧 uid 记下来供绑定 / 容器引用改写。
        const QString sourceUid = source->Uid();
        copy->AssignNewUid();
        if (!sourceUid.isEmpty()) {
            uidRemap.insert(sourceUid, copy->Uid());
        }
        copy->SetGroupId(0);

        const int sourceGroupId = source->GroupId();
        if (sourceGroupId > 0 && selectedGroupCounts.value(sourceGroupId) == groupMembers.value(sourceGroupId).size() &&
            groupMembers.value(sourceGroupId).size() >= 2) {
            if (!copyGroupIds.contains(sourceGroupId)) {
                const int newGroupId = m_groups.NextId();
                copyGroupIds.insert(sourceGroupId, newGroupId);
                // 新组也要有名字：旧实现只发 id 不登记组名，图层面板里副本组是空名。
                const QString suggested = SuggestGroupName(GroupName(sourceGroupId));
                QString groupName = suggested;
                for (int n = 2; !IsGroupNameAvailable(groupName) || groupsAfter.names.values().contains(groupName);
                     ++n) {
                    groupName = QStringLiteral("%1 %2").arg(suggested).arg(n);
                }
                groupsAfter.names.insert(newGroupId, groupName);
            }
            copy->SetGroupId(copyGroupIds.value(sourceGroupId));
        }

        // 副本与原图元完全重叠会让用户以为没有复制成功，统一向右下错开一点。
        copy->setPos(source->pos() + QPointF(20.0, 20.0));

        const QString sourceName = source->CustomName().trimmed();
        if (sourceName.isEmpty()) {
            copy->SetName(QString());
        } else {
            const QString copyName = UniqueItemNameFor(sourceName, copy, reservedNames);
            copy->SetName(copyName);
            reservedNames.insert(copyName.toCaseFolded());
        }
        copies.append(copy);
    }
    if (copies.isEmpty()) {
        return 0;
    }

    // 父组也一起复制时，子组副本挂到父组副本下，层级结构跟原组一致；父组没复制就自成最外层。
    for (auto it = copyGroupIds.cbegin(); it != copyGroupIds.cend(); ++it) {
        const int parentCopy = copyGroupIds.value(ParentGroup(it.key()));
        if (parentCopy > 0) {
            groupsAfter.parents.insert(it.value(), parentCopy);
        }
    }

    // 箭头绑定与容器文字引用改指到副本：只换 uid 不改引用，复制出来的箭头仍指回原图元。
    RemapCopiedReferences(copies, uidRemap);

    AddItemsWithUndo(copies, tr("Duplicate selected items"), groupsBefore, groupsAfter);
    clearSelection();
    DeferredUpdateScope selectScope(this);
    for (CanvasItem* copy : copies) {
        if (IsItemEditable(copy)) {
            copy->setSelected(true);
        }
    }
    UpdateSceneExtent();
    update();
    emit contentChanged();
    return copies.size();
}

void CanvasScene::AddItemsWithUndo(const QList<CanvasItem*>& items, const QString& text, const GroupState& groupsBefore,
                                   const GroupState& groupsAfter)
{
    if (items.isEmpty()) {
        return;
    }

    if (!HasLayer(m_layerDomain.ActiveLayerId())) {
        EnsureLayerState();
    }

    // 整批挂载共用一次包围框重算与重绘通知；撤销栈里的逐件 AddItemCommand
    // 也落在同一个作用域内，批量导入不再按件数平方级刷新。
    DeferredUpdateScope scope(this);

    // Repair any externally supplied duplicate heights before reserving new
    // slots. Every layer must expose exactly one item per height value.
    NormalizeAllHeights();

    // Assign the active layer and a unique height before the items are
    // attached, so a multi-image drop keeps the same top-to-bottom order it
    // had when it was created.
    QHash<int, QSet<int>> usedHeights;
    QHash<int, int> nextHeights;
    const QList<CanvasItem*> existing = CanvasItems();
    for (const CanvasItem* item : existing) {
        usedHeights[item->LayerId()].insert(item->ZOrder());
    }

    for (CanvasItem* item : items) {
        if (!item) {
            continue;
        }
        if (!HasLayer(item->LayerId()) || item->LayerId() == BackgroundLayerId) {
            item->SetLayerId(m_layerDomain.ActiveLayerId());
        }

        QSet<int>& used = usedHeights[item->LayerId()];
        int height = item->ZOrder();
        if (height < 0 || height > scene_constants::MAX_ITEM_HEIGHT || used.contains(height)) {
            // 每层缓存"下一个可用高度"，批量导入成千上万图元时不再逐件全场景扫一遍。
            int& next = nextHeights[item->LayerId()];
            if (next <= 0) {
                next = qMax(1, NextHeight(item->LayerId()));
            }
            height = next;
            while (height < scene_constants::MAX_ITEM_HEIGHT && used.contains(height)) {
                ++height;
            }
            if (used.contains(height)) {
                height = 0;
            }
            next = qMin(height + 1, scene_constants::MAX_ITEM_HEIGHT);
        }
        item->SetZOrder(qBound(0, height, scene_constants::MAX_ITEM_HEIGHT));
        used.insert(item->ZOrder());
        auto nextIt = nextHeights.find(item->LayerId());
        if (nextIt != nextHeights.end() && nextIt.value() <= item->ZOrder()) {
            nextIt.value() = qMin(item->ZOrder() + 1, scene_constants::MAX_ITEM_HEIGHT);
        }
        if (item->GroupId() > 0) {
            m_groups.ObserveId(item->GroupId());
        }
        ApplyItemStacking(item);
    }

    if (m_undoStack) {
        if (items.size() == 1 && groupsBefore == groupsAfter) {
            m_undoStack->push(new AddItemCommand(this, items.constFirst(), text));
        } else {
            // 整批一条命令：撤销 / 重做都在这条命令内部一次性摘除或挂回，
            // 不再逐件重算包围框（此前宏里每件一条命令，撤销是平方级）。
            m_undoStack->push(new AddItemsCommand(this, items, text, groupsBefore, groupsAfter));
        }
    } else {
        for (CanvasItem* item : items) {
            AttachItem(item);
        }
        if (groupsBefore != groupsAfter) {
            ApplyGroupRecords(groupsAfter);
        }
    }
}

void CanvasScene::CommitNewItem(CanvasItem* item, const QString& text)
{
    if (!item) {
        return;
    }
    // 手绘曲线在起笔时已经 addItem 进场景，收笔提交时 AttachItem 看不到
    // “新挂载”，创建日志会丢；这里补记一次，撤销 / 重做仍由 AttachItem 负责。
    const bool alreadyAttached = item->scene() == this;
    AddItemsWithUndo({item}, text);
    if (alreadyAttached) {
        LifecycleLog::LogItem(LogUid(), m_logLabel, QStringLiteral("Create"), *item);
    }
}

CanvasItem* CanvasScene::CreateItem(const QString& kind, const QString& shapeType) const
{
    // 类型标识只按 kind 建类：线条族五个形态各自一个类，图形 / 多边形 / 文字各一个族。
    if (kind == QStringLiteral("straightline")) {
        return new StraightLineItem();
    }
    if (kind == QStringLiteral("arc")) {
        return new ArcItem();
    }
    if (kind == QStringLiteral("angle")) {
        return new AngleItem();
    }
    if (kind == QStringLiteral("sine")) {
        return new SineItem();
    }
    if (kind == QStringLiteral("freehand")) {
        return new CurveItem();
    }
    if (kind == QStringLiteral("brace")) {
        return new BraceItem();
    }
    if (kind == QStringLiteral("text")) {
        return new TextItem();
    }
    if (kind == QStringLiteral("shape")) {
        return ShapeFactory::Create(ShapeTypeFromString(shapeType));
    }
    if (kind == QStringLiteral("polygon")) {
        return new PolygonItem();
    }
    return nullptr;
}

CanvasItem* CanvasScene::CreateItemForJson(const QJsonObject& json) const
{
    // 旧画布把类型写在 type 里，kind 是 0.1.4 起的键；曲线族改名前的
    // curve / line 也在这里折到新 kind，保证示例画布与自定义模板能直接打开。
    QString kind = json.value(QStringLiteral("kind")).toString();
    if (kind.isEmpty()) {
        kind = json.value(QStringLiteral("type")).toString();
    }
    if (kind == QStringLiteral("curve")) {
        kind = QStringLiteral("freehand");
    } else if (kind == QStringLiteral("line")) {
        kind = QStringLiteral("straightline");
    }
    return CreateItem(kind, json.value(QStringLiteral("shapeType")).toString());
}
int CanvasScene::SetSelectedItemsLocked(bool locked)
{
    return SetItemsLocked(SelectedCanvasItems(), locked);
}

int CanvasScene::SetSelectedItemsLink(const QString& link)
{
    return SetItemsLink(SelectedCanvasItems(), link);
}

int CanvasScene::SetItemsLocked(const QList<CanvasItem*>& items, bool locked)
{
    if (items.isEmpty()) {
        return 0;
    }
    QList<ItemFlagState> before;
    QList<ItemFlagState> after;
    for (CanvasItem* item : items) {
        if (!item || item->scene() != this || item->IsLocked() == locked) {
            continue;
        }
        before.append(ItemFlagState{item, item->IsLocked(), item->Link()});
        after.append(ItemFlagState{item, locked, item->Link()});
    }
    if (after.isEmpty()) {
        return 0;
    }
    const QString text = locked ? tr("Lock items") : tr("Unlock items");
    if (auto* undo = UndoStack()) {
        undo->push(new ItemFlagsCommand(this, before, after, text));
    } else {
        for (const ItemFlagState& state : std::as_const(after)) {
            if (state.item) {
                state.item->SetLocked(state.locked);
            }
        }
    }
    update();
    return after.size();
}

int CanvasScene::SetItemsLink(const QList<CanvasItem*>& items, const QString& link)
{
    const QString trimmed = link.trimmed();
    QList<ItemFlagState> before;
    QList<ItemFlagState> after;
    for (CanvasItem* item : items) {
        if (!item || item->scene() != this || item->Link() == trimmed) {
            continue;
        }
        before.append(ItemFlagState{item, item->IsLocked(), item->Link()});
        after.append(ItemFlagState{item, item->IsLocked(), trimmed});
    }
    if (after.isEmpty()) {
        return 0;
    }
    if (auto* undo = UndoStack()) {
        undo->push(new ItemFlagsCommand(this, before, after, tr("Edit item link")));
    } else {
        for (const ItemFlagState& state : std::as_const(after)) {
            if (state.item) {
                state.item->SetLink(state.link);
            }
        }
    }
    update();
    return after.size();
}
