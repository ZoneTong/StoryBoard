#include "app/CanvasDirectoryMigrator.h"
#include "app/CanvasSession.h"
#include "app/CanvasTabsController.h"
#include "app/DocumentController.h"
#include "app/Settings.h"
#include "selftest/core/SelfTestContext.h"
#include "selftest/core/SelftestEntries.h"
#include "ui/mainwindow/MainWindow.h"
#include "ui/settings/SettingsDialogCanvasPage.h"

#include <QCheckBox>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QPushButton>
#include <QTemporaryDir>

namespace {

bool WriteBytes(const QString& path, const QByteArray& bytes)
{
    QDir().mkpath(QFileInfo(path).absolutePath());
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        return false;
    }
    file.write(bytes);
    return true;
}

} // namespace

void selftest::RunCanvasDirectoryTests(Context& ctx)
{
    // 1) 目录行：更改按钮在位；目录没变时迁移不能勾，换了地方才可勾并给出条目数。
    {
        QTemporaryDir oldDir;
        QTemporaryDir newDir;
        WriteBytes(oldDir.filePath(QStringLiteral("one.sbcanvas")), "1");
        AppSettings settings;
        settings.canvasesDirectory = oldDir.path();
        SettingsDialogCanvasPage page(settings);
        ctx.Check(page.ChangeDirectoryButton() != nullptr, QStringLiteral("画布目录行有「更改…」按钮"),
                  page.ChangeDirectoryButton() ? page.ChangeDirectoryButton()->text() : QStringLiteral("(missing)"));
        ctx.Check(page.MigrateCheck() && !page.MigrateCheck()->isEnabled(), QStringLiteral("目录未变时迁移选项不可勾"),
                  page.CanvasDirectory());
        page.SetCanvasesDirectory(newDir.path());
        ctx.Check(page.MigrateCheck()->isEnabled(), QStringLiteral("旧目录有内容且换了地方后可勾迁移"),
                  page.CanvasDirectory());
    }

    // 2) WriteTo 真的写回目录键；回到默认目录时存空串。
    {
        AppSettings settings;
        QTemporaryDir chosen;
        SettingsDialogCanvasPage page(settings);
        page.SetCanvasesDirectory(chosen.path());
        page.WriteTo(settings);
        const bool written = settings.canvasesDirectory == QDir::cleanPath(chosen.path());
        page.SetCanvasesDirectory(AppSettings::DefaultCanvasesDir());
        page.WriteTo(settings);
        ctx.Check(written && settings.canvasesDirectory.isEmpty(), QStringLiteral("目录写回设置，默认目录存空串"),
                  settings.canvasesDirectory);
    }

    // 3) 搬家：跨目录复制→删源，失败项只记错误不打断；旧目录内容整体搬走。
    {
        QTemporaryDir fromDir;
        QTemporaryDir toDir;
        const QString fileA = fromDir.filePath(QStringLiteral("a.sbcanvas"));
        const QString nested = fromDir.filePath(QStringLiteral("images/pic.png"));
        const QString fileB = fromDir.filePath(QStringLiteral("b.sbcanvas"));
        // b 在新目录里已经有同名文件：这一项算失败，其余照搬。
        const QString conflict = toDir.filePath(QStringLiteral("b.sbcanvas"));
        const bool prepared = WriteBytes(fileA, "A") && WriteBytes(nested, "PNG") && WriteBytes(fileB, "B") &&
                              WriteBytes(conflict, "OLD");
        const CanvasDirectoryMigrator::Outcome outcome =
            CanvasDirectoryMigrator::MoveContents(fromDir.path(), toDir.path());
        const bool copied = QFileInfo::exists(toDir.filePath(QStringLiteral("a.sbcanvas"))) &&
                            QFileInfo::exists(toDir.filePath(QStringLiteral("images/pic.png")));
        const bool sourceGone = !QFileInfo::exists(fileA) && !QFileInfo::exists(nested);
        const bool conflictKept = QFileInfo::exists(conflict);
        ctx.Check(prepared && copied && sourceGone && conflictKept && outcome.failed == 1 && outcome.moved >= 2,
                  QStringLiteral("旧目录内容整体搬迁，失败项不阻断"),
                  QStringLiteral("moved=%1 failed=%2").arg(outcome.moved).arg(outcome.failed));
    }

    // 4) 搬家后打开的画布与最近列表都指向新路径，标签名不变。
    {
        QTemporaryDir fromDir;
        QTemporaryDir toDir;
        MainWindow window;
        CanvasSession* session = window.Tabs() ? window.Tabs()->Current() : nullptr;
        const QString oldPath = fromDir.filePath(QStringLiteral("图纸.sbcanvas"));
        const bool saved = session && window.Document()->SaveToFile(oldPath);
        DocumentController::SetMigrateConfirmForTest([](int) { return true; });
        window.Document()->MigrateCanvasesDirectory(fromDir.path(), toDir.path());
        DocumentController::SetMigrateConfirmForTest(nullptr);
        const QString newPath = QFileInfo(toDir.filePath(QStringLiteral("图纸.sbcanvas"))).absoluteFilePath();
        const bool fileMoved = QFileInfo::exists(newPath) && !QFileInfo::exists(oldPath);
        const bool sessionOk = session && session->FilePath() == newPath;
        const bool recentOk = window.Settings().recentCanvases.value(0) == newPath;
        const bool labelOk =
            window.Tabs() && window.Tabs()->Tabs()->tabText(window.Tabs()->IndexOf(session)) == QStringLiteral("图纸");
        ctx.Check(saved && fileMoved && sessionOk && recentOk && labelOk,
                  QStringLiteral("搬家后会话、最近列表与标签同步到新目录"), session ? session->FilePath() : QString());
    }

    // 5) 取消确认 → 一个文件都不动。
    {
        QTemporaryDir fromDir;
        QTemporaryDir toDir;
        const QString file = fromDir.filePath(QStringLiteral("keep.sbcanvas"));
        MainWindow window;
        const bool prepared = WriteBytes(file, "K");
        DocumentController::SetMigrateConfirmForTest([](int) { return false; });
        window.Document()->MigrateCanvasesDirectory(fromDir.path(), toDir.path());
        DocumentController::SetMigrateConfirmForTest(nullptr);
        ctx.Check(prepared && QFileInfo::exists(file) && QDir(toDir.path()).isEmpty(),
                  QStringLiteral("取消确认后不搬任何文件"), fromDir.path());
    }
}
