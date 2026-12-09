#include "scene/CanvasScene.h"

#include "app/LifecycleLog.h"
#include "items/CanvasItem.h"
#include "scene/Commands.h"
#include "scene/SceneConstants.h"

#include <QStringList>
#include <QUndoStack>
#include <QUuid>
#include <algorithm>

namespace {
// 新建 / 删除命令已经由 AttachItem / DetachItem 写过图元生命周期，不再重复一条“编辑”。
QString CommandLogAction(const QUndoCommand* command)
{
    if (dynamic_cast<const GeometryCommand*>(command)) {
        return QStringLiteral("Move or resize");
    }
    if (dynamic_cast<const RotationCommand*>(command)) {
        return QStringLiteral("Rotate");
    }
    if (dynamic_cast<const TextItemCommand*>(command)) {
        return QStringLiteral("Edit text");
    }
    if (dynamic_cast<const TextContainerCommand*>(command)) {
        return QStringLiteral("Edit text container");
    }
    if (dynamic_cast<const StrokeSmoothCommand*>(command)) {
        return QStringLiteral("Edit line");
    }
    if (dynamic_cast<const LineRouteCommand*>(command)) {
        return QStringLiteral("Change line route");
    }
    if (dynamic_cast<const ItemPropertyCommand*>(command)) {
        return QStringLiteral("Change property");
    }
    if (dynamic_cast<const ArrowBindingCommand*>(command)) {
        return QStringLiteral("Change arrow binding");
    }
    if (dynamic_cast<const MirrorCommand*>(command)) {
        return QStringLiteral("Flip");
    }
    if (dynamic_cast<const ConvertItemCommand*>(command)) {
        return QStringLiteral("Convert item");
    }
    if (dynamic_cast<const GroupCommand*>(command)) {
        return QStringLiteral("Group items");
    }
    if (dynamic_cast<const GroupRenameCommand*>(command)) {
        return QStringLiteral("Rename group");
    }
    if (dynamic_cast<const BackgroundCommand*>(command)) {
        return QStringLiteral("Change background");
    }
    if (dynamic_cast<const CanvasSizeCommand*>(command)) {
        return QStringLiteral("Resize canvas");
    }
    if (dynamic_cast<const ItemStackCommand*>(command)) {
        return QStringLiteral("Change stacking");
    }
    if (dynamic_cast<const LayerStateCommand*>(command)) {
        return QStringLiteral("Edit layers");
    }
    if (command && command->childCount() > 0) {
        // 宏命令取第一个有明确动作的子命令，避免一律写成 "Edit"。
        for (int i = 0; i < command->childCount(); ++i) {
            const QString action = CommandLogAction(command->child(i));
            if (action != QStringLiteral("Edit")) {
                return action;
            }
        }
    }
    return QStringLiteral("Edit");
}

bool IsLifecycleOnlyCommand(const QUndoCommand* command)
{
    if (dynamic_cast<const AddItemCommand*>(command) || dynamic_cast<const RemoveItemsCommand*>(command)) {
        return true;
    }
    if (!command || command->childCount() == 0) {
        return false;
    }
    // 删除带绑定箭头的图形时，宏里会多一条“解除绑定”；它仍属于删除生命周期，
    // 不应再产生一条独立的编辑日志。
    bool hasRemove = false;
    for (int i = 0; i < command->childCount(); ++i) {
        const QUndoCommand* child = command->child(i);
        if (dynamic_cast<const RemoveItemsCommand*>(child)) {
            hasRemove = true;
            continue;
        }
        if (!dynamic_cast<const ArrowBindingCommand*>(child)) {
            hasRemove = false;
            break;
        }
    }
    if (hasRemove) {
        return true;
    }
    for (int i = 0; i < command->childCount(); ++i) {
        if (!IsLifecycleOnlyCommand(command->child(i))) {
            return false;
        }
    }
    return true;
}

// 只从命令自带的 before/after 快照里取真正变化的属性；宏命令把子命令的变更拼起来。
QString CommandLogDetail(const QUndoCommand* command, bool reverse)
{
    if (!command) {
        return {};
    }
    if (const auto* geometry = dynamic_cast<const GeometryCommand*>(command)) {
        return geometry->LogDetail(reverse);
    }
    if (const auto* rotation = dynamic_cast<const RotationCommand*>(command)) {
        return rotation->LogDetail(reverse);
    }
    if (const auto* property = dynamic_cast<const ItemPropertyCommand*>(command)) {
        return property->LogDetail(reverse);
    }
    if (const auto* text = dynamic_cast<const TextItemCommand*>(command)) {
        return text->LogDetail(reverse);
    }
    if (const auto* container = dynamic_cast<const TextContainerCommand*>(command)) {
        return container->LogDetail(reverse);
    }
    if (const auto* route = dynamic_cast<const LineRouteCommand*>(command)) {
        return route->LogDetail(reverse);
    }
    if (const auto* smooth = dynamic_cast<const StrokeSmoothCommand*>(command)) {
        return smooth->LogDetail(reverse);
    }
    if (const auto* binding = dynamic_cast<const ArrowBindingCommand*>(command)) {
        return binding->LogDetail(reverse);
    }
    if (const auto* mirror = dynamic_cast<const MirrorCommand*>(command)) {
        return mirror->LogDetail(reverse);
    }
    if (const auto* convert = dynamic_cast<const ConvertItemCommand*>(command)) {
        return convert->LogDetail(reverse);
    }
    if (const auto* group = dynamic_cast<const GroupCommand*>(command)) {
        return group->LogDetail(reverse);
    }
    if (const auto* rename = dynamic_cast<const GroupRenameCommand*>(command)) {
        return rename->LogDetail(reverse);
    }
    if (const auto* background = dynamic_cast<const BackgroundCommand*>(command)) {
        return background->LogDetail(reverse);
    }
    if (const auto* canvasSize = dynamic_cast<const CanvasSizeCommand*>(command)) {
        return canvasSize->LogDetail(reverse);
    }
    if (const auto* stack = dynamic_cast<const ItemStackCommand*>(command)) {
        return stack->LogDetail(reverse);
    }
    if (const auto* layers = dynamic_cast<const LayerStateCommand*>(command)) {
        return layers->LogDetail(reverse);
    }
    QStringList parts;
    for (int i = 0; i < command->childCount(); ++i) {
        const QString detail = CommandLogDetail(command->child(i), reverse);
        if (!detail.isEmpty() && !parts.contains(detail)) {
            parts.append(detail);
        }
    }
    return parts.join(QStringLiteral(", "));
}
} // namespace

