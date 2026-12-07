#include "canvas/CanvasView.h"
#include "items/CanvasTypes.h"
#include "items/shapes/ShapeFactory.h"
#include "scene/CanvasScene.h"
#include "selftest/core/SelfTest.h"
#include "selftest/core/SelfTestContext.h"
#include "selftest/core/SelftestEntries.h"
#include "ui/mainwindow/MainWindow.h"

#include <QAction>
#include <QApplication>
#include <QDockWidget>
#include <QHash>
#include <QKeyEvent>
#include <QMenuBar>
#include <QSpinBox>
#include <QStatusBar>
#include <QToolBar>
#include <QToolButton>

namespace {

// 数字键测试用：把 9 个图形动作的触发次数记下来，便于判断键位到底落到了哪个动作。
QHash<QString, int> g_digitHits;

void CountTriggered(const QString& actionName)
{
    g_digitHits[actionName] = g_digitHits.value(actionName, 0) + 1;
}

int HitCount(const QString& actionName)
{
    return g_digitHits.value(actionName, 0);
}

void SendKey(QWidget* target, Qt::Key key)
{
    QKeyEvent press(QEvent::KeyPress, key, Qt::NoModifier, QString());
    QApplication::sendEvent(target, &press);
    QApplication::processEvents();
}

} // namespace

