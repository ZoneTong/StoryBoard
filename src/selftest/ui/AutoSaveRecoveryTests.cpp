// 三条“只有把并发与多目录摆在一起才看得出来”的回归：
// 1) 自动备份在途写盘被取消后必须自删，而且这页不能从此不再备份（审查 3）；
// 2) 恢复目录要把配置文件同级与用户配置目录都扫一遍，按会话 id 去重（审查 8）；
// 3) 路径同一性统一走 PathUtils，先去 ./.. 再比，平台决定大小写（审查 9）。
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

        const QString upperCase = QDir(filesDir).filePath(QStringLiteral("PROBE.PNG"));
        const bool insensitive = PathUtils::PathCaseSensitivity() == Qt::CaseInsensitive;
        ctx.Check(PathUtils::SamePath(probe, upperCase) == insensitive,
                  QStringLiteral("Path case sensitivity follows the platform"),
                  QStringLiteral("insensitive=%1 same=%2")
                      .arg(insensitive ? 1 : 0)
                      .arg(PathUtils::SamePath(probe, upperCase) ? 1 : 0));
    }

    // 审查 8：候选目录的顺序与可写性，以及两个目录一起扫、按 id 去重。
    const QStringList candidates = AppSettings::RecoveryDirCandidates();
    ctx.Check(
        candidates.size() >= 2 &&
            PathUtils::SamePath(candidates.constFirst(),
                                QDir(QFileInfo(configPath).absolutePath()).filePath(QStringLiteral("recovery"))) &&
            PathUtils::SamePath(AppSettings::RecoveryDir(), candidates.constFirst()),
        QStringLiteral("Recovery lives beside the portable config, with the user folder as fallback"),
        QStringLiteral("candidates=%1 chosen=%2")
            .arg(candidates.join(QStringLiteral("|")))
            .arg(AppSettings::RecoveryDir()));

    const QString primaryDir = candidates.value(0);
    const QString legacyDir = candidates.value(1);
    const bool backupsWritten = WriteBackup(primaryDir, QStringLiteral("legacy-1"), QStringLiteral("Portable copy")) &&
                                WriteBackup(legacyDir, QStringLiteral("legacy-1"), QStringLiteral("Old copy")) &&
                                WriteBackup(legacyDir, QStringLiteral("legacy-2"), QStringLiteral("Legacy only"));
    // 只剩元数据的残片要顺手清掉。
    QDir().mkpath(primaryDir);
    QFile ghost(QDir(primaryDir).filePath(QStringLiteral("ghost-1.json")));
    if (ghost.open(QIODevice::WriteOnly)) {
        QJsonObject ghostMeta;
        ghostMeta.insert(QStringLiteral("sessionUuid"), QStringLiteral("ghost-1"));
        ghost.write(QJsonDocument(ghostMeta).toJson(QJsonDocument::Compact));
        ghost.close();
    }
    // 反向残片：只有场景没有元数据，同样进不了列表，也要清掉。
    QFile ghostScene(QDir(primaryDir).filePath(QStringLiteral("ghost-2.sbcanvas")));
    if (ghostScene.open(QIODevice::WriteOnly)) {
        ghostScene.write("{}");
        ghostScene.close();
    }
    // 跨目录配对：元数据在便携目录、场景落在用户目录（换配置目录之后会这样）。
    // 两边各缺一半不算残片，必须配对后当一条可恢复记录交出来。
    QDir().mkpath(primaryDir);
    QDir().mkpath(legacyDir);
    bool splitPrepared = false;
    {
        QJsonObject splitMeta;
        splitMeta.insert(QStringLiteral("format"), QStringLiteral("StoryBoardRecovery"));
        splitMeta.insert(QStringLiteral("version"), 1);
        splitMeta.insert(QStringLiteral("sessionUuid"), QStringLiteral("split-1"));
        splitMeta.insert(QStringLiteral("displayName"), QStringLiteral("Split copy"));
        QFile metaFile(BackupMetaPath(primaryDir, QStringLiteral("split-1")));
        const bool metaOk = metaFile.open(QIODevice::WriteOnly) &&
                            metaFile.write(QJsonDocument(splitMeta).toJson(QJsonDocument::Compact)) > 0;
        metaFile.close();
        QFile sceneFile(BackupScenePath(legacyDir, QStringLiteral("split-1")));
        const bool sceneOk = sceneFile.open(QIODevice::WriteOnly) && sceneFile.write("{}") > 0;
        sceneFile.close();
        splitPrepared = metaOk && sceneOk;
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
    QJsonObject legacyEntry;
    for (const QJsonObject& entry : recoverable) {
        if (entry.value(QStringLiteral("sessionUuid")).toString() == QStringLiteral("legacy-1")) {
            legacyEntry = entry;
        }
    }
    const QString legacyScene = legacyEntry.value(QStringLiteral("_scenePath")).toString();
    // 别的用例也可能在候选目录里留下备份，这里只认本用例摆进去的两份，不对总数下断言。
    QStringList recoveredIds;
    for (const QJsonObject& entry : recoverable) {
        recoveredIds.append(entry.value(QStringLiteral("sessionUuid")).toString());
    }
    ctx.Check(
        backupsWritten && recoveredIds.count(QStringLiteral("legacy-1")) == 1 &&
            recoveredIds.contains(QStringLiteral("legacy-2")),
        QStringLiteral("Both recovery folders are scanned and duplicate ids collapse to one entry"),
        QStringLiteral("ids=%1 written=%2").arg(recoveredIds.join(QStringLiteral(","))).arg(backupsWritten ? 1 : 0));
    ctx.Check(PathUtils::SamePath(QFileInfo(legacyScene).absolutePath(), primaryDir),
              QStringLiteral("The portable folder wins when both folders hold the same session"),
              QStringLiteral("scene=%1 primary=%2").arg(legacyScene, primaryDir));
    ctx.Check(!QFileInfo::exists(QDir(primaryDir).filePath(QStringLiteral("ghost-1.json"))),
              QStringLiteral("A metadata file without its scene file is cleaned up"));
    ctx.Check(!QFileInfo::exists(QDir(primaryDir).filePath(QStringLiteral("ghost-2.sbcanvas"))),
              QStringLiteral("A scene file without its metadata is cleaned up"));

    QJsonObject splitEntry;
    for (const QJsonObject& entry : recoverable) {
        if (entry.value(QStringLiteral("sessionUuid")).toString() == QStringLiteral("split-1")) {
            splitEntry = entry;
        }
    }
    const QString splitScene = splitEntry.value(QStringLiteral("_scenePath")).toString();
    ctx.Check(
        splitPrepared && !splitScene.isEmpty() &&
            PathUtils::SamePath(QFileInfo(splitScene).absolutePath(), legacyDir) &&
            QFileInfo::exists(BackupMetaPath(primaryDir, QStringLiteral("split-1"))) &&
            QFileInfo::exists(BackupScenePath(legacyDir, QStringLiteral("split-1"))),
        QStringLiteral("Meta and scene split across recovery folders pair up instead of being pruned"),
        QStringLiteral("scene=%1 prepared=%2 legacy=%3").arg(splitScene).arg(splitPrepared ? 1 : 0).arg(legacyDir));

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

    autoSave->Forget(session);
    AutoSaveService::SetWriteGateForTest(nullptr);
    SpinEventLoop(200);
    ctx.Check(!HasBackup(liveDir, recoveryId), QStringLiteral("Forgetting the session removes its backup"),
              QStringLiteral("id=%1").arg(recoveryId));
}