CanvasScene::CanvasScene(QObject* parent) : QGraphicsScene(parent)
{
    m_canvasUid = QUuid::createUuid().toString(QUuid::WithoutBraces);
    m_layerDomain.Reset();
    m_layerDomain.SetLayers({{BackgroundLayerId, scene_constants::BACKGROUND_LAYER_NAME, true, true},
                             {scene_constants::FIRST_USER_LAYER_ID,
                              scene_constants::DefaultLayerName(scene_constants::FIRST_USER_LAYER_ID), true, false}});
    m_layerDomain.SetActiveLayerId(scene_constants::FIRST_USER_LAYER_ID);

    setBackgroundBrush(Qt::NoBrush);
    setItemIndexMethod(QGraphicsScene::BspTreeIndex);
    setStickyFocus(true);
    // 选择变化会改写选中黄色轮廓的范围；整场景重绘一次，避免 cosmetic 笔宽
    // 超出图元自身 update 区域留下残影。
    connect(this, &QGraphicsScene::selectionChanged, this, [this]() {
        if (m_deferDepth > 0) {
            m_deferredSelectionChanged = true;
            return;
        }
        RefreshSelectionOrder();
        update();
    });
    UpdateSceneExtent();
}

void CanvasScene::SetCanvasUid(const QString& uid)
{
    const QString trimmed = uid.trimmed();
    m_canvasUid = trimmed.isEmpty() ? QUuid::createUuid().toString(QUuid::WithoutBraces) : trimmed;
}

