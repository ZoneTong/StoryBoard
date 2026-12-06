#include "app/CanvasDirectoryMigrator.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>

namespace {

// 复制到 .sbpart 再改名：跨盘与同名都不怕，且中途失败不会留下半截目标文件。
bool CopyFileTo(const QString& source, const QString& target)
{
    const QString partial = target + QStringLiteral(".sbpart");
    QFile::remove(partial);
    if (!QFile::copy(source, partial)) {
        QFile::remove(partial);
        return false;
    }
    QFile::remove(target);
    if (!QFile::rename(partial, target)) {
        QFile::remove(partial);
        return false;
    }
    return QFile::remove(source);
}

bool CopyTree(const QString& source, const QString& target, const QString& relativePrefix, QStringList* moved,
              QStringList* errors)
{
    if (!QDir().mkpath(target)) {
        errors->append(target);
        return false;
    }
    const QDir from(source);
    bool ok = true;
    for (const QFileInfo& info :
         from.entryInfoList(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System)) {
        // 符号链接一律跳过：搬过去只会留下指向旧目录的残链。
        if (info.isSymLink()) {
            continue;
        }
        const QString childTarget = target + QLatin1Char('/') + info.fileName();
        const QString childRelative = relativePrefix + QLatin1Char('/') + info.fileName();
        if (info.isDir()) {
            if (!CopyTree(info.absoluteFilePath(), childTarget, childRelative, moved, errors)) {
                ok = false;
            }
        } else if (QFileInfo::exists(childTarget) || !CopyFileTo(info.absoluteFilePath(), childTarget)) {
            errors->append(childTarget);
            ok = false;
        } else {
            moved->append(childRelative);
        }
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
        if (!QDir(info.absolutePath()).exists()) {
            continue;
        }
        if (info.isDir()) {
            const int pathsBefore = outcome.movedRelativePaths.size();
            QStringList errors;
            const bool copied =
                CopyTree(info.absoluteFilePath(), target, info.fileName(), &outcome.movedRelativePaths, &errors);
            if (copied && QDir(info.absoluteFilePath()).removeRecursively()) {
                ++outcome.moved;
                continue;
            }
            // 目录搬一半最怕新旧两处并存：复制成功但源没删掉时撤掉副本、回滚路径表，整目录算失败。
            if (copied) {
                QDir(target).removeRecursively();
            }
            outcome.movedRelativePaths.resize(pathsBefore);
            ++outcome.failed;
            outcome.errors.append(info.fileName());
            continue;
        }
        if (QFileInfo::exists(target)) {
            ++outcome.failed;
            outcome.errors.append(info.fileName());
            continue;
        }
        if (CopyFileTo(info.absoluteFilePath(), target)) {
            ++outcome.moved;
            outcome.movedRelativePaths.append(info.fileName());
        } else {
            ++outcome.failed;
            outcome.errors.append(info.fileName());
        }
    }
    return outcome;
}
