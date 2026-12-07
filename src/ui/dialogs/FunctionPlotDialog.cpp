#include "ui/dialogs/FunctionPlotDialog.h"

#include "ops/FormulaItemBuilder.h"
#include "ops/FormulaPlot.h"

#include <QDialogButtonBox>
#include <QDoubleSpinBox>
#include <QFontDatabase>
#include <QHBoxLayout>
#include <QLabel>
#include <QPainter>
#include <QPainterPath>
#include <QPair>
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
    case FunctionPlot::ErrorCode::NOTHING_TO_DRAW:
        return FunctionPlotDialog::tr("Nothing falls inside the canvas: the values are out of range, or the "
                                      "expression has no real solution over this range.");
    case FunctionPlot::ErrorCode::NONE:
        break;
    }
    return QString();
}

} // namespace

// 预览按真实像素画：默认整条曲线宽 2 格（128px），网格就是棋盘格本身。
class FunctionPlotPreview : public QWidget {
  public:
    explicit FunctionPlotPreview(QWidget* parent = nullptr) : QWidget(parent)
    {
        setMinimumHeight(150);
        setAutoFillBackground(true);
    }

    void SetScene(const FunctionPlot::Result& result, qreal baseScale, qreal factor)
    {
        m_result = result;
        m_baseScale = baseScale;
        m_factor = factor;
        update();
    }

  protected:
    void paintEvent(QPaintEvent*) override
    {
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing, true);
        painter.fillRect(rect(), QColor(QStringLiteral("#FFFFFF")));

        const QPointF center = rect().center();
        painter.setPen(QPen(QColor(QStringLiteral("#E8ECF2")), 1.0));
        const int cell = 32; // 预览里一格画 32px，保证两格宽不顶到边
        for (int x = int(center.x()) % cell; x < width(); x += cell) {
            painter.drawLine(x, 0, x, height());
        }
        for (int y = int(center.y()) % cell; y < height(); y += cell) {
            painter.drawLine(0, y, width(), y);
        }

        if (!m_result.ok) {
            return;
        }

        const qreal scale = m_baseScale * m_factor;
        const QPointF origin = center - m_result.bounds.center() * scale;
        painter.setPen(QPen(QColor(QStringLiteral("#1E293B")), 1.6, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        for (const FunctionPlot::Chain& chain : m_result.chains) {
            QPainterPath path;
            for (int i = 0; i < chain.points.size(); ++i) {
                const QPointF point = origin + chain.points.at(i) * scale;
                if (i == 0) {
                    path.moveTo(point);
                } else {
                    path.lineTo(point);
                }
            }
            if (chain.closed) {
                path.closeSubpath();
            }
            painter.drawPath(path);
        }
    }

  private:
    FunctionPlot::Result m_result;
    qreal m_baseScale = 1.0;
    qreal m_factor = 1.0;
};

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

    auto* scaleRow = new QHBoxLayout();
    scaleRow->addWidget(new QLabel(tr("Scale"), this));
    m_scale = new QDoubleSpinBox(this);
    m_scale->setObjectName(QStringLiteral("FunctionPlotScale"));
    m_scale->setRange(10.0, 400.0);
    m_scale->setSingleStep(10.0);
    m_scale->setDecimals(0);
    m_scale->setValue(100.0);
    m_scale->setSuffix(QStringLiteral(" %"));
    m_scale->setToolTip(tr("100% keeps the curve two grid cells wide"));
    scaleRow->addWidget(m_scale);
    m_sizeHint = new QLabel(this);
    m_sizeHint->setObjectName(QStringLiteral("FunctionPlotSizeHint"));
    scaleRow->addWidget(m_sizeHint, 1);
    layout->addLayout(scaleRow);

    m_preview = new FunctionPlotPreview(this);
    m_preview->setObjectName(QStringLiteral("FunctionPlotPreview"));
    layout->addWidget(m_preview);

