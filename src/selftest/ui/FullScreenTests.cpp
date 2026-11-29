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
    ctx.Check(window.menuBar()->isHidden(), QStringLiteral("全屏隐藏菜单栏"));
    ctx.Check(window.statusBar()->isHidden(), QStringLiteral("全屏隐藏状态栏"));
    ctx.Check(mainBar && mainBar->isHidden(), QStringLiteral("全屏隐藏主工具栏"));
    ctx.Check(window.View()->actions().contains(fullScreenAct), QStringLiteral("全屏期 F11 挂在画布视图上"));
    ctx.Check(window.isFullScreen(), QStringLiteral("窗口进入全屏状态"));

    QWidget* bar = window.findChild<QWidget*>(QStringLiteral("FullScreenBar"));
    ctx.Check(bar && bar->isVisible(), QStringLiteral("全屏显示悬浮工具栏"));
    if (bar) {
        int keyedButtons = 0;
        for (QToolButton* button : bar->findChildren<QToolButton*>()) {
            if (button->objectName().startsWith(QStringLiteral("FullScreenShapeButton"))) {
                ++keyedButtons;
            }
        }
        ctx.Check(keyedButtons > 0, QStringLiteral("悬浮工具栏带图形按钮"),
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
        ctx.Check(styleButtons == 4, QStringLiteral("全屏工具栏保留填充 / 描线样式与颜色按钮"),
                  QStringLiteral("visible=%1").arg(styleButtons));
        QToolButton* customShapeButton = bar->findChild<QToolButton*>(QStringLiteral("FullScreenCustomShapeButton"));
        ctx.Check(customShapeButton && customShapeButton->menu() == nullptr,
                  QStringLiteral("自定义图形按钮直接开面板，不再挂子菜单"),
                  QStringLiteral("button=%1").arg(customShapeButton ? 1 : 0));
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
    ctx.Check(HitCount(QStringLiteral("ShapeAction_line")) == 1, QStringLiteral("全屏期数字键 1 插入直线"),
              QStringLiteral("hits=%1").arg(HitCount(QStringLiteral("ShapeAction_line"))));
    ctx.Check(HitCount(QStringLiteral("ShapeAction_ellipse")) == 0, QStringLiteral("数字键只触发对应按钮"));
    // 输入框聚焦时数字键让位：描线宽度输入框拿到焦点后不该再切图形。
    if (QSpinBox* widthSpin = window.findChild<QSpinBox*>(QStringLiteral("FullScreenStrokeWidthSpin"))) {
        widthSpin->setFocus();
        QApplication::processEvents();
        SendKey(&window, Qt::Key_2);
        ctx.Check(HitCount(QStringLiteral("ShapePreset_lineArrow")) == 0, QStringLiteral("输入框聚焦时数字键让位"));
        window.View()->setFocus();
    }

    fullScreenAct->trigger();
    QApplication::processEvents();
    ctx.Check(!window.isFullScreen(), QStringLiteral("再次触发退出全屏"));
    ctx.Check(!window.menuBar()->isHidden(), QStringLiteral("退出后恢复菜单栏"));
    ctx.Check(mainBar && !mainBar->isHidden(), QStringLiteral("退出后恢复主工具栏"));
    ctx.Check(!window.View()->actions().contains(fullScreenAct), QStringLiteral("退出后摘掉临时键位"));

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
