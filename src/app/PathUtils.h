#pragma once

#include <QDir>
#include <QFileInfo>
#include <QStandardPaths>
#include <QString>
#include <QtGlobal>

// 路径同一性的统一口径：打开画布去重、最近文件、画布目录迁移都走这里。
// 先尽力取 canonical（顺带解析符号链接与 ./..）；文件还不存在时退回“绝对路径 + cleanPath”。
// Windows 与 macOS 的文件系统默认大小写不敏感，比较时忽略大小写；Linux 区分。
namespace PathUtils {

// 用户数据根目录：配置、日志、恢复目录都挂在它下面。
// 自检会把 STORYBOARD_USER_DIR 指到自检工作目录，避免污染用户自己的数据。
inline QString UserDataDirectory()
{
    const QString override = qEnvironmentVariable("STORYBOARD_USER_DIR").trimmed();
    if (!override.isEmpty()) {
        return QDir::cleanPath(override);
    }
    QString base = QStandardPaths::writableLocation(QStandardPaths::AppConfigLocation);
    if (base.isEmpty()) {
        base = QStandardPaths::writableLocation(QStandardPaths::AppDataLocation);
    }
    return base;
}

inline Qt::CaseSensitivity PathCaseSensitivity()
{
#if defined(Q_OS_WIN) || defined(Q_OS_MACOS)
    return Qt::CaseInsensitive;
#else
    return Qt::CaseSensitive;
#endif
}

// 归一化后的绝对路径；空输入返回空串。
inline QString NormalizedPath(const QString& path)
{
    if (path.trimmed().isEmpty()) {
        return QString();
    }
    const QFileInfo info(path);
    const QString canonical = info.canonicalFilePath();
    if (!canonical.isEmpty()) {
        return canonical;
    }
    return QDir::cleanPath(info.absoluteFilePath());
}

// 是否指向同一个文件 / 同一个待创建目标。
inline bool SamePath(const QString& left, const QString& right)
{
    const QString a = NormalizedPath(left);
    const QString b = NormalizedPath(right);
    if (a.isEmpty() || b.isEmpty()) {
        return false;
    }
    return a.compare(b, PathCaseSensitivity()) == 0;
}

} // namespace PathUtils
