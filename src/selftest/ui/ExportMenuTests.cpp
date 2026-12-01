#include "selftest/core/SelfTestContext.h"
#include "selftest/core/SelftestEntries.h"
#include "ui/mainwindow/MainWindow.h"

#include <QAction>
#include <QKeySequence>
#include <QMenu>
#include <QMenuBar>

namespace {

QAction* FindExcalidrawAction(MainWindow& window)
{
    for (QAction* action : window.findChildren<QAction*>()) {
        if (action->text().contains(QStringLiteral("Excalidraw"))) {
            return action;
        }
    }
    return nullptr;
}

} // namespace

void selftest::RunExportMenuTests(Context& ctx)
{
    // 导出 Excalidraw：导入侧一直开着，导出侧此前只有动作与后端，菜单里缺一行 addAction。
    MainWindow window;
    QAction* excalidrawAct = FindExcalidrawAction(window);
    ctx.Check(excalidrawAct != nullptr, QStringLiteral("The export Excalidraw action exists"),
              excalidrawAct ? excalidrawAct->text() : QStringLiteral("(missing)"));
    if (!excalidrawAct) {
        return;
    }

    QMenu* hostMenu = nullptr;
    for (QMenu* menu : window.findChildren<QMenu*>()) {
        if (menu->actions().contains(excalidrawAct)) {
            hostMenu = menu;
            break;
        }
    }
    ctx.Check(hostMenu != nullptr, QStringLiteral("It sits in the menu"),
              hostMenu ? hostMenu->title() : QStringLiteral("(missing)"));
    if (!hostMenu) {
        return;
    }

    // 位置：紧跟「导出图片…」（Ctrl+E）之后、「导出自定义图形…」（Ctrl+Shift+E）之前。
    const QList<QAction*> entries = hostMenu->actions();
    int imageIndex = -1;
    int shapeIndex = -1;
    const int excalidrawIndex = entries.indexOf(excalidrawAct);
    for (int i = 0; i < entries.size(); ++i) {
        const QKeySequence shortcut = entries.at(i)->shortcut();
        if (shortcut == QKeySequence(QStringLiteral("Ctrl+E"))) {
            imageIndex = i;
        } else if (shortcut == QKeySequence(QStringLiteral("Ctrl+Shift+E"))) {
            shapeIndex = i;
        }
    }
    ctx.Check(imageIndex >= 0 && excalidrawIndex == imageIndex + 1 && shapeIndex == excalidrawIndex + 1,
              QStringLiteral("It sits after export image and before export custom shapes"),
              QStringLiteral("image=%1 excalidraw=%2 shape=%3").arg(imageIndex).arg(excalidrawIndex).arg(shapeIndex));
    ctx.Check(excalidrawAct->shortcut().isEmpty() && excalidrawAct->isEnabled(),
              QStringLiteral("It has no shortcut and is enabled"), excalidrawAct->shortcut().toString());
}
