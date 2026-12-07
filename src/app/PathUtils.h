#pragma once

#include <QDir>
#include <QFileInfo>
#include <QStandardPaths>
#include <QString>
#include <QtGlobal>

// 路径同一性的统一口径：打开画布去重、最近文件、画布目录迁移都走这里。
// 先尽力取 canonical（顺带解析符号链接与 ./..）；文件还不存在时退回“绝对路径 + cleanPath”。
// 比较一律不区分大小写：标签只认「同一个画布」，D:/Work/A.sbcanvas 与 d:/work/a.sbcanvas
// 必须是同一页，不能因为盘符或目录大小写不同就开出第二个标签。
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
    return Qt::CaseInsensitive;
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
// 两边都已存在的文件按 canonical 比：canonical 解析 ./.. 与符号链接，但保留调用方传入的写法，
// 所以比的时候得按盘的口径——Windows 不区分大小写（probe.png 与 PROBE.PNG 是同一份，
// 标签不能开出第二页），Linux 区分大小写（A.png 与 a.png 是两份，不能合并成一个标签）。
// 至少一边还没落盘时（保存目标、新建画布）退回「不区分大小写」的标签口径。
inline bool SamePath(const QString& left, const QString& right)
{
    if (left.trimmed().isEmpty() || right.trimmed().isEmpty()) {
        return false;
    }
    const QString leftExact = QFileInfo(left).canonicalFilePath();
    const QString rightExact = QFileInfo(right).canonicalFilePath();
    if (!leftExact.isEmpty() && !rightExact.isEmpty()) {
#if defined(Q_OS_WIN)
        constexpr Qt::CaseSensitivity CANONICAL_CASE = Qt::CaseInsensitive;
#else
        constexpr Qt::CaseSensitivity CANONICAL_CASE = Qt::CaseSensitive;
#endif
        return leftExact.compare(rightExact, CANONICAL_CASE) == 0;
    }
    const QString a = NormalizedPath(left);
    const QString b = NormalizedPath(right);
    if (a.isEmpty() || b.isEmpty()) {
        return false;
    }
    return a.compare(b, PathCaseSensitivity()) == 0;
}

// path 是否落在 root 里面（不含相等）。新建目录还不存在时按绝对路径比。
inline bool IsInside(const QString& path, const QString& root)
{
    const QString inner = NormalizedPath(path);
    const QString outer = NormalizedPath(root);
    if (inner.isEmpty() || outer.isEmpty()) {
        return false;
    }
    if (inner.startsWith(outer + QLatin1Char('/'), PathCaseSensitivity())) {
        return true;
    }
    // 符号链接：canonical 只解析已存在的一段，未创建的新目录按原样比一次。
    const QString innerRaw = QDir::cleanPath(QFileInfo(path).absoluteFilePath());
    const QString outerRaw = QDir::cleanPath(QFileInfo(root).absoluteFilePath());
    return !innerRaw.isEmpty() && !outerRaw.isEmpty() &&
           innerRaw.startsWith(outerRaw + QLatin1Char('/'), PathCaseSensitivity());
}

// 同一个位置，或目标就在源里面（搬目录时不接受，见 MoveContents）。
inline bool IsSameOrInside(const QString& path, const QString& root)
{
    return SamePath(path, root) || IsInside(path, root);
}

} // namespace PathUtils