    // 预览旁标出「会变成什么」：识别族按数量列出，认不出的按曲线 + 填充面写。
    m_kindLabel = new QLabel(this);
    m_kindLabel->setObjectName(QStringLiteral("FunctionPlotKinds"));
    m_kindLabel->setWordWrap(true);
    layout->addWidget(m_kindLabel);

    m_error = new QLabel(this);
    m_error->setObjectName(QStringLiteral("FunctionPlotError"));
    m_error->setWordWrap(true);
    m_error->setStyleSheet(QStringLiteral("color: #B42318;"));
    layout->addWidget(m_error);

    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, this);
    connect(buttons, &QDialogButtonBox::accepted, this, &FunctionPlotDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, this, &FunctionPlotDialog::reject);
    layout->addWidget(buttons);

    connect(m_editor, &QPlainTextEdit::textChanged, this, &FunctionPlotDialog::RefreshPreview);
    connect(m_scale, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, [this](double) { RefreshPreview(); });
    RefreshPreview();
}

QString FunctionPlotDialog::FormulaText() const
{
    return m_editor->toPlainText();
}

QString FunctionPlotDialog::DescribeKinds(const FormulaItems::KindCounts& counts, bool scaled) const
{
    QList<QPair<QString, int>> parts;
    const auto add = [&parts](const QString& name, int value) {
        if (value > 0) {
            parts.append({name, value});
        }
    };
    add(tr("Line"), counts.line);
    add(tr("Arc"), counts.arc);
    add(tr("Sine"), counts.sine);
    add(tr("Angle"), counts.angle);
    add(tr("Ellipse"), counts.ellipse);
    add(tr("Sector"), counts.sector);
    add(tr("Rectangle"), counts.rectangle);
    add(tr("Triangle"), counts.triangle);
    add(tr("Parallelogram"), counts.parallelogram);
    add(tr("Diamond"), counts.diamond);
    add(tr("Hexagon"), counts.hexagon);
    add(tr("Curve"), counts.curve);
    add(tr("Filled area"), counts.polygonFace);
    if (parts.isEmpty()) {
        return QString();
    }
    QStringList tokens;
    tokens.reserve(parts.size());
    for (const auto& part : parts) {
        tokens.append(part.second > 1 ? QStringLiteral("%1 × %2").arg(part.first).arg(part.second) : part.first);
    }
    QString text = tokens.join(QStringLiteral(" · "));
    if (scaled) {
        text += QStringLiteral("  ·  ") + tr("Amplitude scaled down to fit the canvas");
    }
    // 周期超过 12 的波形落不成正弦图元，会按自由曲线插入：超限不拦，只在预览里如实说一句。
    if (counts.wideSine > 0) {
        text += QStringLiteral("  ·  ") + tr("Sine waves with more than 12 cycles are inserted as free curves");
    }
    return text;
}

qreal FunctionPlotDialog::ScaleFactor() const
{
    return m_scale->value() / 100.0;
}

void FunctionPlotDialog::RefreshPreview()
{
    const FunctionPlot::Result result = FunctionPlot::Sample(FormulaText());
    // 基准：整条曲线宽 2 格（128px）；纯竖直线没有宽度，就按高度归一。
    qreal baseScale = 1.0;
    const qreal span = result.bounds.width() > 1.0 ? result.bounds.width() : result.bounds.height();
    if (span > 1.0) {
        baseScale = 128.0 / span;
    }
    m_preview->SetScene(result, baseScale, ScaleFactor());

    if (!result.ok) {
        m_sizeHint->clear();
        m_kindLabel->clear();
        ShowError(ErrorText(result.issue.code));
        return;
    }
    m_error->clear();
    m_kindLabel->setText(DescribeKinds(FormulaItems::Count(result), result.scaled));
    m_sizeHint->setText(tr("About %1 × %2 px")
                            .arg(qRound(result.bounds.width() * baseScale * ScaleFactor()))
                            .arg(qRound(result.bounds.height() * baseScale * ScaleFactor())));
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
