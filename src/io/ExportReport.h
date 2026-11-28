#pragma once

#include "app/TestMode.h"

#include <QMessageBox>
#include <QString>
#include <QWidget>

// 导出 / 导入共用同一条报错出口：自检（离屏）时不弹模态框，只记一条警告。
inline void ReportExportWarning(QWidget* parent, const QString& title, const QString& text)
{
    if (TestMode::IsSelfTestMode()) {
        qWarning("self-test suppressed dialog [%s]: %s", qUtf8Printable(title), qUtf8Printable(text));
        return;
    }
    QMessageBox::warning(parent, title, text);
}
