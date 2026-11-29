#include "app/CanvasSession.h"
#include "app/CanvasTabsController.h"
#include "app/DocumentController.h"
#include "selftest/core/SelfTestContext.h"
#include "selftest/core/SelftestEntries.h"
#include "selftest/core/SelftestHelpers.h"
#include "ui/mainwindow/MainWindow.h"

#include <QAbstractButton>
#include <QApplication>
#include <QColor>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QMetaObject>
#include <QTabBar>
#include <QTabWidget>
#include <QTemporaryDir>
#include <QToolButton>

namespace {

bool WriteDummyCanvas(const QString& path)
{
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        return false;
    }
    file.write("{\"format\":\"StoryBoardCanvas\",\"version\":2}");
    return true;
}

} // namespace

void selftest::RunCanvasRenameTests(Context& ctx)
{
    // 1) 标签栏右侧不再放「+」按钮，新建画布改走文件菜单 / 控制器。
    {
        MainWindow window;
        CanvasTabsController* tabs = window.Tabs();
        const bool noCornerButton =
            tabs && tabs->Tabs()->findChild<QToolButton*>(QStringLiteral("NewCanvasButton")) == nullptr &&
            tabs->Tabs()->cornerWidget(Qt::TopRightCorner) == nullptr;
        ctx.Check(noCornerButton, QStringLiteral("标签栏右侧不再有 + 按钮"));
        if (tabs) {
            const int before = tabs->Count();
            tabs->CreateSession(true);
            ctx.Check(tabs->Count() == before + 1, QStringLiteral("控制器仍可新建画布标签"),
                      QStringLiteral("before=%1 after=%2").arg(before).arg(tabs->Count()));
        }
    }

    // 2) 页签关闭按钮默认隐藏，鼠标悬浮到页签上才显示。
    {
        MainWindow window;
        window.show();
        QApplication::processEvents();
        QTabBar* bar = window.findChild<QTabBar*>(QStringLiteral("CanvasTabBar"));
        QAbstractButton* close = bar ? qobject_cast<QAbstractButton*>(bar->tabButton(0, QTabBar::RightSide)) : nullptr;
        ctx.Check(close && !close->isVisible(), QStringLiteral("页签关闭按钮默认隐藏"));
        if (close && bar) {
            const QRect tabRect = bar->tabRect(0);
            SendMouseEvent(bar, QEvent::MouseMove, tabRect.center(), Qt::NoButton, Qt::NoButton);
            QApplication::processEvents();
            ctx.Check(close->isVisible(), QStringLiteral("悬浮页签时显示关闭按钮"));
            // 光有按钮不够：QSS 声明了 image 却不能回退默认图标时，按钮可见但没有 X。
            QImage pixels(close->size(), QImage::Format_ARGB32_Premultiplied);
            pixels.fill(Qt::transparent);
            close->render(&pixels);
            int painted = 0;
            for (int y = 0; y < pixels.height(); ++y) {
                for (int x = 0; x < pixels.width(); ++x) {
                    const QColor color = pixels.pixelColor(x, y);
                    // 只数真正画出来的深色笔画；透明底或被 QSS 画成浅底的空白按钮都不算。
                    if (color.alpha() > 0 && color.lightness() < 140) {
                        ++painted;
                    }
                }
            }
            ctx.Check(painted > 20, QStringLiteral("关闭按钮实际绘制出 X 图标"), QString::number(painted));
        }
    }

    // 2) 未落盘的画布改名：只换会话名，不产生文件，标签立即跟着变。
    {
        MainWindow window;
        CanvasSession* session = window.Tabs() ? window.Tabs()->Current() : nullptr;
        QString error;
        const bool ok = session && window.Document()->RenameCanvas(session, QStringLiteral("  封面方案  "), &error);
        const bool named = session && session->DisplayName() == QStringLiteral("封面方案");
        ctx.Check(ok && named && session->FilePath().isEmpty(), QStringLiteral("未保存画布改名只改标签、不落盘"),
                  error);
    }

    // 3) 已保存的画布：在原目录直接改文件名，会话路径 / 最近画布 / 窗口路径一起换。
    {
        QTemporaryDir temp;
        MainWindow window;
        CanvasSession* session = window.Tabs() ? window.Tabs()->Current() : nullptr;
        const QString oldPath = temp.filePath(QStringLiteral("旧名字.sbcanvas"));
        const QString newPath = temp.filePath(QStringLiteral("新名字.sbcanvas"));
        const bool saved = temp.isValid() && session && window.Document()->SaveToFile(oldPath);
        QString error;
        const bool renamed = saved && window.Document()->RenameCanvas(session, QStringLiteral("新名字"), &error);
        const bool filesOk = renamed && QFileInfo::exists(newPath) && !QFileInfo::exists(oldPath);
        const bool pathOk = session && session->FilePath() == QFileInfo(newPath).absoluteFilePath();
        const bool recentOk = window.Settings().recentCanvases.value(0) == QFileInfo(newPath).absoluteFilePath();
        const bool labelOk = window.Tabs() && window.Tabs()->Tabs()->tabText(window.Tabs()->IndexOf(session)) ==
                                                  QStringLiteral("新名字");
        ctx.Check(filesOk && pathOk && recentOk && labelOk,
                  QStringLiteral("已保存画布改名直接改原文件，路径与最近画布同步"), error);
    }

    // 4) 目标名已有别的文件：拒绝改名，旧文件与标签都不动。
    {
        QTemporaryDir temp;
        MainWindow window;
        CanvasSession* session = window.Tabs() ? window.Tabs()->Current() : nullptr;
        const QString oldPath = temp.filePath(QStringLiteral("甲.sbcanvas"));
        const QString busyPath = temp.filePath(QStringLiteral("乙.sbcanvas"));
        const bool prepared =
            temp.isValid() && WriteDummyCanvas(busyPath) && session && window.Document()->SaveToFile(oldPath);
        QString error;
        const bool renamed = prepared && window.Document()->RenameCanvas(session, QStringLiteral("乙"), &error);
        const bool keptOld = QFileInfo::exists(oldPath) && QFileInfo::exists(busyPath);
        ctx.Check(prepared && !renamed && keptOld && !error.isEmpty(), QStringLiteral("目标重名时拒绝改名并保留原文件"),
                  error);
    }

    // 5) 空名与路径分隔符一律拒绝。
    {
        MainWindow window;
        CanvasSession* session = window.Tabs() ? window.Tabs()->Current() : nullptr;
        QString error;
        const bool emptyRejected = session && !window.Document()->RenameCanvas(session, QStringLiteral("   "), &error);
        const bool separatorRejected =
            session && !window.Document()->RenameCanvas(session, QStringLiteral("a/b"), &error);
        ctx.Check(emptyRejected && separatorRejected, QStringLiteral("空名与带分隔符的名字被拒绝"), error);
    }

    // 6) 双击标签接上改名：用注入的输入框返回值验证整条链路。
    {
        MainWindow window;
        const int count = window.Tabs() ? window.Tabs()->Count() : 0;
        DocumentController::SetRenamePromptForTest([](const QString&, QString* nameOut) {
            *nameOut = QStringLiteral("双击改名");
            return true;
        });
        QMetaObject::invokeMethod(window.Tabs()->Tabs()->tabBar(), "tabBarDoubleClicked", Qt::DirectConnection,
                                  Q_ARG(int, 0));
        DocumentController::SetRenamePromptForTest(nullptr);
        CanvasSession* session = window.Tabs() ? window.Tabs()->SessionAt(0) : nullptr;
        ctx.Check(count > 0 && session && session->DisplayName() == QStringLiteral("双击改名"),
                  QStringLiteral("双击标签触发改名"), session ? session->DisplayName() : QString());
    }
}
