#pragma once

#include <QDialog>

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
    void RefreshPreview();

    QPlainTextEdit* m_editor = nullptr;
    QLabel* m_error = nullptr;
    QLabel* m_sizeHint = nullptr;
    FunctionPlotPreview* m_preview = nullptr;
    QDoubleSpinBox* m_scale = nullptr;
};
