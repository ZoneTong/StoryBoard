// 三条“只有把并发与多目录摆在一起才看得出来”的回归：
// 1) 自动备份在途写盘被取消后必须自删，而且这页不能从此不再备份（审查 3）；
// 2) 恢复目录要把配置文件同级与用户配置目录都扫一遍，按会话 id 去重（审查 8）；
// 3) 路径同一性统一走 PathUtils，先去 ./.. 再比，一律不区分大小写（标签口径，审查 9）。
#include "app/AutoSaveService.h"
#include "app/CanvasSession.h"
#include "app/CanvasTabsController.h"
#include "app/PathUtils.h"
#include "app/Settings.h"
#include "items/shapes/ShapeFactory.h"
#include "scene/CanvasScene.h"
#include "selftest/core/SelfTestContext.h"
#include "selftest/core/SelftestEntries.h"
#include "ui/mainwindow/MainWindow.h"

#include <QApplication>
#include <QColor>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QList>
#include <QStringList>
#include <QThread>
#include <QUndoStack>
#include <atomic>

namespace {

QString BackupScenePath(const QString& directory, const QString& id)
{
    return QDir(directory).filePath(id + QStringLiteral(".sbcanvas"));
}

QString BackupMetaPath(const QString& directory, const QString& id)
{
    return QDir(directory).filePath(id + QStringLiteral(".json"));
}

// 手工摆一份“上一次崩溃留下的备份”：场景文件只要有内容就够，元数据按真实格式写。
bool WriteBackup(const QString& directory, const QString& id, const QString& displayName)
{
    QDir().mkpath(directory);
    QFile scene(BackupScenePath(directory, id));
    if (!scene.open(QIODevice::WriteOnly)) {
        return false;
    }
    scene.write("{}");
    scene.close();

    QJsonObject meta;
    meta.insert(QStringLiteral("format"), QStringLiteral("StoryBoardRecovery"));
    meta.insert(QStringLiteral("version"), 1);
    meta.insert(QStringLiteral("sessionUuid"), id);
    meta.insert(QStringLiteral("displayName"), displayName);
    meta.insert(QStringLiteral("savedAt"), QStringLiteral("2026-12-01T10:00:00"));
    QFile metaFile(BackupMetaPath(directory, id));
    if (!metaFile.open(QIODevice::WriteOnly)) {
        return false;
    }
    metaFile.write(QJsonDocument(meta).toJson(QJsonDocument::Compact));
    metaFile.close();
    return true;
}

bool HasBackup(const QString& directory, const QString& id)
{
    return QFileInfo::exists(BackupScenePath(directory, id)) || QFileInfo::exists(BackupMetaPath(directory, id));
}

QByteArray ReadBackupBytes(const QString& directory, const QString& id)
{
    QFile file(BackupScenePath(directory, id));
    if (!file.open(QIODevice::ReadOnly)) {
        return QByteArray();
    }
    return file.readAll();
}

// 自检里没有事件循环在跑，手工转几圈并等待给定毫秒数。
void SpinEventLoop(int milliseconds)
{
    const int steps = qMax(1, milliseconds / 10);
    for (int i = 0; i < steps; ++i) {
        QApplication::processEvents();
        QThread::msleep(10);
    }
}

bool WaitForBackup(const QString& directory, const QString& id, int milliseconds)
{
    for (int waited = 0; waited < milliseconds; waited += 10) {
        if (HasBackup(directory, id)) {
            return true;
        }
        QApplication::processEvents();
        QThread::msleep(10);
    }
    return HasBackup(directory, id);
}

} // namespace

