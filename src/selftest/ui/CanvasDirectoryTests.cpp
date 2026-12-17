#include "app/CanvasDirectoryMigrator.h"
#include "app/CanvasSession.h"
#include "app/CanvasTabsController.h"
#include "app/DocumentController.h"
#include "app/FileOps.h"
#include "app/PathUtils.h"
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

QByteArray ReadBytes(const QString& path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        return QByteArray();
    }
    return file.readAll();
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
        ctx.Check(page.ChangeDirectoryButton() != nullptr,
                  QStringLiteral("The canvas folder row offers a change button"),
                  page.ChangeDirectoryButton() ? page.ChangeDirectoryButton()->text() : QStringLiteral("(missing)"));
        ctx.Check(page.MigrateCheck() && !page.MigrateCheck()->isEnabled(),
                  QStringLiteral("With an unchanged folder the migrate option stays disabled"), page.CanvasDirectory());
        // 恢复目录同样一行可改，默认落在 AppSettings 的默认目录上。
        ctx.Check(page.RecoveryChangeButton() != nullptr &&
                      PathUtils::SamePath(page.RecoveryDirectory(), AppSettings::DefaultRecoveryDir()),
                  QStringLiteral("The canvas page exposes one recovery folder, defaulting to the built-in one"),
                  page.RecoveryDirectory());
        page.SetCanvasesDirectory(newDir.path());
        ctx.Check(page.MigrateCheck()->isEnabled(), QStringLiteral("A non-empty old folder and a new place enable it"),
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
        ctx.Check(written && settings.canvasesDirectory.isEmpty(),
                  QStringLiteral("The folder is saved, the default stores an empty string"),
                  settings.canvasesDirectory);
        page.SetRecoveryDirectory(chosen.path());
        page.WriteTo(settings);
        const bool recoveryWritten = PathUtils::SamePath(settings.recoveryDirectory, QDir::cleanPath(chosen.path()));
        ctx.Check(recoveryWritten, QStringLiteral("The recovery folder is written back to the settings"),
                  settings.recoveryDirectory);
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
                  QStringLiteral("The old folder moves wholesale, failures never block"),
                  QStringLiteral("moved=%1 failed=%2 prepared=%3 errors=%4")
                      .arg(outcome.moved)
                      .arg(outcome.failed)
                      .arg(prepared)
                      .arg(outcome.errors.join(QLatin1Char(','))));
    }

    // 4) 搬家后打开的画布与最近列表都指向新路径，标签名不变。
    {
        QTemporaryDir fromDir;
        QTemporaryDir toDir;
        MainWindow window;
        CanvasSession* session = window.Tabs() ? window.Tabs()->Current() : nullptr;
        const QString oldPath = fromDir.filePath(QStringLiteral("drawing.sbcanvas"));
        const bool saved = session && window.Document()->SaveToFile(oldPath);
        DocumentController::SetMigrateConfirmForTest([](int) { return true; });
        window.Document()->MigrateCanvasesDirectory(fromDir.path(), toDir.path());
        DocumentController::SetMigrateConfirmForTest(nullptr);
        const QString newPath = QFileInfo(toDir.filePath(QStringLiteral("drawing.sbcanvas"))).absoluteFilePath();
        const bool fileMoved = QFileInfo::exists(newPath) && !QFileInfo::exists(oldPath);
        const bool sessionOk = session && PathUtils::SamePath(session->FilePath(), newPath);
        const bool recentOk = PathUtils::SamePath(window.Settings().recentCanvases.value(0), newPath);
        const bool labelOk = window.Tabs() && window.Tabs()->Tabs()->tabText(window.Tabs()->IndexOf(session)) ==
                                                  QStringLiteral("drawing");
        ctx.Check(saved && fileMoved && sessionOk && recentOk && labelOk,
                  QStringLiteral("The session, recents and tab follow the move"),
                  session ? session->FilePath() : QString());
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
                  QStringLiteral("Cancelling moves nothing"), fromDir.path());
    }

    // 6) 打开的画布搬家失败（新目录已有同名文件）→ 标签与最近列表留在旧路径，
    //    新目录里的同名文件不被当成自己的画布，保存也不会覆盖它。
    {
        QTemporaryDir fromDir;
        QTemporaryDir toDir;
        MainWindow window;
        CanvasSession* session = window.Tabs() ? window.Tabs()->Current() : nullptr;
        const QString oldPath = QFileInfo(fromDir.filePath(QStringLiteral("drawing.sbcanvas"))).absoluteFilePath();
        const QString conflictPath = toDir.filePath(QStringLiteral("drawing.sbcanvas"));
        const bool saved = session && window.Document()->SaveToFile(oldPath);
        const bool prepared = WriteBytes(conflictPath, "OLD");
        DocumentController::SetMigrateConfirmForTest([](int) { return true; });
        window.Document()->MigrateCanvasesDirectory(fromDir.path(), toDir.path());
        DocumentController::SetMigrateConfirmForTest(nullptr);
        const bool stayedOnOld = session && session->FilePath() == oldPath && QFileInfo::exists(oldPath);
        const bool conflictUntouched = ReadBytes(conflictPath) == QByteArray("OLD");
        const bool recentStayed = window.Settings().recentCanvases.value(0) == oldPath;
        ctx.Check(saved && prepared && stayedOnOld && conflictUntouched && recentStayed,
                  QStringLiteral("A failed move keeps the open canvas on the old path"),
                  session ? session->FilePath() : QString());
    }

    // 7) 子目录里单个文件冲突：已搬走的文件不许被"整树回滚"删掉，源里剩下的也不许丢。
    //    判据是内容不会同时从新旧两处消失。
    {
        QTemporaryDir fromDir;
        QTemporaryDir toDir;
        const QString sourceA = fromDir.filePath(QStringLiteral("album/a.png"));
        const QString sourceB = fromDir.filePath(QStringLiteral("album/b.png"));
        const QString targetB = toDir.filePath(QStringLiteral("album/b.png"));
        const bool prepared = WriteBytes(sourceA, "A") && WriteBytes(sourceB, "B") && WriteBytes(targetB, "OLD");
        const CanvasDirectoryMigrator::Outcome outcome =
            CanvasDirectoryMigrator::MoveContents(fromDir.path(), toDir.path());
        const QString movedA = toDir.filePath(QStringLiteral("album/a.png"));
        ctx.Check(prepared && ReadBytes(movedA) == QByteArray("A") && !QFileInfo::exists(sourceA) &&
                      ReadBytes(sourceB) == QByteArray("B") && ReadBytes(targetB) == QByteArray("OLD") &&
                      outcome.failed == 1,
                  QStringLiteral("A failing subdirectory move never drops files that already moved"),
                  QStringLiteral("failed=%1 movedA=%2 keptB=%3 errors=%4")
                      .arg(outcome.failed)
                      .arg(ReadBytes(movedA))
                      .arg(QFileInfo::exists(sourceB) ? 1 : 0)
                      .arg(outcome.errors.join(QLatin1Char(','))));
    }

    // 9) 自己搬给自己、或把新目录放进旧目录里：一个文件都不许动，更不许把自己删掉。
    {
        QTemporaryDir dir;
        const QString keep = dir.filePath(QStringLiteral("keep.sbcanvas"));
        const bool prepared = WriteBytes(keep, "KEEP");
        const bool selfMoved = FileOps::MoveFile(keep, keep);

        QTemporaryDir nested;
        const QString fromDir = nested.filePath(QStringLiteral("from"));
        const QString inside = fromDir + QStringLiteral("/inner");
        const bool seeded = WriteBytes(fromDir + QStringLiteral("/a.sbcanvas"), "A") &&
                            WriteBytes(fromDir + QStringLiteral("/sub/b.png"), "B");
        const CanvasDirectoryMigrator::Outcome outcome = CanvasDirectoryMigrator::MoveContents(fromDir, inside);
        ctx.Check(prepared && selfMoved && ReadBytes(keep) == QByteArray("KEEP"),
                  QStringLiteral("Moving a file onto itself keeps its content"), ReadBytes(keep));
        ctx.Check(seeded && outcome.moved == 0 && outcome.failed == 0 &&
                      ReadBytes(fromDir + QStringLiteral("/a.sbcanvas")) == QByteArray("A") &&
                      ReadBytes(fromDir + QStringLiteral("/sub/b.png")) == QByteArray("B") &&
                      !QFileInfo::exists(inside + QStringLiteral("/a.sbcanvas")),
                  QStringLiteral("Moving a folder into its own subfolder touches nothing"),
                  QStringLiteral("moved=%1 failed=%2").arg(outcome.moved).arg(outcome.failed));
    }

    // 8) 统一的原子写：写到一半放弃 / 打不开目标，旧文件都原样保留，不留半截新文件。
    {
        QTemporaryDir dir;
        const QString path = dir.filePath(QStringLiteral("note.txt"));
        const bool prepared = WriteBytes(path, "OLD");
        const FileOps::WriteOutcome abandoned = FileOps::WriteFile(path, [](QIODevice& device) {
            device.write("NEW");
            return false;
        });
        const FileOps::WriteOutcome missing =
            FileOps::WriteFile(dir.filePath(QStringLiteral("no-such-dir/note.txt")), QByteArray("NEW"));
        ctx.Check(prepared && abandoned == FileOps::WriteOutcome::COMMIT_FAILED &&
                      missing == FileOps::WriteOutcome::OPEN_FAILED && ReadBytes(path) == QByteArray("OLD"),
                  QStringLiteral("An abandoned or unopenable write keeps the old file intact"),
                  QStringLiteral("abandoned=%1 missing=%2 bytes=%3")
                      .arg(int(abandoned))
                      .arg(int(missing))
                      .arg(ReadBytes(path)));
    }

    // 10) 软链接本身也是内容：顶层与子目录里的链接都要搬链接本体，旧目录清掉时不丢入口。
    //     Windows 建链接要权限；建不出来时链接从未存在，会话只校验迁移干净完成、不残留链接文件。
    {
        QTemporaryDir dir;
        const QString fileTarget = dir.filePath(QStringLiteral("shared/pic.png"));
        const QString fromDir = dir.filePath(QStringLiteral("from"));
        const QString toDir = dir.filePath(QStringLiteral("to"));
        const QString topLink = fromDir + QStringLiteral("/top-link.png");
        const QString nestedLink = fromDir + QStringLiteral("/album/inner-link.png");
        const bool prepared = WriteBytes(fileTarget, "PNG") && QDir().mkpath(fromDir + QStringLiteral("/album"));
        const bool madeTop = prepared && FileOps::CreateSymlink(fileTarget, topLink, false);
        const bool madeNested = madeTop && FileOps::CreateSymlink(fileTarget, nestedLink, false);
        // 相对链接指树内文件：搬完必须改指新树里的同一份内容，而不是断在旧目录。
        const QString relativeLink = fromDir + QStringLiteral("/album/rel-link.png");
        const bool madeRelative = madeNested && WriteBytes(fromDir + QStringLiteral("/album/pic.png"), "R") &&
                                  FileOps::CreateSymlink(QStringLiteral("pic.png"), relativeLink, false);
        const CanvasDirectoryMigrator::Outcome outcome = CanvasDirectoryMigrator::MoveContents(fromDir, toDir);
        const QString movedTop = toDir + QStringLiteral("/top-link.png");
        const QString movedNested = toDir + QStringLiteral("/album/inner-link.png");
        if (madeTop) {
            ctx.Check(QFileInfo(movedTop).isSymLink() && ReadBytes(movedTop) == QByteArray("PNG") &&
                          !QFileInfo::exists(topLink) && madeNested && QFileInfo(movedNested).isSymLink() &&
                          ReadBytes(movedNested) == QByteArray("PNG") && outcome.failed == 0,
                      QStringLiteral("Symbolic links move as links, top level and nested alike"),
                      QStringLiteral("failed=%1 top=%2 nested=%3")
                          .arg(outcome.failed)
                          .arg(QFileInfo(movedTop).isSymLink() ? 1 : 0)
                          .arg(QFileInfo(movedNested).isSymLink() ? 1 : 0));
            const QString movedRelative = toDir + QStringLiteral("/album/rel-link.png");
            const QString expectedTarget = QFileInfo(toDir + QStringLiteral("/album/pic.png")).absoluteFilePath();
            ctx.Check(
                madeRelative && QFileInfo(movedRelative).isSymLink() &&
                    QFileInfo(movedRelative).symLinkTarget() == expectedTarget &&
                    ReadBytes(movedRelative) == QByteArray("R"),
                QStringLiteral("A relative link into the moved tree is re-pointed at the new tree"),
                QStringLiteral("target=%1 expected=%2").arg(QFileInfo(movedRelative).symLinkTarget(), expectedTarget));
        } else {
            // 建不出链接的会话里链接从未存在（创建与搬移走同一 Win32 API，能建就能搬），
            // 迁移应当干净完成：不报失败，也不残留任何链接文件。
            ctx.Check(outcome.failed == 0 && !QFileInfo::exists(topLink) && !QFileInfo::exists(nestedLink) &&
                          !QFileInfo::exists(relativeLink),
                      QStringLiteral("Without link permission the migration completes cleanly and leaves no links"),
                      QStringLiteral("failed=%1 top=%2 nested=%3 relative=%4")
                          .arg(outcome.failed)
                          .arg(QFileInfo::exists(topLink) ? 1 : 0)
                          .arg(QFileInfo::exists(nestedLink) ? 1 : 0)
                          .arg(QFileInfo::exists(relativeLink) ? 1 : 0));
        }
    }
}
