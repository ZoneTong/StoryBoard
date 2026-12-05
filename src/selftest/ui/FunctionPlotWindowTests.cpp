#include "items/CanvasItem.h"
#include "scene/CanvasScene.h"
#include "selftest/core/SelfTestContext.h"
#include "selftest/core/SelftestEntries.h"
#include "ui/mainwindow/MainWindow.h"

#include <QApplication>
#include <QString>
#include <QUndoStack>

namespace {

// 两段互不相接的直线：必然落成两件，用来验证成组与一条撤销。
QString TwoChains()
{
    return QStringLiteral("y = x; x \u2208 [0, 64] | y = x + 64; x \u2208 [0, 64]");
}

} // namespace

void selftest::RunFunctionPlotWindowTests(Context& ctx)
{
    MainWindow window;
    QApplication::processEvents();
    CanvasScene* scene = window.Scene();
    QUndoStack* undoStack = scene ? scene->UndoStack() : nullptr;
    ctx.Check(scene != nullptr && undoStack != nullptr, QStringLiteral("The window exposes a scene with an undo stack"),
              scene ? QStringLiteral("ok") : QStringLiteral("no scene"));
    if (!scene || !undoStack) {
        return;
    }

    const int before = scene->CanvasItemCount();
    const int undoBefore = undoStack->index();
    window.InsertFunctionPlot(TwoChains(), 1.0);
    QApplication::processEvents();

    const QList<CanvasItem*> items = scene->CanvasItems();
    ctx.Check(items.size() == before + 2, QStringLiteral("Two chains land two items"),
              QStringLiteral("items=%1 before=%2").arg(items.size()).arg(before));
    if (items.size() != before + 2) {
        return;
    }

    int groupId = 0;
    bool sameGroup = true;
    bool hasRemark = true;
    for (CanvasItem* item : items) {
        if (item->GroupId() <= 0) {
            sameGroup = false;
        } else if (groupId == 0) {
            groupId = item->GroupId();
        } else if (item->GroupId() != groupId) {
            sameGroup = false;
        }
        hasRemark = hasRemark && !item->Remark().isEmpty();
    }
    ctx.Check(sameGroup, QStringLiteral("Items from one formula share a group"),
              QStringLiteral("group=%1").arg(groupId));
    ctx.Check(hasRemark, QStringLiteral("Every generated item carries a source remark"), items.constFirst()->Remark());

    // 成组也压在同一个撤销宏里：撤一次就全退回，不多出半截。
    ctx.Check(undoStack->index() == undoBefore + 1, QStringLiteral("Insert and grouping share one undo entry"),
              QStringLiteral("index=%1 before=%2").arg(undoStack->index()).arg(undoBefore));
    undoStack->undo();
    QApplication::processEvents();
    ctx.Check(scene->CanvasItemCount() == before, QStringLiteral("One undo removes the whole formula"),
              QStringLiteral("items=%1").arg(scene->CanvasItemCount()));
}