void selftest::RunAutoSaveRecoveryTests(Context& ctx)
{
    const QString root = QDir(ctx.workDirectory).filePath(QStringLiteral("autosave-cases"));
    QDir(root).removeRecursively();
    QDir().mkpath(root);

    // 便携口径：配置文件放在自己的目录里，恢复目录跟着它走。
    const QString configPath = QDir(root).filePath(QStringLiteral("portable/StoryBoard.ini"));
    QDir().mkpath(QFileInfo(configPath).absolutePath());
    qputenv("STORYBOARD_CONFIG", configPath.toLocal8Bit());

    // 审查 9：路径同一性。
    {
        const QString filesDir = QDir(root).filePath(QStringLiteral("files"));
        QDir().mkpath(filesDir);
        const QString probe = QDir(filesDir).filePath(QStringLiteral("probe.png"));
        QFile probeFile(probe);
        const bool written = probeFile.open(QIODevice::WriteOnly);
        if (written) {
            probeFile.write("x");
            probeFile.close();
        }

        const QString dotted = QDir(filesDir).filePath(QStringLiteral("./probe.png"));
        const QString backtracked = QDir(filesDir).filePath(QStringLiteral("nested/../probe.png"));
        const QString other = QDir(filesDir).filePath(QStringLiteral("probe2.png"));
        ctx.Check(written && PathUtils::SamePath(probe, dotted) && PathUtils::SamePath(probe, backtracked) &&
                      !PathUtils::SamePath(probe, other) && !PathUtils::SamePath(QString(), probe),
                  QStringLiteral("Path identity resolves dot segments and rejects different files"),
                  QStringLiteral("dotted=%1 back=%2 other=%3")
                      .arg(PathUtils::SamePath(probe, dotted) ? 1 : 0)
                      .arg(PathUtils::SamePath(probe, backtracked) ? 1 : 0)
                      .arg(PathUtils::SamePath(probe, other) ? 1 : 0));

        // 包含判定：要真隔一层斜杠，同名前缀的兄弟目录不算，自己也不算「在自己里面」。
        const QString sibling = filesDir + QStringLiteral("x");
        ctx.Check(PathUtils::IsInside(probe, filesDir) && !PathUtils::IsInside(sibling, filesDir) &&
                      !PathUtils::IsInside(filesDir, filesDir),
                  QStringLiteral("Path containment needs a real separator and excludes the folder itself"),
                  QStringLiteral("inside=%1 sibling=%2 self=%3")
                      .arg(PathUtils::IsInside(probe, filesDir) ? 1 : 0)
                      .arg(PathUtils::IsInside(sibling, filesDir) ? 1 : 0)
                      .arg(PathUtils::IsInside(filesDir, filesDir) ? 1 : 0));

        // 两个都存在的文件：判定结果跟盘上真名一致。Windows 上它们是同一文件，
        // Linux 上 A.png 与 a.png 是两个文件，标签不能被合并成一个。
        const QString firstCase = QDir(filesDir).filePath(QStringLiteral("pair.png"));
        const QString secondCase = QDir(filesDir).filePath(QStringLiteral("PAIR.png"));
        QFile firstFile(firstCase);
        const bool wroteFirst = firstFile.open(QIODevice::WriteOnly);
        firstFile.close();
        QFile secondFile(secondCase);
        const bool wroteSecond = secondFile.open(QIODevice::WriteOnly);
        if (wroteSecond) {
            secondFile.write("second");
        }
        secondFile.close();
        // 盘上是不是同一份文件，用内容说话：往 PAIR.png 写一段，再读 pair.png，读得到就是同一份。
        // 不拿 canonical 当基准——它保留调用方传入的写法，Windows 上会把大小写变体算成两份。
        QFile reader(firstCase);
        const bool readBack = reader.open(QIODevice::ReadOnly);
        const bool sameRealFile = readBack && reader.readAll() == QByteArrayLiteral("second");
        reader.close();
        ctx.Check(wroteFirst && wroteSecond && PathUtils::SamePath(firstCase, secondCase) == sameRealFile,
                  QStringLiteral("Existing files are matched by their on-disk name, not by case folding"),
                  QStringLiteral("sameRealFile=%1 same=%2")
                      .arg(sameRealFile ? 1 : 0)
                      .arg(PathUtils::SamePath(firstCase, secondCase) ? 1 : 0));

        const QString upperCase = QDir(filesDir).filePath(QStringLiteral("PROBE.PNG"));
        ctx.Check(PathUtils::PathCaseSensitivity() == Qt::CaseInsensitive && PathUtils::SamePath(probe, upperCase),
                  QStringLiteral("Path identity ignores case so one canvas never opens twice"),
                  QStringLiteral("same=%1").arg(PathUtils::SamePath(probe, upperCase) ? 1 : 0));
    }

    // 审查 8：恢复目录只有一个，没配置时用默认目录，配置后只认配置的那个。
    const QString defaultDir = AppSettings::DefaultRecoveryDir();
    ctx.Check(!defaultDir.isEmpty() && PathUtils::SamePath(AppSettings::RecoveryDir(), defaultDir),
              QStringLiteral("Recovery uses one default folder until a different one is configured"),
              QStringLiteral("dir=%1 default=%2").arg(AppSettings::RecoveryDir(), defaultDir));

    const QString recoveryDir = AppSettings::RecoveryDir();
    const bool backupsWritten = WriteBackup(recoveryDir, QStringLiteral("recover-1"), QStringLiteral("First copy")) &&
                                WriteBackup(recoveryDir, QStringLiteral("recover-2"), QStringLiteral("Second copy"));
    // 只剩元数据的残片要顺手清掉。
    QDir().mkpath(recoveryDir);
    QFile ghost(QDir(recoveryDir).filePath(QStringLiteral("ghost-1.json")));
    if (ghost.open(QIODevice::WriteOnly)) {
        QJsonObject ghostMeta;
        ghostMeta.insert(QStringLiteral("sessionUuid"), QStringLiteral("ghost-1"));
        ghost.write(QJsonDocument(ghostMeta).toJson(QJsonDocument::Compact));
        ghost.close();
    }
    // 反向残片：只有场景没有元数据，同样进不了列表，也要清掉。
    QFile ghostScene(QDir(recoveryDir).filePath(QStringLiteral("ghost-2.sbcanvas")));
    if (ghostScene.open(QIODevice::WriteOnly)) {
        ghostScene.write("{}");
        ghostScene.close();
    }

    MainWindow window;
    window.resize(1100, 760);
    window.show();
    QApplication::processEvents();

    AutoSaveService* autoSave = window.AutoSave();
    if (!autoSave) {
        ctx.Check(false, QStringLiteral("The window owns an auto-save service"));
        return;
    }

    const QList<QJsonObject> recoverable = autoSave->CollectRecoverableForTest();
    QJsonObject firstEntry;
    for (const QJsonObject& entry : recoverable) {
        if (entry.value(QStringLiteral("sessionUuid")).toString() == QStringLiteral("recover-1")) {
            firstEntry = entry;
        }
    }
    const QString firstScene = firstEntry.value(QStringLiteral("_scenePath")).toString();
    QStringList recoveredIds;
    for (const QJsonObject& entry : recoverable) {
        recoveredIds.append(entry.value(QStringLiteral("sessionUuid")).toString());
    }
    ctx.Check(backupsWritten && recoveredIds.count(QStringLiteral("recover-1")) == 1 &&
                  recoveredIds.contains(QStringLiteral("recover-2")),
              QStringLiteral("The recovery folder is scanned and each session appears once"),
              QStringLiteral("ids=%1 written=%2").arg(recoveredIds.join(QLatin1Char(',')), backupsWritten ? 1 : 0));
    ctx.Check(PathUtils::SamePath(QFileInfo(firstScene).absolutePath(), recoveryDir),
              QStringLiteral("A recovered scene points back into the recovery folder"),
              QStringLiteral("scene=%1 dir=%2").arg(firstScene, recoveryDir));
    ctx.Check(!QFileInfo::exists(QDir(recoveryDir).filePath(QStringLiteral("ghost-1.json"))),
              QStringLiteral("A metadata file without its scene file is cleaned up"));
    ctx.Check(!QFileInfo::exists(QDir(recoveryDir).filePath(QStringLiteral("ghost-2.sbcanvas"))),
              QStringLiteral("A scene file without its metadata is cleaned up"));

    // 审查 3：在途快照被取消后自删，且这页还能继续备份。
    CanvasSession* session = window.Tabs() ? window.Tabs()->Current() : nullptr;
    if (!session || !session->Scene()) {
        ctx.Check(false, QStringLiteral("The window has a current session"));
        return;
    }
    CanvasScene* scene = session->Scene();
    const QString recoveryId = session->RecoveryId();
    const QString liveDir = AppSettings::RecoveryDir();

    std::atomic<int> gate{1};
    AutoSaveService::SetWriteGateForTest(&gate);
    auto* item = ShapeFactory::Create(ShapeType::RECTANGLE);
    item->SetContentSize(QSizeF(120.0, 80.0));
    scene->AddItemsWithUndo({item}, QStringLiteral("Add rect"));
    autoSave->TriggerNowForTest();
    SpinEventLoop(120);
    const bool blockedBeforeCancel = !HasBackup(liveDir, recoveryId);

    // 保存成功（等价于用户落盘）：在途快照作废。
    autoSave->MarkSaved(session);
    gate.store(0);
    SpinEventLoop(400);
    ctx.Check(blockedBeforeCancel && !HasBackup(liveDir, recoveryId),
              QStringLiteral("A cancelled snapshot leaves nothing behind in the recovery folder"),
              QStringLiteral("blocked=%1 dir=%2 id=%3").arg(blockedBeforeCancel ? 1 : 0).arg(liveDir, recoveryId));

    // 再改一次：状态没被“取消”卡住，仍会正常备份。
    auto* second = ShapeFactory::Create(ShapeType::RECTANGLE);
    second->SetContentSize(QSizeF(80.0, 60.0));
    second->setPos(QPointF(40.0, 40.0));
    scene->AddItemsWithUndo({second}, QStringLiteral("Add second rect"));
    autoSave->TriggerNowForTest();
    const bool backedUpAgain = WaitForBackup(liveDir, recoveryId, 3000);
    ctx.Check(backedUpAgain, QStringLiteral("The canvas is backed up again after a cancelled snapshot"),
              QStringLiteral("id=%1 dir=%2").arg(recoveryId, liveDir));

    // 写盘失败不许记成「已备份」：否则这一版改动永久丢失兜底，用户以为还有备份。
    // 用只读恢复目录造一次真实失败，恢复权限后再触发，必须把这一版补上。
    auto* third = ShapeFactory::Create(ShapeType::RECTANGLE);
    third->SetContentSize(QSizeF(60.0, 40.0));
    third->setPos(QPointF(200.0, 120.0));
    scene->AddItemsWithUndo({third}, QStringLiteral("Add third rect"));
    const QByteArray beforeFailure = ReadBackupBytes(liveDir, recoveryId);
    QFile::setPermissions(liveDir, QFileDevice::ReadOwner | QFileDevice::ExeOwner);
    QFile permissionProbe(QDir(liveDir).filePath(QStringLiteral("write-probe")));
    const bool blocked = !permissionProbe.open(QIODevice::WriteOnly);
    permissionProbe.close();
    permissionProbe.remove();
    autoSave->TriggerNowForTest();
    SpinEventLoop(600);
    const QByteArray afterFailure = ReadBackupBytes(liveDir, recoveryId);
    QFile::setPermissions(liveDir, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
    autoSave->TriggerNowForTest();
    WaitForBackup(liveDir, recoveryId, 3000);
    SpinEventLoop(300);
    const QByteArray afterRetry = ReadBackupBytes(liveDir, recoveryId);
    if (blocked) {
        ctx.Check(!beforeFailure.isEmpty() && afterFailure == beforeFailure && afterRetry != beforeFailure,
                  QStringLiteral("A failed snapshot is retried instead of being counted as backed up"),
                  QStringLiteral("sameAfterFail=%1 retriedDiffers=%2 dir=%3")
                      .arg(afterFailure == beforeFailure ? 1 : 0)
                      .arg(afterRetry != beforeFailure ? 1 : 0)
                      .arg(liveDir));
    }

    // 元数据位置被同名目录占住：场景写得进去、元数据写不进。整对必须算失败，
    // 否则场景被当孤儿清掉、这一版又被记成「已备份」，崩溃就真丢了。
    {
        auto* fourth = ShapeFactory::Create(ShapeType::RECTANGLE);
        fourth->SetContentSize(QSizeF(50.0, 30.0));
        fourth->setPos(QPointF(320.0, 200.0));
        const QByteArray beforeFourth = ReadBackupBytes(liveDir, recoveryId);
        scene->AddItemsWithUndo({fourth}, QStringLiteral("Add fourth rect"));
        const QString metaBlocker = BackupMetaPath(liveDir, recoveryId);
        QFile::remove(metaBlocker); // 先腾出位置，再用同名目录占住
        const bool blockedByDir = QDir().mkpath(metaBlocker);
        autoSave->TriggerNowForTest();
        SpinEventLoop(600);
        const QByteArray afterBlocked = ReadBackupBytes(liveDir, recoveryId);
        QDir(metaBlocker).removeRecursively();
        autoSave->TriggerNowForTest();
        SpinEventLoop(800);
        const QByteArray afterFourth = ReadBackupBytes(liveDir, recoveryId);
        // 挡着的时候这一版不该落盘：要么旧内容原样，要么整对清掉；解挡后必须补上新的这版。
        const bool noNewContent = afterBlocked.isEmpty() || afterBlocked == beforeFourth;
        ctx.Check(blockedByDir && !beforeFourth.isEmpty() && noNewContent && afterFourth != beforeFourth &&
                      QFileInfo::exists(BackupMetaPath(liveDir, recoveryId)),
                  QStringLiteral("A snapshot whose metadata cannot be written counts as failed and is retried"),
                  QStringLiteral("blocked=%1 noNewContent=%2 retried=%3")
                      .arg(blockedByDir ? 1 : 0)
                      .arg(noNewContent ? 1 : 0)
                      .arg(afterFourth != beforeFourth ? 1 : 0));
    }

    autoSave->Forget(session);
    AutoSaveService::SetWriteGateForTest(nullptr);
    SpinEventLoop(200);
    ctx.Check(!HasBackup(liveDir, recoveryId), QStringLiteral("Forgetting the session removes its backup"),
              QStringLiteral("id=%1").arg(recoveryId));

    // 换恢复目录：只认设置里的那一个，默认目录不再参与。
    const QString customDir = QDir(root).filePath(QStringLiteral("custom-recovery"));
    AppSettings configured;
    configured.Load();
    configured.recoveryDirectory = customDir;
    const bool savedConfigured = configured.Save();
    ctx.Check(savedConfigured && PathUtils::SamePath(AppSettings::RecoveryDir(), customDir),
              QStringLiteral("A configured recovery folder replaces the default one"),
              QStringLiteral("dir=%1 expected=%2").arg(AppSettings::RecoveryDir(), customDir));

    // 恢复目录在运行期被删掉（用户清理 / 外部工具）：下一轮备份前必须补建。
    // 路径可以缓存，目录不能——缓存后只返回路径不摸盘，备份会全部静默写失败。
    {
        const bool removed = QDir(customDir).removeRecursively();
        AppSettings::EnsureRecoveryDir();
        ctx.Check(removed && QDir(customDir).exists(),
                  QStringLiteral("A recovery folder deleted at runtime is recreated before the next backup"),
                  QStringLiteral("removed=%1 exists=%2").arg(removed ? 1 : 0).arg(QDir(customDir).exists() ? 1 : 0));
    }
}
