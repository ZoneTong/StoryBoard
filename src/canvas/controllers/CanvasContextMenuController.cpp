#include "canvas/controllers/CanvasContextMenuController.h"

#include "canvas/CanvasView.h"
#include "items/CanvasItem.h"
#include "items/CanvasTypes.h"
#include "scene/CanvasScene.h"

#include <QAction>
#include <QContextMenuEvent>
#include <QCoreApplication>
#include <QDesktopServices>
#include <QKeySequence>
#include <QMenu>
#include <QUrl>

namespace {
QString TrView(const char* text)
{
    return QCoreApplication::translate("CanvasView", text);
}

QString TrView(const char* text, int count)
{
    return QCoreApplication::translate("CanvasView", text, nullptr, count);
}
} // namespace

CanvasContextMenuController::CanvasContextMenuController(CanvasView* view, CanvasScene* scene)
    : m_view(view), m_scene(scene)
{
}

void CanvasContextMenuController::AddGroup(const QString& title, const QList<QAction*>& actions)
{
    for (const ContextMenuGroup& group : std::as_const(m_groups)) {
        if (group.title == title) {
            return;
        }
    }
    m_groups.append({title, actions});
}

void CanvasContextMenuController::ShowMenu(QContextMenuEvent* event)
{
    if (m_view->mode() != ToolMode::EDIT) {
        m_view->ShowDefaultContextMenu(event);
        return;
    }

    CanvasItem* item = m_view->HitTester()->EditableItemAt(event->pos());
    if (!item) {
        if (m_view->HitTester()->TopItemAt(event->pos())) {
            emit m_view->statusMessage(TrView("The layer containing this item is locked or hidden; editing is "
                                              "unavailable. Unlock or show that layer in the layer panel first."));
            event->accept();
            return;
        }
        m_view->ShowDefaultContextMenu(event);
        return;
    }

    if (!item->isSelected()) {
        m_scene->clearSelection();
        item->setSelected(true);
    }

    const CanvasLayer itemLayer = m_scene->layer(item->LayerId());
    const int layerIndex = m_scene->LayerIndex(item->LayerId());

    QMenu menu(m_view);
    QAction* title =
        menu.addAction(TrView("%1 · %2 · height %3").arg(item->Name(), itemLayer.name).arg(item->ZOrder()));
    title->setEnabled(false);
    menu.addSeparator();

    // 图元属性统一在编辑面板里改，画布侧不再单独开属性窗。
    // 锁定 / 链接不受“可编辑”限制：锁住的图元也要能右键解开。
    QAction* lockToggle = menu.addAction(item->IsLocked() ? TrView("Unlock item") : TrView("Lock item"));
    QAction* openLink = item->Link().isEmpty() ? nullptr : menu.addAction(TrView("Open link"));
    menu.addSeparator();
    const bool editable = m_scene->IsItemEditable(item);
    QAction* duplicate = menu.addAction(TrView("Duplicate item"));
    duplicate->setEnabled(editable && item->isSelected());
    QAction* smooth = menu.addAction(TrView("Simplify curve"));
    smooth->setEnabled(editable && m_scene->CanSmoothSelectedStrokes());
    QAction* group = menu.addAction(TrView("Group selected items"));
    group->setEnabled(editable && m_scene->CanGroupSelectedItems());
    QAction* ungroup = menu.addAction(TrView("Ungroup selected items"));
    ungroup->setEnabled(editable && m_scene->CanUngroupSelectedItems());

    // 主窗口挂进来的动作组（例如布尔运算）与菜单栏、工具栏共用同一批 QAction。
    for (const ContextMenuGroup& group : std::as_const(m_groups)) {
        if (group.actions.isEmpty()) {
            continue;
        }
        QMenu* submenu = menu.addMenu(group.title);
        for (QAction* action : group.actions) {
            submenu->addAction(action);
        }
    }
    menu.addSeparator();

    // 右键菜单的高度项只写动作名，快捷键交给 QAction 自己画，避免跟菜单里的快捷键重复。
    QAction* heightUp = menu.addAction(TrView("Height +1 (stack up)"));
    QAction* heightDown = menu.addAction(TrView("Height -1 (stack down)"));
    heightUp->setShortcut(QKeySequence(Qt::Key_BracketRight));
    heightDown->setShortcut(QKeySequence(Qt::Key_BracketLeft));
    heightUp->setShortcutVisibleInContextMenu(true);
    heightDown->setShortcutVisibleInContextMenu(true);
    heightDown->setEnabled(item->ZOrder() > 0);
    menu.addSeparator();

    QAction* layerUp = menu.addAction(TrView("Move to the layer above"));
    QAction* layerDown = menu.addAction(TrView("Move to the layer below"));
    layerUp->setEnabled(editable && layerIndex >= 0 && layerIndex < m_scene->LayerCount() - 1);
    layerDown->setEnabled(editable && layerIndex > 1);
    menu.addSeparator();

    QAction* remove = menu.addAction(TrView("Delete item"));
    remove->setEnabled(editable && item->isSelected());

    QAction* chosen = menu.exec(event->globalPos());
    if (!chosen) {
        return;
    }

    if (chosen == lockToggle) {
        const int changed = m_scene->SetSelectedItemsLocked(!item->IsLocked());
        if (changed > 0) {
            emit m_view->statusMessage(item->IsLocked() ? TrView("Locked %n Item(s)", changed)
                                                        : TrView("Unlocked %n Item(s)", changed));
        }
    } else if (openLink && chosen == openLink) {
        QDesktopServices::openUrl(QUrl::fromUserInput(item->Link()));
    } else if (chosen == duplicate) {
        const int duplicated = m_scene->DuplicateSelectedItems();
        if (duplicated > 0) {
            emit m_view->statusMessage(TrView("Duplicated %n Item(s)", duplicated));
        }
    } else if (chosen == smooth) {
        const int smoothed = m_scene->SmoothSelectedStrokes(m_view->StrokeSmoothing());
        if (smoothed > 0) {
            emit m_view->statusMessage(TrView("Simplified %1 curve(s)").arg(smoothed));
        }
    } else if (chosen == group) {
        const int grouped = m_scene->GroupSelectedItems();
        if (grouped > 0) {
            emit m_view->statusMessage(TrView("Grouped %n Item(s)", grouped));
        }
    } else if (chosen == ungroup) {
        const int ungrouped = m_scene->UngroupSelectedItems();
        if (ungrouped > 0) {
            emit m_view->statusMessage(TrView("Ungrouped %n Item(s)", ungrouped));
        }
    } else if (chosen == heightUp) {
        m_scene->AdjustSelectedHeights(1);
    } else if (chosen == heightDown) {
        m_scene->AdjustSelectedHeights(-1);
    } else if (chosen == layerUp) {
        m_scene->MoveSelectedItemsToAdjacentLayer(1);
    } else if (chosen == layerDown) {
        m_scene->MoveSelectedItemsToAdjacentLayer(-1);
    } else if (chosen == remove) {
        m_scene->DeleteSelected();
    }

    event->accept();
}
