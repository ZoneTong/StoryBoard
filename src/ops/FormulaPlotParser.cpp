#include "ops/FormulaPlotInternal.h"

#include <QHash>
#include <QStringList>
#include <algorithm>
#include <cmath>

namespace FunctionPlot {
namespace {

void TrimSpan(const QString& text, Span* span)
{
    while (span->from < span->to && text.at(span->from).isSpace()) {
        ++span->from;
    }
    while (span->to > span->from && text.at(span->to - 1).isSpace()) {
        --span->to;
    }
}

QVector<Span> SplitTopLevel(const QString& text, const Span& span, QChar separator)
{
    QVector<Span> parts;
    int depth = 0;
    int start = span.from;
    for (int i = span.from; i < span.to; ++i) {
        const QChar c = text.at(i);
        if (c == QLatin1Char('(') || c == QLatin1Char('[')) {
            ++depth;
        } else if (c == QLatin1Char(')') || c == QLatin1Char(']')) {
            --depth;
        } else if (depth == 0 && c == separator) {
            parts.append(Span{start, i});
            start = i + 1;
        }
    }
    parts.append(Span{start, span.to});
    return parts;
}

int FindTopLevelChar(const QString& text, const Span& span, QChar needle)
{
    int depth = 0;
    for (int i = span.from; i < span.to; ++i) {
        const QChar c = text.at(i);
        if (c == QLatin1Char('(') || c == QLatin1Char('[')) {
            ++depth;
        } else if (c == QLatin1Char(')') || c == QLatin1Char(']')) {
            --depth;
        } else if (depth == 0 && c == needle) {
            return i;
        }
    }
    return -1;
}

bool ParseInterval(const QString& text, const Span& span, double* lower, double* upper, Issue* issue)
{
    if (text.at(span.from) == QLatin1Char('(')) {
        return FailIssue(issue, ErrorCode::SYNTAX, span.from); // 区间只认方括号
    }
    int base = span.from;
    int bodyTo = span.to;
    if (text.at(span.from) == QLatin1Char('[')) {
        if (text.at(span.to - 1) != QLatin1Char(']')) {
            return FailIssue(issue, ErrorCode::SYNTAX, span.to - 1);
        }
        base = span.from + 1;
        bodyTo = span.to - 1;
    }
    const QString body = text.mid(base, bodyTo - base);
    int split = body.indexOf(QLatin1Char(','));
    int splitLength = 1;
    if (split < 0) {
        split = body.indexOf(QStringLiteral(".."));
        splitLength = 2;
    }
    if (split < 0) {
        return FailIssue(issue, ErrorCode::SYNTAX, span.from);
    }
    const Span lowSpan{base, base + split};
    const Span highSpan{base + split + splitLength, bodyTo};
    return EvaluateConstant(text, lowSpan.from, lowSpan.to, lower, issue) &&
           EvaluateConstant(text, highSpan.from, highSpan.to, upper, issue);
}

struct Draft {
    QHash<QString, QString> expressions;
    QHash<QString, int> offsets;
    bool hasRange = false;
    QString rangeVariable;
    QString rangeVariableText;
    double lower = 0.0;
    double upper = 1.0;
};

bool HandleClause(const QString& text, const Span& rawSpan, Draft* draft, Issue* issue)
{
    Span span = rawSpan;
    TrimSpan(text, &span);
    if (span.from >= span.to) {
        return true;
    }

    int separator = FindTopLevelChar(text, span, QStringLiteral("∈").at(0));
    int separatorLength = 1;
    bool rangeClause = true;
    if (separator < 0) {
        const QString haystack = text.mid(span.from, span.to - span.from).toLower();
        const int word = haystack.indexOf(QStringLiteral(" in "));
        if (word >= 0) {
            separator = span.from + word;
            separatorLength = 4;
        }
    }
    if (separator < 0) {
        separator = FindTopLevelChar(text, span, QLatin1Char('='));
        separatorLength = 1;
        rangeClause = false;
    }
    if (separator < 0) {
        separator = FindTopLevelChar(text, span, QLatin1Char(':'));
        rangeClause = true;
    }
    if (separator < 0) {
        return FailIssue(issue, ErrorCode::SYNTAX, span.from);
    }

    Span left{span.from, separator};
    Span right{separator + separatorLength, span.to};
    TrimSpan(text, &left);
    TrimSpan(text, &right);
    if (left.from >= left.to || right.from >= right.to) {
        return FailIssue(issue, ErrorCode::SYNTAX, separator);
    }

    const QString rhs = text.mid(right.from, right.to - right.from);
    if (!rangeClause) {
        rangeClause = rhs.startsWith(QLatin1Char('[')) || rhs.contains(QStringLiteral(".."));
    }

    const QString name = NormalizeName(text.mid(left.from, left.to - left.from));
    if (name.isEmpty() || name.size() > 8) {
        return FailIssue(issue, ErrorCode::SYNTAX, left.from);
    }

    if (!rangeClause) {
        // 逗号只能出现在区间里；表达式里出现逗号按「写法不认识」处理。
        const int comma = rhs.indexOf(QLatin1Char(','));
        if (comma >= 0) {
            return FailIssue(issue, ErrorCode::SYNTAX, right.from + comma);
        }
        if (draft->expressions.contains(name)) {
            return FailIssue(issue, ErrorCode::SYNTAX, left.from);
        }
        draft->expressions.insert(name, rhs);
        draft->offsets.insert(name, right.from);
        return true;
    }

    if (draft->hasRange) {
        return FailIssue(issue, ErrorCode::SYNTAX, left.from);
    }
    double lower = 0.0;
    double upper = 0.0;
    if (!ParseInterval(text, right, &lower, &upper, issue)) {
        return false;
    }
    draft->hasRange = true;
    draft->rangeVariable = name;
    draft->rangeVariableText = text.mid(left.from, left.to - left.from).trimmed();
    draft->lower = lower;
    draft->upper = upper;
    return true;
}

QString NumberText(double value)
{
    return QString::number(value, 'g', 12);
}

bool CompileAt(const QString& text, const Draft& draft, const QString& key, const QString& variable,
               QVector<Instruction>* program, Issue* issue)
{
    const QString expression = draft.expressions.value(key);
    const int offset = draft.offsets.value(key);
    return CompileExpression(text, offset, offset + int(expression.size()), variable, program, issue);
}

bool ParseSegment(const QString& text, const Span& segment, const SampleOptions& options, Branch* branch, Issue* issue)
{
    Draft draft;
    const QVector<Span> clauses = SplitTopLevel(text, segment, QLatin1Char(';'));
    for (const Span& clause : clauses) {
        if (!HandleClause(text, clause, &draft, issue)) {
            return false;
        }
    }
    if (draft.expressions.isEmpty()) {
        return FailIssue(issue, ErrorCode::SYNTAX, segment.from);
    }
    if (!draft.hasRange) {
        return FailIssue(issue, ErrorCode::MISSING_RANGE, segment.from);
    }

    const QString rangeName = draft.rangeVariable;
    Form form = Form::EXPLICIT_Y;
    QString variable;
    const bool hasX = draft.expressions.contains(QStringLiteral("x"));
    const bool hasY = draft.expressions.contains(QStringLiteral("y"));
    const bool hasR = draft.expressions.contains(QStringLiteral("r"));
    if (hasR) {
        form = Form::POLAR;
        if (draft.expressions.size() != 1) {
            return FailIssue(issue, ErrorCode::EXPRESSION, segment.from);
        }
        variable = rangeName;
    } else if (hasX && hasY) {
        form = Form::PARAMETRIC;
        if (rangeName == QStringLiteral("x") || rangeName == QStringLiteral("y")) {
            return FailIssue(issue, ErrorCode::MISSING_RANGE, segment.from);
        }
        variable = rangeName;
    } else if (hasY) {
        form = Form::EXPLICIT_Y;
        if (rangeName != QStringLiteral("x")) {
            return FailIssue(issue, ErrorCode::MISSING_RANGE, segment.from);
        }
        variable = rangeName;
    } else if (hasX) {
        form = Form::EXPLICIT_X;
        if (rangeName != QStringLiteral("y")) {
            return FailIssue(issue, ErrorCode::MISSING_RANGE, segment.from);
        }
        variable = rangeName;
    } else {
        return FailIssue(issue, ErrorCode::SYNTAX, segment.from);
    }

    // 段内区间写反（x∈[2,0]）按升序理解：方向不承载语义，只表达覆盖范围。
    if (draft.upper < draft.lower) {
        std::swap(draft.lower, draft.upper);
    }
    const double length = draft.upper - draft.lower;
    if (!(length > 0.0) || !std::isfinite(length) || length > options.maxSpanCells) {
        return FailIssue(issue, ErrorCode::INVALID_RANGE, segment.from);
    }

    branch->form = form;
    branch->variable = variable;
    branch->variableText = draft.rangeVariableText;
    branch->lower = draft.lower;
    branch->upper = draft.upper;

    const QString firstKey = form == Form::EXPLICIT_Y   ? QStringLiteral("y")
                             : form == Form::EXPLICIT_X ? QStringLiteral("x")
                             : form == Form::POLAR      ? QStringLiteral("r")
                                                        : QStringLiteral("x");
    if (!CompileAt(text, draft, firstKey, variable, &branch->first, issue)) {
        return false;
    }
    if (form == Form::PARAMETRIC) {
        if (!CompileAt(text, draft, QStringLiteral("y"), variable, &branch->second, issue)) {
            return false;
        }
    }

    const QString lower = NumberText(branch->lower);
    const QString upper = NumberText(branch->upper);
    const QString parameter = branch->variableText.isEmpty() ? branch->variable : branch->variableText;
    switch (form) {
    case Form::EXPLICIT_Y:
        branch->canonical =
            QStringLiteral("y = %1; x ∈ [%2, %3]").arg(draft.expressions.value(QStringLiteral("y")), lower, upper);
        break;
    case Form::EXPLICIT_X:
        branch->canonical =
            QStringLiteral("x = %1; y ∈ [%2, %3]").arg(draft.expressions.value(QStringLiteral("x")), lower, upper);
        break;
    case Form::PARAMETRIC:
        branch->canonical = QStringLiteral("x = %1; y = %2; %3 ∈ [%4, %5]")
                                .arg(draft.expressions.value(QStringLiteral("x")),
                                     draft.expressions.value(QStringLiteral("y")), parameter, lower, upper);
        break;
    case Form::POLAR:
        branch->canonical = QStringLiteral("r = %1; %2 ∈ [%3, %4]")
                                .arg(draft.expressions.value(QStringLiteral("r")), parameter, lower, upper);
        break;
    }
    return true;
}

} // namespace

bool ParseDocument(const QString& text, const SampleOptions& options, QVector<Branch>* branches, QString* canonical,
                   Issue* issue)
{
    const QString normalized = NormalizeText(text);
    Span whole{0, int(normalized.size())};
    TrimSpan(normalized, &whole);
    if (whole.from >= whole.to) {
        FailIssue(issue, ErrorCode::SYNTAX, -1);
        return false;
    }
    const QVector<Span> segments = SplitTopLevel(normalized, whole, QLatin1Char('|'));
    if (segments.size() > options.maxBranches) {
        FailIssue(issue, ErrorCode::TOO_MANY_BRANCHES, whole.from);
        return false;
    }
    for (const Span& segment : segments) {
        Span trimmed = segment;
        TrimSpan(normalized, &trimmed);
        if (trimmed.from >= trimmed.to) {
            FailIssue(issue, ErrorCode::SYNTAX, segment.from);
            return false;
        }
        Branch branch;
        if (!ParseSegment(normalized, trimmed, options, &branch, issue)) {
            return false;
        }
        branches->append(branch);
    }
    if (branches->isEmpty()) {
        FailIssue(issue, ErrorCode::SYNTAX, -1);
        return false;
    }
    // 段乱序进来先按区间下界排好，后面的连链才只看端点。
    std::stable_sort(branches->begin(), branches->end(),
                     [](const Branch& lhs, const Branch& rhs) { return lhs.lower < rhs.lower; });
    QStringList texts;
    for (const Branch& branch : *branches) {
        texts.append(branch.canonical);
    }
    *canonical = texts.join(QStringLiteral(" | "));
    return true;
}

} // namespace FunctionPlot