QList<CanvasItem*> CanvasScene::SelectionOrder() const
{
    QList<CanvasItem*> order;
    order.reserve(m_selectionOrder.size());
    for (const QPointer<CanvasItem>& item : m_selectionOrder) {
        if (item) {
            order.append(item.data());
        }
    }
    return order;
}

void CanvasScene::RefreshSelectionOrder()
{
    QSet<CanvasItem*> current;
    const QList<CanvasItem*> selected = SelectedCanvasItems();
    for (CanvasItem* item : selected) {
        current.insert(item);
    }
    for (int i = m_selectionOrder.size() - 1; i >= 0; --i) {
        if (!m_selectionOrder.at(i) || !current.contains(m_selectionOrder.at(i).data())) {
            m_selectionOrder.removeAt(i);
        }
    }
    QSet<CanvasItem*> known;
    for (int i = 0; i < m_selectionOrder.size(); ++i) {
        if (m_selectionOrder.at(i)) {
            known.insert(m_selectionOrder.at(i).data());
        }
    }
    // 同一批新选中（框选 / 全选）按叠放自下而上追加，满足剪除与合并
    // “以最底层为底”的口径；selectedItems() 自带顺序不保证叠放次序，
    // 所以这里显式按 zValue 排序。逐个 Shift 点选每批只有一件，点击先后不变。
    QList<CanvasItem*> batch;
    for (CanvasItem* item : selected) {
        if (!known.contains(item)) {
            batch.append(item);
        }
    }
    std::stable_sort(batch.begin(), batch.end(),
                     [](const CanvasItem* a, const CanvasItem* b) { return a->zValue() < b->zValue(); });
    for (CanvasItem* item : std::as_const(batch)) {
        m_selectionOrder.append(item);
    }
}

void CanvasScene::ForgetItem(CanvasItem* item)
{
    for (int i = m_selectionOrder.size() - 1; i >= 0; --i) {
        if (m_selectionOrder.at(i).data() == item) {
            m_selectionOrder.removeAt(i);
        }
    }
}

CanvasScene::~CanvasScene()
{
    // 场景销毁时 Qt 会逐一析构图元；选中图元被析构会发出 selectionChanged，
    // 而槽内扫描排序缓存会触碰同批析构中图元的 QPointer 观测数据——此阶段
    // 数据已不可靠。先断开信号并清空缓存，再交由基类清理图元。
    disconnect(this, &QGraphicsScene::selectionChanged, this, nullptr);
    m_selectionOrder.clear();
    ClearOrphans();
}

