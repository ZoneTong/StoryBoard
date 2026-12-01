#include "app/Settings.h"
#include "selftest/core/SelfTestContext.h"
#include "selftest/core/SelftestEntries.h"
#include "ui/mainwindow/MainWindow.h"

#include <QAction>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QMenu>
#include <QTemporaryDir>

namespace {

// 写一个最小可用的 .sbcanvas：最近画布只认“文件在不在”，内容不参与菜单构建。
bool WriteCanvasFile(const QString& path)
{
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        return false;
    }
    file.write("{\"items\":[]}");
    return true;
}

QStringList ActionTexts(QMenu* menu)
{
    QStringList texts;
    for (QAction* action : menu->actions()) {
        if (action && !action->isSeparator()) {
            texts.append(action->text());
        }
    }
    return texts;
}

} // namespace

void selftest::RunRecentCanvasTests(Context& ctx)
{
    // 1) 列表顺序：最后打开的在最前，重复路径只留一条。
    {
        AppSettings settings;
        settings.RememberRecent(QStringLiteral("/tmp/a.sbcanvas"));
        settings.RememberRecent(QStringLiteral("/tmp/b.sbcanvas"));
        settings.RememberRecent(QStringLiteral("/tmp/a.sbcanvas"));
        ctx.Check(settings.recentCanvases.size() == 2 && settings.recentCanvases.at(0).endsWith("a.sbcanvas") &&
                      settings.recentCanvases.at(1).endsWith("b.sbcanvas"),
                  QStringLiteral("Recents sort by open order with one entry per file"),
                  settings.recentCanvases.join(QStringLiteral(" | ")));
    }

    // 2) 超过上限时截尾，最早那条被挤掉。
    {
        AppSettings settings;
        for (int i = 0; i < AppSettings::MAX_RECENT_CANVASES + 3; ++i) {
            settings.RememberRecent(QStringLiteral("/tmp/file%1.sbcanvas").arg(i));
        }
        const bool capped = settings.recentCanvases.size() == AppSettings::MAX_RECENT_CANVASES;
        const bool newestFirst = settings.recentCanvases.constFirst().endsWith(
            QStringLiteral("file%1.sbcanvas").arg(AppSettings::MAX_RECENT_CANVASES + 2));
        ctx.Check(capped && newestFirst, QStringLiteral("Recents are capped and the oldest drops out"),
                  QStringLiteral("size=%1 first=%2")
                      .arg(settings.recentCanvases.size())
                      .arg(settings.recentCanvases.value(0)));
    }

    // 3) 菜单只显示仍存在的文件；已删除的条目顺手清掉。
    {
        QTemporaryDir temp;
        const QString first = temp.filePath(QStringLiteral("Page one.sbcanvas"));
        const QString second = temp.filePath(QStringLiteral("Page two.sbcanvas"));
        const QString gone = temp.filePath(QStringLiteral("Deleted.sbcanvas"));
        const bool wrote = temp.isValid() && WriteCanvasFile(first) && WriteCanvasFile(second);
        ctx.Check(wrote, QStringLiteral("The recent-canvas temp files write"), temp.path());
        if (wrote) {
            MainWindow window;
            window.m_settings.recentCanvases = QStringList{first, gone, second};
            window.UpdateCanvasesMenu();
            const QStringList texts = ActionTexts(window.m_fileMenu);
            ctx.Check(texts.contains(QStringLiteral("Page one")) && texts.contains(QStringLiteral("Page two")) &&
                          !texts.contains(QStringLiteral("Deleted")),
                      QStringLiteral("The menu lists existing files and skips deleted ones"),
                      texts.join(QStringLiteral(" | ")));
            ctx.Check(window.m_settings.recentCanvases.size() == 2, QStringLiteral("Rebuilding drops missing entries"),
                      QString::number(window.m_settings.recentCanvases.size()));
        }
    }

    // 4) 列表为空时给一条不可点的占位，而不是留一段空白。
    {
        MainWindow window;
        window.m_settings.recentCanvases.clear();
        window.UpdateCanvasesMenu();
        const bool hasEmptyAction = window.findChild<QAction*>(QStringLiteral("RecentCanvasEmptyAction")) != nullptr;
        ctx.Check(hasEmptyAction, QStringLiteral("An empty list shows a placeholder"),
                  ActionTexts(window.m_fileMenu).join(QStringLiteral(" | ")));
    }
}
