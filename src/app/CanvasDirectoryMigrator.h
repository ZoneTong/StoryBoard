#pragma once

#include <QString>
#include <QStringList>

namespace CanvasDirectoryMigrator {

struct Outcome {
    int moved = 0;
    int failed = 0;
    QStringList errors;
};

// 把 fromDir 第一层的全部内容搬到 toDir：跨盘时先复制成临时名再改名，
// 目标已存在或单项失败都只记一条错误继续搬，不中断整体流程。
Outcome MoveContents(const QString& fromDir, const QString& toDir);

} // namespace CanvasDirectoryMigrator
