#include "items/CanvasItem.h"
#include "items/CanvasTypes.h"
#include "items/shapes/ShapeAbstractItem.h"
#include "items/shapes/ShapeFactory.h"
#include "scene/CanvasScene.h"
#include "scene/Commands.h"
#include "selftest/core/SelfTestContext.h"
#include "selftest/core/SelftestEntries.h"

#include <QCoreApplication>
#include <QJsonObject>
#include <QPointF>
#include <QSizeF>
#include <QUndoStack>

namespace {

QString StrText(const char* source)
{
    return QCoreApplication::translate("StoryBoard", source);
}

} // namespace

namespace {

CanvasItem* AddTestRect(CanvasScene& scene, const QPointF& pos, const QSizeF& size, int layerId = -1)
{
    auto* item = ShapeFactory::Create(ShapeType::RECTANGLE);
    item->SetContentSize(size);
    item->setPos(pos);
    if (layerId >= 0) {
        item->SetLayerId(layerId);
    }
    scene.AddItemsWithUndo({item}, QStringLiteral("Add test item"));
    return item;
}

} // namespace

void selftest::RunGroupingModelTests(Context& ctx)
{
    // 失败枚举：非编辑模式 / 少于两个 / 跨层；同层多选可分组。
    {
        CanvasScene scene;
        QUndoStack undo;
        scene.SetUndoStack(&undo);
        scene.ApplyCanvasSize(QSizeF(800.0, 600.0));
        scene.SetMode(ToolMode::EDIT);

        auto* first = AddTestRect(scene, QPointF(80.0, 90.0), QSizeF(90.0, 70.0));
        auto* second = AddTestRect(scene, QPointF(320.0, 260.0), QSizeF(90.0, 70.0));

        GroupFailureReason reason = GroupFailureReason::NONE;
        first->setSelected(true);
        scene.CanGroupSelectedItems(&reason);
        ctx.Check(reason == GroupFailureReason::NOT_ENOUGH_ITEMS,
                  QStringLiteral("Fewer than two items cannot be grouped"));

        scene.AddLayerWithUndo(QStringLiteral("Layer 2"));
        const int secondLayer = scene.Layers().last().id;
        second->SetLayerId(secondLayer);
        first->setSelected(true);
        second->setSelected(true);
        reason = GroupFailureReason::NONE;
        ctx.Check(!scene.CanGroupSelectedItems(&reason) && reason == GroupFailureReason::DIFFERENT_LAYERS,
                  QStringLiteral("Items on different layers cannot be grouped"));
        ctx.Check(scene.GroupSelectedItems(&reason) == 0,
                  QStringLiteral("A cross-layer group attempt leaves no group"));

        second->SetLayerId(first->LayerId());
        reason = GroupFailureReason::NONE;
        const int grouped = scene.GroupSelectedItems(&reason);
        const int groupId = first->GroupId();
        ctx.Check(grouped == 2 && reason == GroupFailureReason::NONE && groupId > 0 && second->GroupId() == groupId,
                  QStringLiteral("Multiple selected items on one layer can be grouped"));

        // 查看模式下不允许分组。
        CanvasScene viewModeScene;
        QUndoStack viewModeUndo;
        viewModeScene.SetUndoStack(&viewModeUndo);
        viewModeScene.SetMode(ToolMode::EDIT);
        auto* viewA = AddTestRect(viewModeScene, QPointF(20.0, 20.0), QSizeF(60.0, 40.0));
        auto* viewB = AddTestRect(viewModeScene, QPointF(120.0, 20.0), QSizeF(60.0, 40.0));
        viewModeScene.SetMode(ToolMode::VIEW);
        viewA->setSelected(true);
        viewB->setSelected(true);
        GroupFailureReason viewReason = GroupFailureReason::NONE;
        ctx.Check(!viewModeScene.CanGroupSelectedItems(&viewReason) && viewReason == GroupFailureReason::NOT_EDIT_MODE,
                  QStringLiteral("No grouping outside edit mode"));
    }

    // 组名唯一、重命名校验与撤销；空组清理。
    {
        CanvasScene scene;
        QUndoStack undo;
        scene.SetUndoStack(&undo);
        scene.ApplyCanvasSize(QSizeF(800.0, 600.0));
        scene.SetMode(ToolMode::EDIT);

        auto* first = AddTestRect(scene, QPointF(80.0, 90.0), QSizeF(90.0, 70.0));
        auto* second = AddTestRect(scene, QPointF(320.0, 260.0), QSizeF(90.0, 70.0));
        first->setSelected(true);
        second->setSelected(true);
        scene.GroupSelectedItems();
        const int groupId = first->GroupId();

        ctx.Check(scene.GroupName(groupId) == StrText("Group %1").arg(1),
                  QStringLiteral("A new group is named group 1"));
        ctx.Check(!scene.IsGroupNameAvailable(StrText("Group %1").arg(1), 0),
                  QStringLiteral("A taken group name is unavailable"));
        ctx.Check(scene.IsGroupNameAvailable(QStringLiteral("Hero"), groupId),
                  QStringLiteral("A free group name is available"));
        ctx.Check(scene.UniqueGroupName(StrText("Group")) == StrText("Group"),
                  QStringLiteral("A free base name is used as is"));

        ctx.Check(scene.RenameGroupWithUndo(groupId, QStringLiteral("Hero")),
                  QStringLiteral("A valid group name can be applied"));
        ctx.Check(scene.GroupName(groupId) == QStringLiteral("Hero"), QStringLiteral("The rename takes effect"));
        ctx.Check(!scene.RenameGroupWithUndo(groupId, QString()), QStringLiteral("An empty name is not committed"));
        ctx.Check(!scene.RenameGroupWithUndo(groupId, QStringLiteral("Hero")),
                  QStringLiteral("A duplicate name is not committed"));

        undo.undo();
        ctx.Check(scene.GroupName(groupId) == StrText("Group %1").arg(1),
                  QStringLiteral("Undo restores the old group name"));
        undo.redo();
        ctx.Check(scene.GroupName(groupId) == QStringLiteral("Hero"),
                  QStringLiteral("Redo restores the new group name"));

        scene.clearSelection();
        first->setSelected(true);
        second->setSelected(true);
        scene.DeleteSelected();
        ctx.Check(scene.GroupIds().isEmpty() && scene.GroupNames().isEmpty(),
                  QStringLiteral("An emptied group is cleaned up"));
    }

    // 组派生查询：成员数、组框、所属图层、整组叶子。
    {
        CanvasScene scene;
        QUndoStack undo;
        scene.SetUndoStack(&undo);
        scene.SetMode(ToolMode::EDIT);

        auto* first = AddTestRect(scene, QPointF(80.0, 90.0), QSizeF(90.0, 70.0));
        auto* second = AddTestRect(scene, QPointF(320.0, 260.0), QSizeF(90.0, 70.0));
        auto* third = AddTestRect(scene, QPointF(200.0, 180.0), QSizeF(80.0, 60.0));
        QList<CanvasItem*> items{first, second, third};

        GroupFailureReason reason = GroupFailureReason::NONE;
        const int groupId = scene.AssignNewGroup(items, &reason);
        ctx.Check(groupId > 0 && reason == GroupFailureReason::NONE, QStringLiteral("Insert-and-group"));
        ctx.Check(scene.MemberCount(groupId) == 3, QStringLiteral("The group holds 3 members"));
        ctx.Check(!scene.GroupBounds(groupId).isNull(), QStringLiteral("The group box is the union of member frames"));
        ctx.Check(scene.GroupLayerId(groupId) == first->LayerId(),
                  QStringLiteral("The group layer comes from its members"));
        ctx.Check(scene.AllLeafItems(groupId).size() == 3, QStringLiteral("All leaf items are present"));

        // 序列化：组名落盘；不写任何组级旋转 / 变换字段。
        const QJsonObject root = scene.ToJson();
        ctx.Check(root.contains(QStringLiteral("groupNames")),
                  QStringLiteral("The group name is saved with the canvas"));
        ctx.Check(!root.contains(QStringLiteral("groupRotation")) && !root.contains(QStringLiteral("groupTransform")),
                  QStringLiteral("Group rotation is not persisted"));

        CanvasScene reloaded;
        ctx.Check(reloaded.FromJson(root), QStringLiteral("The grouped canvas reloads"));
        ctx.Check(reloaded.GroupIds().size() == 1, QStringLiteral("The group record is intact after loading"));
        ctx.Check(reloaded.GroupName(reloaded.GroupIds().first()) == scene.GroupName(groupId),
                  QStringLiteral("The group name survives loading"));

        // 完整整组选中才命中组选框；只选部分成员不命中。
        int selectedGroup = 0;
        scene.clearSelection();
        first->setSelected(true);
        ctx.Check(!scene.SelectionIsCompleteGroup(&selectedGroup),
                  QStringLiteral("A partial selection misses the group box"));
        first->setSelected(true);
        second->setSelected(true);
        third->setSelected(true);
        ctx.Check(scene.SelectionIsCompleteGroup(&selectedGroup) && selectedGroup == groupId,
                  QStringLiteral("A full selection hits the group box"));
    }

    // 旧画布跨层组：载入时清理组关系，图元保留。
    {
        CanvasScene legacy;
        QUndoStack legacyUndo;
        legacy.SetUndoStack(&legacyUndo);
        legacy.SetMode(ToolMode::EDIT);
        auto* left = AddTestRect(legacy, QPointF(20.0, 20.0), QSizeF(60.0, 40.0));
        auto* right = AddTestRect(legacy, QPointF(160.0, 20.0), QSizeF(60.0, 40.0));
        legacy.AddLayerWithUndo(QStringLiteral("Legacy layer"));
        const int legacyLayer2 = legacy.Layers().last().id;
        right->SetLayerId(legacyLayer2);
        left->SetGroupId(1);
        right->SetGroupId(1);

        CanvasScene loaded;
        loaded.FromJson(legacy.ToJson());
        bool stillGrouped = false;
        for (CanvasItem* item : loaded.CanvasItems()) {
            if (item->GroupId() > 0) {
                stillGrouped = true;
            }
        }
        ctx.Check(!stillGrouped, QStringLiteral("A legacy cross-layer group drops its grouping on load"));
    }

    // AssignNewGroup 校验：单个失败、跨层失败、同层成功。
    {
        CanvasScene scene;
        QUndoStack undo;
        scene.SetUndoStack(&undo);
        scene.SetMode(ToolMode::EDIT);
        auto* first = AddTestRect(scene, QPointF(20.0, 20.0), QSizeF(60.0, 40.0));
        auto* second = AddTestRect(scene, QPointF(160.0, 20.0), QSizeF(60.0, 40.0));

        GroupFailureReason reason = GroupFailureReason::NONE;
        ctx.Check(scene.AssignNewGroup({first}, &reason) == 0 && reason == GroupFailureReason::NOT_ENOUGH_ITEMS,
                  QStringLiteral("A single item cannot form a group"));

        scene.AddLayerWithUndo(QStringLiteral("Assign layer"));
        const int otherLayer = scene.Layers().last().id;
        second->SetLayerId(otherLayer);
        ctx.Check(scene.AssignNewGroup({first, second}, &reason) == 0 && reason == GroupFailureReason::DIFFERENT_LAYERS,
                  QStringLiteral("Insert-and-group fails across layers"));

        second->SetLayerId(first->LayerId());
        ctx.Check(scene.AssignNewGroup({first, second}, &reason) > 0 && reason == GroupFailureReason::NONE,
                  QStringLiteral("Insert-and-group works on one layer"));
    }

    // 图层拖拽排序：一条撤销记录可还原；背景层与同下标不动作。
    {
        CanvasScene scene;
        QUndoStack undo;
        scene.SetUndoStack(&undo);
        scene.AddLayerWithUndo(QStringLiteral("Layer A"));
        scene.AddLayerWithUndo(QStringLiteral("Layer B"));
        scene.AddLayerWithUndo(QStringLiteral("Layer C"));

        const QList<CanvasLayer> layers = scene.Layers();
        const int idA = layers.at(1).id;
        const int idB = layers.at(2).id;
        const int idC = layers.at(3).id;

        ctx.Check(scene.MoveLayerToIndexWithUndo(idC, 1), QStringLiteral("A layer drags to the target index"));
        const QList<CanvasLayer> reordered = scene.Layers();
        ctx.Check(reordered.at(1).id == idC && reordered.at(2).id == idA && reordered.at(3).id == idB,
                  QStringLiteral("The layer order is right after the drag"));

        undo.undo();
        const QList<CanvasLayer> restored = scene.Layers();
        ctx.Check(restored.at(1).id == idA && restored.at(2).id == idB && restored.at(3).id == idC,
                  QStringLiteral("Undo restores the layer order"));

        ctx.Check(!scene.MoveLayerToIndexWithUndo(CanvasScene::BackgroundLayerId, 1),
                  QStringLiteral("The background layer cannot be reordered"));
        ctx.Check(!scene.MoveLayerToIndexWithUndo(idA, scene.LayerIndex(idA)),
                  QStringLiteral("An unchanged index does nothing"));
    }

    // §7.5 / D6：组内成员不允许单独换层，整组一起换层才放行，并被拒绝时给出提示。
    {
        CanvasScene scene;
        QUndoStack undo;
        scene.SetUndoStack(&undo);
        scene.ApplyCanvasSize(QSizeF(800.0, 600.0));
        scene.SetMode(ToolMode::EDIT);
        auto* first = AddTestRect(scene, QPointF(80.0, 90.0), QSizeF(90.0, 70.0));
        auto* second = AddTestRect(scene, QPointF(320.0, 260.0), QSizeF(90.0, 70.0));
        const int baseLayer = first->LayerId();
        scene.AddLayerWithUndo(QStringLiteral("Target layer"));
        const int targetLayer = scene.Layers().last().id;

        ctx.Check(scene.CanMoveItemToLayer(first, targetLayer),
                  QStringLiteral("An ungrouped item can move layers on its own"));

        first->setSelected(true);
        second->setSelected(true);
        scene.GroupSelectedItems();
        const int groupId = first->GroupId();
        ctx.Check(groupId > 0 && second->GroupId() == groupId, QStringLiteral("The two items form a group"));

        int hints = 0;
        QObject::connect(&scene, &CanvasScene::statusMessage, &scene, [&hints](const QString&) { ++hints; });

        first->setSelected(true);
        second->setSelected(false);
        ctx.Check(!scene.CanMoveItemToLayer(first, targetLayer),
                  QStringLiteral("A group member cannot move layers alone"));
        ctx.Check(scene.CanMoveItemToLayer(first, baseLayer),
                  QStringLiteral("A member staying on its layer is not a layer move"));
        ctx.Check(!scene.MoveItemToAdjacentLayer(first, 1),
                  QStringLiteral("A move to an adjacent layer is refused just the same"));
        ctx.Check(hints == 1, QStringLiteral("The refusal shows one status bar hint"),
                  QStringLiteral("hints=%1").arg(hints));

        first->setSelected(true);
        second->setSelected(true);
        ctx.Check(scene.CanMoveItemToLayer(first, targetLayer), QStringLiteral("Moving the whole group is allowed"));
    }

    // 删除嵌套组的子组后撤销：组名、成员归属与父组关系必须整体恢复。
    {
        CanvasScene scene;
        QUndoStack undo;
        scene.SetUndoStack(&undo);
        scene.ApplyCanvasSize(QSizeF(900.0, 700.0));
        scene.SetMode(ToolMode::EDIT);

        auto* first = AddTestRect(scene, QPointF(60.0, 80.0), QSizeF(80.0, 60.0));
        auto* second = AddTestRect(scene, QPointF(220.0, 80.0), QSizeF(80.0, 60.0));
        auto* third = AddTestRect(scene, QPointF(380.0, 80.0), QSizeF(80.0, 60.0));
        auto* fourth = AddTestRect(scene, QPointF(540.0, 80.0), QSizeF(80.0, 60.0));

        first->setSelected(true);
        second->setSelected(true);
        scene.GroupSelectedItems();
        const int childGroup = first->GroupId();
        const QString childGroupName = scene.GroupName(childGroup);
        scene.clearSelection();
        third->setSelected(true);
        fourth->setSelected(true);
        scene.GroupSelectedItems();
        const int otherGroup = third->GroupId();

        scene.clearSelection();
        first->setSelected(true);
        third->setSelected(true);
        scene.GroupSelectedItems();
        const int outerGroup = scene.ParentGroup(childGroup);
        const QString outerGroupName = scene.GroupName(outerGroup);
        ctx.Check(outerGroup > 0 && scene.ParentGroup(otherGroup) == outerGroup,
                  QStringLiteral("Nested grouping records parent and child"));

        undo.push(new RemoveItemsCommand(&scene, {first, second}, QStringLiteral("Remove nested group")));
        ctx.Check(scene.GroupName(childGroup).isEmpty() && scene.GroupParents().value(childGroup) == 0,
                  QStringLiteral("Deleting all child members clears the empty group and the parent link"));

        undo.undo();
        ctx.Check(scene.GroupName(childGroup) == childGroupName && scene.GroupName(outerGroup) == outerGroupName,
                  QStringLiteral("Undo restores the child and parent names"));
        ctx.Check(first->GroupId() == childGroup && second->GroupId() == childGroup,
                  QStringLiteral("Undo restores member ownership"));
        ctx.Check(scene.ParentGroup(childGroup) == outerGroup, QStringLiteral("Undo restores the child-parent link"));
    }
}
