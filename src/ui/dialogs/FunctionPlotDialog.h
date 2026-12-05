#pragma once

#include <QDialog>

namespace FormulaItems {
struct KindCounts;
}
class FunctionPlotPreview;
class QDoubleSpinBox;
class QLabel;
class QPlainTextEdit;

// 函数插入对话框：主体是「正确示例 + 支持的函数」，错误只占一行回执。
class FunctionPlotDialog : public QDialog {
    Q_OBJECT

  public:
    explicit FunctionPlotDialog(QWidget* parent = nullptr);

    QString FormulaText() const;
    // 相对「宽 2 格」基准的缩放倍率，1.0 表示整条曲线宽 128px。
    qreal ScaleFactor() const;

  protected:
    void accept() override;

  private:
    void ShowError(const QString& message);
    QString DescribeKinds(const FormulaItems::KindCounts& counts, bool scaled) const;
    void RefreshPreview();

    QPlainTextEdit* m_editor = nullptr;
    QLabel* m_error = nullptr;
    QLabel* m_sizeHint = nullptr;
    FunctionPlotPreview* m_preview = nullptr;
    QLabel* m_kindLabel = nullptr;
    QDoubleSpinBox* m_scale = nullptr;
};
