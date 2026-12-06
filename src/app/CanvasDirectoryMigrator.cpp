#include "app/CanvasDirectoryMigrator.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>

namespace {

// 单个文件原子搬迁：复制到 .sbpart 再改名，目标落地后才删源。
// 源删不掉时必须把刚落的副本撤掉，否则新旧两处并存；源还在，撤副本不会丢内容。
bool MoveFile(const QString& source, const QString& target)
{
    const QString partial = target + QStringLiteral(".sbpart");
    QFile::remove(partial);
    if (!QFile::copy(source, partial)) {
        QFile::remove(partial);
        return false;
    }
    // 复制跨盘、同名都不怕：改名是最后一步，失败时目标位置不会有半截文件。
    QFile::remove(target);
    if (!QFile::rename(partial, target)) {
        QFile::remove(partial);
        return false;
    }
    if (QFile::remove(source)) {
        return true;
    }
    QFile::remove(target);
    return false;
}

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
        } else if (MoveFile(info.absoluteFilePath(), childTarget)) {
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
        if (MoveFile(info.absoluteFilePath(), target)) {
            ++outcome.moved;
            outcome.movedRelativePaths.append(info.fileName());
        } else {
            ++outcome.failed;
            outcome.errors.append(info.fileName());
        }
    }
    return outcome;
}
