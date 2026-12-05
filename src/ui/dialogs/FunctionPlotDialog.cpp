#include "ui/dialogs/FunctionPlotDialog.h"

#include "ops/FormulaPlot.h"

#include <QDialogButtonBox>
#include <QFontDatabase>
#include <QLabel>
#include <QPlainTextEdit>
#include <QVBoxLayout>

namespace {

QString ErrorText(FunctionPlot::ErrorCode code)
{
    switch (code) {
    case FunctionPlot::ErrorCode::EXPRESSION:
        return FunctionPlotDialog::tr("The expression cannot be read. Check names, brackets and the explicit "
                                      "multiplication sign.");
    case FunctionPlot::ErrorCode::MISSING_RANGE:
        return FunctionPlotDialog::tr("A range is missing, or the range variable does not match the expression.");
    case FunctionPlot::ErrorCode::INVALID_RANGE:
        return FunctionPlotDialog::tr("The range is empty, reversed to zero length, or longer than 128 cells.");
    case FunctionPlot::ErrorCode::SYNTAX:
        return FunctionPlotDialog::tr("Unrecognised syntax. Segments use ; inside and | between.");
    case FunctionPlot::ErrorCode::TOO_MANY_BRANCHES:
        return FunctionPlotDialog::tr("Too many segments; keep at most 16.");
    case FunctionPlot::ErrorCode::NONE:
        break;
    }
    return QString();
}

} // namespace

FunctionPlotDialog::FunctionPlotDialog(QWidget* parent) : QDialog(parent)
{
    setWindowTitle(tr("Insert function"));
    setMinimumWidth(560);

    auto* layout = new QVBoxLayout(this);

    auto* intro = new QLabel(tr("One formula unit equals one grid cell (64 px). y grows downward, exactly as the "
                                "value computes. Use ; inside a segment and | between segments."),
                             this);
    intro->setWordWrap(true);
    layout->addWidget(intro);

    auto* examples = new QLabel(this);
    examples->setObjectName(QStringLiteral("FunctionPlotExamples"));
    examples->setTextInteractionFlags(Qt::TextSelectableByMouse);
    examples->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
    // 示例是语法样板，中英文一致，不做翻译。
    examples->setText(QStringLiteral("y = sin(x); x ∈ [-6.28, 6.28]\n"
                                     "x = 2; y ∈ [0, 1]\n"
                                     "x = 2*cos(t); y = sin(t); t ∈ [0, 2*pi]\n"
                                     "r = 1 + cos(θ); θ ∈ [0, 2*pi]\n"
                                     "y = x; x ∈ [0, 2] | y = 2 - x; x ∈ [2, 4]"));
    layout->addWidget(examples);

    auto* functions = new QLabel(this);
    functions->setWordWrap(true);
    functions->setText(
        tr("Supported functions: %1. Constants: pi, e.").arg(FunctionPlot::FunctionNames().join(QStringLiteral(" "))));
    layout->addWidget(functions);

    m_editor = new QPlainTextEdit(this);
    m_editor->setObjectName(QStringLiteral("FunctionPlotEditor"));
    m_editor->setFont(QFontDatabase::systemFont(QFontDatabase::FixedFont));
    m_editor->setPlainText(QStringLiteral("y = sin(x); x ∈ [-6.28, 6.28]"));
    m_editor->setFixedHeight(96);
    layout->addWidget(m_editor);

    m_error = new QLabel(this);
    m_error->setObjectName(QStringLiteral("FunctionPlotError"));
    m_error->setWordWrap(true);
    m_error->setStyleSheet(QStringLiteral("color: #B42318;"));
    layout->addWidget(m_error);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    connect(buttons, &QDialogButtonBox::accepted, this, &FunctionPlotDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &FunctionPlotDialog::reject);
    layout->addWidget(buttons);
}

QString FunctionPlotDialog::FormulaText() const
{
    return m_editor->toPlainText();
}

void FunctionPlotDialog::accept()
{
    const FunctionPlot::Result result = FunctionPlot::Sample(FormulaText());
    if (!result.ok) {
        ShowError(ErrorText(result.issue.code));
        return;
    }
    QDialog::accept();
}

void FunctionPlotDialog::ShowError(const QString& message)
{
    m_error->setText(message);
}
