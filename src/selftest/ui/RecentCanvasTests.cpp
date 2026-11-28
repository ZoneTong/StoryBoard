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
                  QStringLiteral("最近画布按打开先后排序且同一文件只留一条"),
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
        ctx.Check(capped && newestFirst, QStringLiteral("最近画布有上限，最早的条目被挤出"),
                  QStringLiteral("size=%1 first=%2")
                      .arg(settings.recentCanvases.size())
                      .arg(settings.recentCanvases.value(0)));
    }

    // 3) 菜单只显示仍存在的文件；已删除的条目顺手清掉。
    {
        QTemporaryDir temp;
        const QString first = temp.filePath(QStringLiteral("第一页.sbcanvas"));
        const QString second = temp.filePath(QStringLiteral("第二页.sbcanvas"));
        const QString gone = temp.filePath(QStringLiteral("已删除.sbcanvas"));
        const bool wrote = temp.isValid() && WriteCanvasFile(first) && WriteCanvasFile(second);
        ctx.Check(wrote, QStringLiteral("最近画布的临时画布文件可写"), temp.path());
        if (wrote) {
            MainWindow window;
            window.m_settings.recentCanvases = QStringList{first, gone, second};
            window.UpdateCanvasesMenu();
            const QStringList texts = ActionTexts(window.m_fileMenu);
            ctx.Check(texts.contains(QStringLiteral("第一页")) && texts.contains(QStringLiteral("第二页")) &&
                          !texts.contains(QStringLiteral("已删除")),
                      QStringLiteral("最近画布菜单列出存在的文件，跳过已删除的"), texts.join(QStringLiteral(" | ")));
            ctx.Check(window.m_settings.recentCanvases.size() == 2, QStringLiteral("重建菜单时清掉已不存在的最近画布"),
                      QString::number(window.m_settings.recentCanvases.size()));
        }
    }

    // 4) 列表为空时给一条不可点的占位，而不是留一段空白。
    {
        MainWindow window;
        window.m_settings.recentCanvases.clear();
        window.UpdateCanvasesMenu();
        const bool hasEmptyAction = window.findChild<QAction*>(QStringLiteral("RecentCanvasEmptyAction")) != nullptr;
        ctx.Check(hasEmptyAction, QStringLiteral("没有最近画布时显示占位条目"),
                  ActionTexts(window.m_fileMenu).join(QStringLiteral(" | ")));
    }
}
