#pragma once

#include "app/PathUtils.h"

#include <QByteArray>
#include <QFile>
#include <QIODevice>
#include <QSaveFile>
#include <QString>
#include <functional>

// 破坏性文件操作的唯一口径，保存画布 / 写配置 / 备份 / 搬目录都走这里：
// 1) 覆盖写：用到一半就断也只留旧文件，绝不落半截新文件（QSaveFile 的临时文件 + 改名）；
// 2) 搬迁：先让新副本完整落地，再删旧副本；旧副本删不掉就撤掉新副本，
//    保证内容要么在旧处、要么在新处，不会两边同时没有，也不会两边各留一份。
namespace FileOps {

enum class WriteOutcome {
    OK,
    OPEN_FAILED,   // 目标写不进去（无权限、目录不存在、文件被占用）
    COMMIT_FAILED, // 内容写了一半没落成，旧文件原样保留
};

inline WriteOutcome WriteFile(const QString& path, const std::function<bool(QIODevice&)>& writer,
                              QIODevice::OpenMode mode = QIODevice::WriteOnly)
{
    QSaveFile file(path);
    if (!file.open(mode)) {
        return WriteOutcome::OPEN_FAILED;
    }
    if (!writer(file)) {
        // 放弃这次写：临时文件删掉，目标保持原样。
        file.cancelWriting();
        return WriteOutcome::COMMIT_FAILED;
    }
    return file.commit() ? WriteOutcome::OK : WriteOutcome::COMMIT_FAILED;
}

inline WriteOutcome WriteFile(const QString& path, const QByteArray& bytes,
                              QIODevice::OpenMode mode = QIODevice::WriteOnly)
{
    return WriteFile(path, [&bytes](QIODevice& device) { return device.write(bytes) == bytes.size(); }, mode);
}

// 同目录内搬迁单个文件；目标已存在会被覆盖，冲突与否由调用方先判。
inline bool MoveFile(const QString& source, const QString& target)
{
    // 目标是源自己：不写不删直接成功。走正常流程会把源当新副本写一遍、
    // 改名覆盖后再「删源」，删掉的正是刚搬好的那一份。
    if (PathUtils::SamePath(source, target)) {
        return true;
    }
    QFile from(source);
    if (!from.open(QIODevice::ReadOnly)) {
        return false;
    }
    const bool written = WriteFile(target, [&from](QIODevice& device) {
                             while (!from.atEnd()) {
                                 const QByteArray chunk = from.read(1 << 20);
                                 if (chunk.isEmpty() && from.error() != QFileDevice::NoError) {
                                     return false;
                                 }
                                 if (device.write(chunk) != chunk.size()) {
                                     return false;
                                 }
                             }
                             return true;
                         }) == WriteOutcome::OK;
    from.close();
    if (!written) {
        return false;
    }
    if (QFile::remove(source)) {
        return true;
    }
    // 源删不掉（被占用 / 只读）：撤掉刚落的副本，宁可搬不动，也不留两份分叉的内容。
    QFile::remove(target);
    return false;
}

} // namespace FileOps
