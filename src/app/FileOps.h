#pragma once

#include "app/PathUtils.h"

#include <QByteArray>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QIODevice>
#include <QSaveFile>
#include <QString>
#include <functional>

#ifdef Q_OS_WIN
#include <QtCore/qt_windows.h>
#else
#include <unistd.h>
#endif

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

// 链接原文：相对链接必须保持相对写法，Qt 的 symLinkTarget() 只给解析后的绝对路径，
// 这里按平台取原始文本；取不到返回空串。
inline QString RawSymlinkTarget(const QString& path)
{
#ifdef Q_OS_WIN
    return QFileInfo(path).symLinkTarget();
#else
    const QByteArray encoded = QFile::encodeName(path);
    // readlink 不会因为缓冲区小就报错，只会静默截断：读到满就翻倍重读，
    // 免得把一个被截短的目标当成真目标重建出一条错链，还把原链接删了。
    QByteArray buffer(1024, Qt::Uninitialized);
    for (;;) {
        const ssize_t size = ::readlink(encoded.constData(), buffer.data(), static_cast<size_t>(buffer.size()));
        if (size < 0) {
            return QString();
        }
        if (size < buffer.size()) {
            return QFile::decodeName(QByteArray(buffer.constData(), static_cast<int>(size)));
        }
        if (buffer.size() >= (1 << 20)) {
            return QString();
        }
        buffer.resize(buffer.size() * 2);
    }
#endif
}

inline bool CreateSymlink(const QString& linkText, const QString& linkPath, bool isDirectory)
{
#ifdef Q_OS_WIN
    // 0x2 = SYMBOLIC_LINK_FLAG_ALLOW_UNPRIVILEGED_CREATE（开发者模式下免管理员），
    // 0x1 = SYMBOLIC_LINK_FLAG_DIRECTORY。旧系统不认这个标志时直接失败，交给调用方保留源链接。
    DWORD flags = 0x2;
    if (isDirectory) {
        flags |= 0x1;
    }
    return ::CreateSymbolicLinkW(reinterpret_cast<LPCWSTR>(linkPath.utf16()),
                                 reinterpret_cast<LPCWSTR>(linkText.utf16()), flags) != 0;
#else
    Q_UNUSED(isDirectory);
    return ::symlink(QFile::encodeName(linkText).constData(), QFile::encodeName(linkPath).constData()) == 0;
#endif
}

// 删链接本身（不是它指向的内容）。Windows 上指向目录的链接要用 RemoveDirectoryW，
// DeleteFileW 删不掉；Unix 上 unlink 对任何链接都有效。
inline bool RemoveSymlink(const QString& path, bool targetIsDirectory)
{
#ifdef Q_OS_WIN
    if (targetIsDirectory && ::RemoveDirectoryW(reinterpret_cast<LPCWSTR>(path.utf16())) != 0) {
        return true;
    }
#else
    Q_UNUSED(targetIsDirectory);
#endif
    return QFile::remove(path);
}

// 软链接本身也是内容：只搬目标文件、把链接留在旧目录，旧目录一清入口就没了。
// 绝对链接指向同一个绝对目标；相对链接按源位置解析后，再写成新位置下的相对路径，
// 否则链接跟着搬一遭就断了。链接目标落在被搬的树里时，改成指向新树里的对应位置。
inline bool MoveSymlink(const QString& source, const QString& target, const QString& sourceRoot,
                        const QString& targetRoot)
{
    if (PathUtils::SamePath(source, target)) {
        return true;
    }
    const QFileInfo targetInfo(target);
    if (targetInfo.exists() || targetInfo.isSymLink()) {
        return false;
    }
    const QString rawTarget = RawSymlinkTarget(source);
    if (rawTarget.isEmpty()) {
        return false;
    }
    const QString oldDir = QFileInfo(source).absolutePath();
    const QString resolved =
        QDir::cleanPath(QDir::isRelativePath(rawTarget) ? QDir(oldDir).absoluteFilePath(rawTarget) : rawTarget);
    const QString oldRoot = QDir::cleanPath(QFileInfo(sourceRoot).absoluteFilePath());
    // 前缀按同一套大小写口径比：Windows 上链接里写死的盘符 / 目录大小写常和源根不一致，
    // 用区分大小写的 startsWith 会漏掉重映射，搬完就成了指回空目录的悬空链接。
    const bool insideTree = PathUtils::IsInside(resolved, oldRoot) && resolved.size() > oldRoot.size() &&
                            resolved.left(oldRoot.size()).compare(oldRoot, PathUtils::PathCaseSensitivity()) == 0;
    const QString moved = insideTree ? targetRoot + resolved.mid(oldRoot.size()) : resolved;
    const QString linkText =
        QDir::isRelativePath(rawTarget) ? QDir(targetInfo.absolutePath()).relativeFilePath(moved) : moved;
    if (!CreateSymlink(linkText, target, QFileInfo(moved).isDir())) {
        return false;
    }
    if (RemoveSymlink(source, QFileInfo(moved).isDir())) {
        return true;
    }
    // 旧链接删不掉：撤掉刚建的，别留下两条入口。
    RemoveSymlink(target, QFileInfo(moved).isDir());
    return false;
}

} // namespace FileOps
