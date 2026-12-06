#include "app/CanvasDirectoryMigrator.h"

#include "app/FileOps.h"
#include "app/PathUtils.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>

namespace {

// 逐文件搬一棵子树：每个文件独立成败，绝不"整树回滚"。
// 回滚整树会删掉已经搬走的文件剩下的唯一副本，等于数据丢失。
bool MoveTree(const QString& sourceDir, const QString& targetDir, const QString& relativePrefix, QStringList* moved,
              QStringList* errors)
{
    if (!QDir().mkpath(targetDir)) {
        errors->append(targetDir);
        return false;
    }
    const QDir from(sourceDir);
    bool ok = true;
    for (const QFileInfo& info :
         from.entryInfoList(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System)) {
        // 符号链接一律跳过：搬过去只会留下指向旧目录的残链。
        if (info.isSymLink()) {
            continue;
        }
        const QString childTarget = targetDir + QLatin1Char('/') + info.fileName();
        const QString childRelative = relativePrefix + QLatin1Char('/') + info.fileName();
        if (info.isDir()) {
            if (!MoveTree(info.absoluteFilePath(), childTarget, childRelative, moved, errors)) {
                ok = false;
            }
        } else if (QFileInfo::exists(childTarget)) {
            errors->append(childTarget);
            ok = false;
        } else if (FileOps::MoveFile(info.absoluteFilePath(), childTarget)) {
            moved->append(childRelative);
        } else {
            errors->append(childTarget);
            ok = false;
        }
    }
    if (ok) {
        // 内容都搬走了才收空目录；删不掉只是留个空壳，不算失败。
        QDir(sourceDir).removeRecursively();
    }
    return ok;
}

} // namespace

CanvasDirectoryMigrator::Outcome CanvasDirectoryMigrator::MoveContents(const QString& fromDir, const QString& toDir)
{
    Outcome outcome;
    QDir from(fromDir);
    const QString targetRoot = QFileInfo(toDir).absoluteFilePath();
    // 新目录就在旧目录里面：列目录时会把自己也算进去，越搬越深，最后连删带搬把内容清空。
    // 这种请求一个文件都不动，交给上层提示用户换个位置。
    if (PathUtils::IsSameOrInside(targetRoot, fromDir)) {
        return outcome;
    }
    QDir().mkpath(targetRoot);
    const QFileInfoList entries =
        from.entryInfoList(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System);
    for (const QFileInfo& info : entries) {
        if (info.isSymLink()) {
            continue;
        }
        const QString target = targetRoot + QLatin1Char('/') + info.fileName();
        if (info.isDir()) {
            // 目录按顶层条目计一次成败；里面已经搬走的文件仍记进 movedRelativePaths，标签路径照样跟着走。
            QStringList errors;
            if (MoveTree(info.absoluteFilePath(), target, info.fileName(), &outcome.movedRelativePaths, &errors)) {
                ++outcome.moved;
            } else {
                ++outcome.failed;
                outcome.errors.append(info.fileName());
            }
            continue;
        }
        if (QFileInfo::exists(target)) {
            ++outcome.failed;
            outcome.errors.append(info.fileName());
            continue;
        }
        if (FileOps::MoveFile(info.absoluteFilePath(), target)) {
            ++outcome.moved;
            outcome.movedRelativePaths.append(info.fileName());
        } else {
            ++outcome.failed;
            outcome.errors.append(info.fileName());
        }
    }
    return outcome;
}