void selftest::RunFullScreenTests(Context& ctx)
{
    MainWindow window;
    window.show();
    QApplication::processEvents();

    QAction* fullScreenAct = window.findChild<QAction*>(QStringLiteral("FullScreenAction"));

    QToolBar* mainBar = window.findChild<QToolBar*>(QStringLiteral("MainToolBar"));
    if (!fullScreenAct) {
        return;
    }

    fullScreenAct->trigger();
    QApplication::processEvents();
    ctx.Check(window.menuBar()->isHidden(), QStringLiteral("Full screen hides the menu bar"));
    ctx.Check(window.statusBar()->isHidden(), QStringLiteral("It hides the status bar"));
    ctx.Check(mainBar && mainBar->isHidden(), QStringLiteral("It hides the main toolbar"));
    // 快捷键挂主窗口而不是当前画布视图：全屏里切画布会换视图，挂视图上的键位随视图失效。
    ctx.Check(window.actions().contains(fullScreenAct),
              QStringLiteral("F11 is hooked on the main window while full screen"));
    ctx.Check(!window.View()->actions().contains(fullScreenAct),
              QStringLiteral("No duplicate key binding is added to the canvas view"));
    ctx.Check(window.isFullScreen(), QStringLiteral("The window goes full screen"));

    QWidget* bar = window.findChild<QWidget*>(QStringLiteral("FullScreenBar"));
    ctx.Check(bar && bar->isVisible(), QStringLiteral("Full screen shows the floating toolbar"));
    if (bar) {
        int keyedButtons = 0;
        for (QToolButton* button : bar->findChildren<QToolButton*>()) {
            if (button->objectName().startsWith(QStringLiteral("FullScreenShapeButton"))) {
                ++keyedButtons;
            }
        }
        ctx.Check(keyedButtons > 0, QStringLiteral("The floating toolbar carries shape buttons"),
                  QStringLiteral("count=%1").arg(keyedButtons));
        int styleButtons = 0;
        for (const QString& name :
             {QStringLiteral("FullScreenFillStyleButton"), QStringLiteral("FullScreenFillColorButton"),
              QStringLiteral("FullScreenStrokeStyleButton"), QStringLiteral("FullScreenStrokeColorButton")}) {
            if (QToolButton* button = bar->findChild<QToolButton*>(name)) {
                if (button->isVisible()) {
                    ++styleButtons;
                }
            }
        }
        ctx.Check(styleButtons == 4, QStringLiteral("It keeps the fill / stroke style and color buttons"),
                  QStringLiteral("visible=%1").arg(styleButtons));
        QToolButton* customShapeButton = bar->findChild<QToolButton*>(QStringLiteral("FullScreenCustomShapeButton"));
        ctx.Check(customShapeButton && customShapeButton->menu() == nullptr,
                  QStringLiteral("The custom shape button opens the panel directly, no submenu"),
                  QStringLiteral("button=%1").arg(customShapeButton ? 1 : 0));
        // 函数入口与主工具栏同序：排在填充样式按钮之前。
        QToolButton* functionButton = bar->findChild<QToolButton*>(QStringLiteral("FullScreenFunctionButton"));
        QToolButton* fillStyleButton = bar->findChild<QToolButton*>(QStringLiteral("FullScreenFillStyleButton"));
        ctx.Check(functionButton && fillStyleButton && functionButton->x() < fillStyleButton->x(),
                  QStringLiteral("The floating toolbar puts the function button before fill style"),
                  QStringLiteral("function=%1 fill=%2")
                      .arg(functionButton ? functionButton->x() : -1)
                      .arg(fillStyleButton ? fillStyleButton->x() : -1));
        // 函数图标与左侧图形按钮同一尺寸，全屏栏里不再是一枚缩小的图标。
        QToolButton* firstShapeButton = nullptr;
        for (QToolButton* button : bar->findChildren<QToolButton*>()) {
            if (button->objectName().startsWith(QStringLiteral("FullScreenShapeButton"))) {
                firstShapeButton = button;
                break;
            }
        }
        ctx.Check(functionButton && firstShapeButton && functionButton->iconSize() == firstShapeButton->iconSize(),
                  QStringLiteral("The function icon matches the shape buttons next to it"),
                  QStringLiteral("function=%1 shape=%2")
                      .arg(functionButton ? functionButton->iconSize().width() : -1)
                      .arg(firstShapeButton ? firstShapeButton->iconSize().width() : -1));
        // 全屏期 Ctrl+T 也要能插文字：动作在进入全屏时挂到窗口上，HUD 上则走应用级作用域。
        QAction* insertTextAction = window.findChild<QAction*>(QStringLiteral("InsertTextAction"));
        ctx.Check(insertTextAction && window.actions().contains(insertTextAction),
                  QStringLiteral("Insert text keeps its shortcut while full screen"));
    }

    // 需求 15-4：数字键 0–9 只在全屏期落到悬浮工具栏的按钮上。
    const QStringList digitActionNames = {
        QStringLiteral("ShapeAction_ellipse"),     QStringLiteral("ShapeAction_line"),
        QStringLiteral("ShapePreset_lineArrow"),   QStringLiteral("ShapeAction_triangle"),
        QStringLiteral("ShapePreset_roundedRect"), QStringLiteral("ShapeAction_star"),
        QStringLiteral("ShapeAction_diamond"),     QStringLiteral("ShapeAction_heart"),
        QStringLiteral("ShapePreset_braceLeft")};
    for (const QString& name : digitActionNames) {
        if (QAction* action = window.findChild<QAction*>(name)) {
            QObject::connect(action, &QAction::triggered, &window, [name]() { CountTriggered(name); });
        }
    }
    window.View()->setFocus();
    SendKey(&window, Qt::Key_1);
    ctx.Check(HitCount(QStringLiteral("ShapeAction_line")) == 1,
              QStringLiteral("Digit 1 inserts a line while full screen"),
              QStringLiteral("hits=%1").arg(HitCount(QStringLiteral("ShapeAction_line"))));
    ctx.Check(HitCount(QStringLiteral("ShapeAction_ellipse")) == 0,
              QStringLiteral("Digits trigger only their own buttons"));
    // 输入框聚焦时数字键让位：描线宽度输入框拿到焦点后不该再切图形。
    if (QSpinBox* widthSpin = window.findChild<QSpinBox*>(QStringLiteral("FullScreenStrokeWidthSpin"))) {
        widthSpin->setFocus();
        QApplication::processEvents();
        SendKey(&window, Qt::Key_2);
        ctx.Check(HitCount(QStringLiteral("ShapePreset_lineArrow")) == 0,
                  QStringLiteral("A focused text field swallows the digits"));
        window.View()->setFocus();
    }

    fullScreenAct->trigger();
    QApplication::processEvents();
    ctx.Check(!window.isFullScreen(), QStringLiteral("Triggering again leaves full screen"));
    ctx.Check(!window.menuBar()->isHidden(), QStringLiteral("The menu bar returns"));
    ctx.Check(mainBar && !mainBar->isHidden(), QStringLiteral("The main toolbar returns"));
    ctx.Check(!window.actions().contains(fullScreenAct), QStringLiteral("The temporary shortcuts are removed"));

    // 需求 15-3：退出后两张卡要回到停靠形态与原来的停靠侧。

    // 本段往画布插了图形、也起了一次插入交互：收尾复位并标记干净，关窗时才不会弹保存询问。
    window.View()->FinishCurrentStroke();
    window.View()->SetMode(ToolMode::VIEW);
    if (window.Scene()->UndoStack()) {
        window.Scene()->UndoStack()->setClean();
    }
    QApplication::processEvents();
    window.close();
    QApplication::processEvents();
}
