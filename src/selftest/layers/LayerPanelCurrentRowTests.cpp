// 图层行参与“当前行 / 选中”恢复的回归：组行与图元行的 UserRole 分别是 groupId 与 -1，
// 一旦和图层 id 混在同一个循环里比，与某图层同号的组行就会把当前行抢走，背景行还会被选中。
#include "items/CanvasItem.h"
#include "items/lines/CurveItem.h"
#include "scene/CanvasScene.h"
#include "selftest/core/SelfTestContext.h"
#include "selftest/core/SelftestEntries.h"
#include "ui/panels/layers/LayerPanel.h"

#include <QApplication>
#include <QCheckBox>
#include <QColor>
#include <QListWidget>
#include <QListWidgetItem>
#include <QPointF>
#include <QUndoStack>
#include <QVariant>
#include <QVector>

namespace {

CurveItem* MakeRowItem(const QPointF& start, const QPointF& end, const QColor& color)
{
    auto* item = new CurveItem();
    item->SetStrokePoints({start, end}, color, 3.0);
    return item;
}

// 面板当前行必须落在图层行上，且与该图层 id 一致。
int CurrentLayerRowId(QListWidget* list)
{
    if (!list || !list->currentItem()) {
        return -1;
    }
    QListWidgetItem* current = list->currentItem();
    if (current->data(LayerPanel::ROLE_ROW_TYPE).toInt() != LayerPanel::ROW_LAYER) {
        return -1;
    }
    return current->data(Qt::UserRole).toInt();
}

int SelectedRowCountBelowLayers(QListWidget* list)
{
    int count = 0;
    for (int row = 0; list && row < list->count(); ++row) {
        QListWidgetItem* entry = list->item(row);
        if (entry && entry->isSelected() && entry->data(Qt::UserRole).toInt() <= CanvasScene::BackgroundLayerId) {
            ++count;
        }
    }
    return count;
}

} // namespace

void selftest::RunLayerPanelCurrentRowTests(Context& ctx)
{
    CanvasScene scene;
    QUndoStack undo;
    scene.SetUndoStack(&undo);
    scene.SetMode(ToolMode::EDIT);

    // 第一层：两个图元成组（组号 1）。
    auto* first = MakeRowItem(QPointF(20.0, 20.0), QPointF(90.0, 90.0), QColor(QStringLiteral("#2563EB")));
    auto* second = MakeRowItem(QPointF(40.0, 30.0), QPointF(120.0, 70.0), QColor(QStringLiteral("#059669")));
    scene.AddItemsWithUndo({first, second}, QStringLiteral("Add lower pair"));
    scene.clearSelection();
    first->setSelected(true);
    second->setSelected(true);
    scene.GroupSelectedItems();
    const int lowerGroup = first->GroupId();

    // 第二层：再成一组，组号与这层图层 id 同号——旧实现正是在这里把当前行抢走。
    scene.AddLayerWithUndo(QStringLiteral("upper"));
    const int upperLayerId = scene.ActiveLayerId();
    auto* third = MakeRowItem(QPointF(30.0, 140.0), QPointF(100.0, 190.0), QColor(QStringLiteral("#EA580C")));
    auto* fourth = MakeRowItem(QPointF(60.0, 150.0), QPointF(140.0, 180.0), QColor(QStringLiteral("#7C3AED")));
    scene.AddItemsWithUndo({third, fourth}, QStringLiteral("Add upper pair"));
    scene.clearSelection();
    third->setSelected(true);
    fourth->setSelected(true);
    scene.GroupSelectedItems();
    const int upperGroup = third->GroupId();

    ctx.Check(lowerGroup == 1 && upperGroup == upperLayerId && upperLayerId > CanvasScene::BackgroundLayerId,
              QStringLiteral("The upper group id collides with the upper layer id on purpose"),
              QStringLiteral("lower=%1 upper=%2 layer=%3").arg(lowerGroup).arg(upperGroup).arg(upperLayerId));

    scene.clearSelection();
    scene.SetActiveLayer(upperLayerId);
    scene.SetPreferredLayerIds({upperLayerId});

    LayerPanel panel(&scene);
    panel.resize(260, 420);
    // 组行只在“按组显示”打开后才出现在列表里，这正是旧实现抢走当前行的场景。
    auto* groupModeBox = panel.findChild<QCheckBox*>(QStringLiteral("LayerGroupModeBox"));
    if (groupModeBox) {
        groupModeBox->setChecked(true);
    }
    QApplication::processEvents();
    auto* list = panel.findChild<QListWidget*>(QStringLiteral("LayerList"));
    if (!list) {
        ctx.Check(false, QStringLiteral("The layer panel has a list"));
        return;
    }

    ctx.Check(CurrentLayerRowId(list) == upperLayerId,
              QStringLiteral("A group row numbered like the layer does not steal the current row"),
              QStringLiteral("current=%1 layer=%2 rows=%3")
                  .arg(CurrentLayerRowId(list))
                  .arg(upperLayerId)
                  .arg(list->count()));

    // 刷新一次再确认：恢复逻辑每次都重建行，重复刷新也不能漂。
    panel.Refresh();
    QApplication::processEvents();
    ctx.Check(CurrentLayerRowId(list) == upperLayerId, QStringLiteral("The current row survives a panel refresh"),
              QStringLiteral("current=%1 layer=%2").arg(CurrentLayerRowId(list)).arg(upperLayerId));

    // 背景行只读：无论刷新多少次都不该被“恢复选中”打到。
    panel.Refresh();
    QApplication::processEvents();
    ctx.Check(SelectedRowCountBelowLayers(list) == 0,
              QStringLiteral("The background row is never selected by the refresh"),
              QStringLiteral("selected=%1").arg(SelectedRowCountBelowLayers(list)));

    // 换到下层激活再刷新：当前行跟着走，仍然落到图层行上。
    scene.SetActiveLayer(CanvasScene::BackgroundLayerId + 1);
    panel.Refresh();
    QApplication::processEvents();
    ctx.Check(
        CurrentLayerRowId(list) == CanvasScene::BackgroundLayerId + 1,
        QStringLiteral("Switching the active layer moves the current row with it"),
        QStringLiteral("current=%1 expected=%2").arg(CurrentLayerRowId(list)).arg(CanvasScene::BackgroundLayerId + 1));
}