void CanvasScene::SetUndoStack(QUndoStack* stack)
{
    if (m_undoStack) {
        disconnect(m_undoStack, nullptr, this, nullptr);
    }
    m_undoStack = stack;
    if (m_undoStack) {
        // 撤销/重做只恢复被编辑的图元；绑定箭头与容器文字是派生位置，
        // 每次栈位置变化后按当前几何重算，避免停在旧位置。
        connect(m_undoStack, &QUndoStack::indexChanged, this, [this](int index) {
            SyncDerivedGeometry();
            const int previous = m_lastUndoIndex;
            m_lastUndoIndex = index;
            if (index == previous || !m_undoStack) {
                return;
            }
            const QUndoCommand* commandObject =
                index > previous ? m_undoStack->command(index - 1) : m_undoStack->command(index);
            // 清零（打开 / 新建文档）时栈内已无命令，command(0) 是空指针：它不是一次编辑，
            // 不记日志。旧实现把它当普通命令，写出一条 detail 为空的幽灵 Undo。
            if (!commandObject || IsLifecycleOnlyCommand(commandObject)) {
                return;
            }
            const bool undoing = index < previous;
            const QString change = CommandLogDetail(commandObject, undoing);
            QString detail = change;
            const QList<CanvasItem*> selected = SelectedCanvasItems();
            if (!selected.isEmpty()) {
                QStringList names;
                for (int i = 0; i < selected.size() && i < 3; ++i) {
                    const CanvasItem* item = selected.at(i);
                    QString name = item->Uid();
                    if (item->HasCustomName()) {
                        name += QStringLiteral(" \"%1\"").arg(item->Name());
                    }
                    names.append(name);
                }
                if (selected.size() > 3) {
                    names.append(QStringLiteral("+%1 more").arg(selected.size() - 3));
                }
                if (!change.isEmpty()) {
                    detail += QStringLiteral("; ");
                }
                detail += selected.size() == 1 ? QStringLiteral("item=%1").arg(names.constFirst())
                                               : QStringLiteral("items: %1").arg(names.join(QStringLiteral(", ")));
            }
            LifecycleLog::LogEdit(LogUid(), m_logLabel,
                                  undoing ? QStringLiteral("Undo") : CommandLogAction(commandObject), detail);
        });
    }
    m_lastUndoIndex = m_undoStack ? m_undoStack->index() : 0;
}

void CanvasScene::SetMode(ToolMode mode)
{
    if (m_mode == mode) {
        return;
    }

    if (m_mode == ToolMode::EDIT && mode != ToolMode::ANIMATION) {
        // 离开编辑模式通常清空选中；但转进动画模式必须保留——动画卡的三属性行靠它。
        clearSelection();
    }

    m_mode = mode;
    // 暂停态的可写性随模式变：动画模式 → 动画暂停（可写）；其它 → 预览暂停（只读）。
    m_previewPaused = m_playbackActive && !m_playing && mode != ToolMode::ANIMATION;
    UpdateItemFlags();
    update();
    emit modeChanged(mode);
}

void CanvasScene::SetPlaybackRunning(bool run)
{
    m_playbackActive = true;
    m_playing = run;
    m_previewPaused = !run && m_mode != ToolMode::ANIMATION;
    UpdateItemFlags();
}

void CanvasScene::LeavePlayback()
{
    m_playbackActive = false;
    m_playing = false;
    m_previewPaused = false;
    UpdateItemFlags();
}

void CanvasScene::ResetDocument()
{
    if (m_undoStack) {
        m_undoStack->clear();
    }
    // 清栈后索引与"上一条已记日志的命令"都归零，换文件后第一条编辑不会被当成撤销。
    m_lastUndoIndex = 0;

    clear();
    ClearOrphans();
    m_itemByUid.clear();
    m_selectionOrder.clear();
    m_background = CanvasBackground();
    m_layerDomain.Reset();
    m_layerDomain.SetLayers({{BackgroundLayerId, scene_constants::BACKGROUND_LAYER_NAME, true, true},
                             {scene_constants::FIRST_USER_LAYER_ID,
                              scene_constants::DefaultLayerName(scene_constants::FIRST_USER_LAYER_ID), true, false}});
    m_layerDomain.SetActiveLayerId(scene_constants::FIRST_USER_LAYER_ID);
    m_groups.Reset();
    m_canvasOrigin = QPointF(0.0, 0.0);
    m_exporting = false;
    UpdateSceneExtent();
    update();
    emit layersChanged();
    emit activeLayerChanged(m_layerDomain.ActiveLayerId());
    emit contentChanged();
    emit backgroundChanged();
}

void CanvasScene::ClearOrphans()
{
    qDeleteAll(m_orphans);
    m_orphans.clear();
}

void CanvasScene::ReleaseOrphan(CanvasItem* item)
{
    if (!item || item->scene() == this) {
        return;
    }
    if (!m_orphans.removeOne(item)) {
        // 既不在场景里也不在孤儿表：可能是别的场景 / 已释放的对象，直接忽略。
        return;
    }
    delete item;
}
