#pragma once

#include <QDialog>

class QLabel;
class QPlainTextEdit;

// 函数插入对话框：主体是「正确示例 + 支持的函数」，错误只占一行回执。
class FunctionPlotDialog : public QDialog {
    Q_OBJECT

  public:
    explicit FunctionPlotDialog(QWidget* parent = nullptr);

    QString FormulaText() const;

  protected:
    void accept() override;

  private:
    void ShowError(const QString& message);

    QPlainTextEdit* m_editor = nullptr;
    QLabel* m_error = nullptr;
};
