#pragma once

#include "ui/dialogs/ExportDialog.h"

#include <QString>

class MainWindow;

// 批量导出：把一键导出的所有画布按标签顺序渲染落盘——PDF 合成一个多页文档，
// 图片一页一个文件。状态栏提示与完成弹窗也在这里收口，调用方只管触发。
class BatchPageExport {
  public:
    BatchPageExport(MainWindow* window, const ExportDialog::Options& options);

    void Run();

  private:
    bool WritePdfVector();
    bool WriteSequence();
    void ShowCompletion(const QString& location, bool singleDocument);

    MainWindow* m_window = nullptr;
    ExportDialog::Options m_options;
};
