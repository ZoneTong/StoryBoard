#include "ops/FormulaPlotInternal.h"

#include <QStringList>
#include <cmath>

namespace FunctionPlot {
namespace {

constexpr double PI = 3.14159265358979323846;
constexpr double EULER = 2.71828182845904523536;

struct BuiltinDef {
    const char* name;
    int id;
};

const BuiltinDef BUILTINS[] = {
    {"sin", 0},  {"cos", 1},   {"tan", 2},    {"asin", 3},   {"acos", 4},  {"atan", 5},  {"sinh", 6},
    {"cosh", 7}, {"tanh", 8},  {"sqrt", 9},   {"ln", 10},    {"log", 11},  {"log2", 12}, {"exp", 13},
    {"abs", 14}, {"sign", 15}, {"round", 16}, {"floor", 17}, {"ceil", 18},
};

int FindBuiltin(const QString& name)
{
    for (const BuiltinDef& def : BUILTINS) {
        if (name == QLatin1String(def.name)) {
            return def.id;
        }
    }
    return -1;
}

double ApplyBuiltin(int id, double value)
{
    switch (id) {
    case 0:
        return std::sin(value);
    case 1:
        return std::cos(value);
    case 2:
        return std::tan(value);
    case 3:
        return std::asin(value);
    case 4:
        return std::acos(value);
    case 5:
        return std::atan(value);
    case 6:
        return std::sinh(value);
    case 7:
        return std::cosh(value);
    case 8:
        return std::tanh(value);
    case 9:
        return std::sqrt(value);
    case 10:
        return std::log(value);
    case 11:
        return std::log10(value);
    case 12:
        return std::log2(value);
    case 13:
        return std::exp(value);
    case 14:
        return std::fabs(value);
    case 15:
        return value > 0.0 ? 1.0 : (value < 0.0 ? -1.0 : 0.0);
    case 16:
        return std::round(value);
    case 17:
        return std::floor(value);
    case 18:
        return std::ceil(value);
    default:
        return value;
    }
}

// 递归下降直接产出后缀指令：优先级 + - < * / < 一元负号 < ^（右结合）。
class Compiler {
  public:
    Compiler(const QString& text, int from, int to, const QString& variable)
        : m_text(text), m_pos(from), m_end(to), m_variable(variable)
    {
    }

    bool Compile(QVector<Instruction>* out, Issue* issue)
    {
        m_out = out;
        m_issue = issue;
        if (!ParseBinary(1)) {
            return false;
        }
        SkipSpaces();
        if (m_pos < m_end) {
            return Fail(ErrorCode::EXPRESSION, m_pos); // 隐式乘号等残留字符落到这里
        }
        return !out->isEmpty();
    }

  private:
    bool Fail(ErrorCode code, int position)
    {
        if (m_issue->code == ErrorCode::NONE) {
            m_issue->code = code;
            m_issue->position = position;
        }
        return false;
    }

    void SkipSpaces()
    {
        while (m_pos < m_end && m_text.at(m_pos).isSpace()) {
            ++m_pos;
        }
    }

    QChar Peek() const { return m_pos < m_end ? m_text.at(m_pos) : QChar(); }

    void Emit(int kind, int position, double value = 0.0, int function = 0)
    {
        Instruction instruction;
        instruction.kind = kind;
        instruction.value = value;
        instruction.function = function;
        instruction.position = position;
        m_out->append(instruction);
    }

    bool ParseBinary(int minPrecedence)
    {
        if (!ParseUnary()) {
            return false;
        }
        for (;;) {
            SkipSpaces();
            const QChar c = Peek();
            int precedence = 0;
            if (c == QLatin1Char('+') || c == QLatin1Char('-')) {
                precedence = 1;
            } else if (c == QLatin1Char('*') || c == QLatin1Char('/')) {
                precedence = 2;
            }
            if (precedence == 0 || precedence < minPrecedence) {
                return true;
            }
            const int position = m_pos;
            ++m_pos;
            if (!ParseBinary(precedence + 1)) {
                return false;
            }
            const int kind = c == QLatin1Char('+')   ? INSTRUCTION_ADD
                             : c == QLatin1Char('-') ? INSTRUCTION_SUB
                             : c == QLatin1Char('*') ? INSTRUCTION_MUL
                                                     : INSTRUCTION_DIV;
            Emit(kind, position);
        }
    }

    bool ParseUnary()
    {
        SkipSpaces();
        if (Peek() == QLatin1Char('-')) {
            const int position = m_pos;
            ++m_pos;
            if (!ParseUnary()) {
                return false;
            }
            Emit(INSTRUCTION_NEG, position);
            return true;
        }
        if (Peek() == QLatin1Char('+')) {
            ++m_pos;
            return ParseUnary();
        }
        return ParsePower();
    }

    bool ParsePower()
    {
        if (!ParsePrimary()) {
            return false;
        }
        SkipSpaces();
        if (Peek() == QLatin1Char('^')) {
            const int position = m_pos;
            ++m_pos;
            if (!ParseUnary()) {
                return false;
            }
            Emit(INSTRUCTION_POW, position);
        }
        return true;
    }

    bool ParsePrimary()
    {
        SkipSpaces();
        const QChar c = Peek();
        if (c.isDigit() || c == QLatin1Char('.')) {
            return ParseNumber();
        }
        if (c.isLetter() && c.unicode() < 0x2E80) {
            return ParseName();
        }
        if (c == QLatin1Char('(')) {
            ++m_pos;
            if (!ParseBinary(1)) {
                return false;
            }
            SkipSpaces();
            if (Peek() != QLatin1Char(')')) {
                return Fail(ErrorCode::EXPRESSION, m_pos);
            }
            ++m_pos;
            return true;
        }
        return Fail(ErrorCode::EXPRESSION, m_pos);
    }

    bool ParseNumber()
    {
        const int start = m_pos;
        while (m_pos < m_end && (m_text.at(m_pos).isDigit() || m_text.at(m_pos) == QLatin1Char('.'))) {
            ++m_pos;
        }
        if (m_pos < m_end && (m_text.at(m_pos) == QLatin1Char('e') || m_text.at(m_pos) == QLatin1Char('E'))) {
            const int save = m_pos;
            ++m_pos;
            if (m_pos < m_end && (m_text.at(m_pos) == QLatin1Char('+') || m_text.at(m_pos) == QLatin1Char('-'))) {
                ++m_pos;
            }
            if (m_pos < m_end && m_text.at(m_pos).isDigit()) {
                while (m_pos < m_end && m_text.at(m_pos).isDigit()) {
                    ++m_pos;
                }
            } else {
                m_pos = save; // e 是自然常数，不是指数
            }
        }
        bool ok = false;
        const double value = m_text.mid(start, m_pos - start).toDouble(&ok);
        if (!ok) {
            return Fail(ErrorCode::EXPRESSION, start);
        }
        Emit(INSTRUCTION_CONST, start, value);
        return true;
    }

    bool ParseName()
    {
        const int start = m_pos;
        while (m_pos < m_end) {
            const QChar c = m_text.at(m_pos);
            if (!c.isLetter() || c.unicode() >= 0x2E80) {
                break;
            }
            ++m_pos;
        }
        const QString name = NormalizeName(m_text.mid(start, m_pos - start));
        if (name == QStringLiteral("pi")) {
            Emit(INSTRUCTION_CONST, start, PI);
            return true;
        }
        if (name == QStringLiteral("e")) {
            Emit(INSTRUCTION_CONST, start, EULER);
            return true;
        }
        const int builtin = FindBuiltin(name);
        if (builtin >= 0) {
            SkipSpaces();
            if (Peek() != QLatin1Char('(')) {
                return Fail(ErrorCode::EXPRESSION, start); // 函数名必须带圆括号
            }
            ++m_pos;
            if (!ParseBinary(1)) {
                return false;
            }
            SkipSpaces();
            if (Peek() != QLatin1Char(')')) {
                return Fail(ErrorCode::EXPRESSION, m_pos);
            }
            ++m_pos;
            Emit(INSTRUCTION_FUNC, start, 0.0, builtin);
            return true;
        }
        if (!m_variable.isEmpty() && name == m_variable) {
            Emit(INSTRUCTION_VARIABLE, start);
            return true;
        }
        return Fail(ErrorCode::EXPRESSION, start);
    }

    const QString& m_text;
    int m_pos = 0;
    int m_end = 0;
    QString m_variable;
    QVector<Instruction>* m_out = nullptr;
    Issue* m_issue = nullptr;
};

} // namespace

QString NormalizeText(const QString& text)
{
    QString out = text;
    for (int i = 0; i < out.size(); ++i) {
        switch (out.at(i).unicode()) {
        case 0xFF08:
            out[i] = QLatin1Char('(');
            break; // （
        case 0xFF09:
            out[i] = QLatin1Char(')');
            break; // ）
        case 0xFF1B:
            out[i] = QLatin1Char(';');
            break; // ；
        case 0xFF0C:
            out[i] = QLatin1Char(',');
            break; // ，
        case 0xFF3B:
            out[i] = QLatin1Char('[');
            break; // ［
        case 0xFF3D:
            out[i] = QLatin1Char(']');
            break; // ］
        case 0xFF5C:
            out[i] = QLatin1Char('|');
            break; // ｜
        case 0xFF1D:
            out[i] = QLatin1Char('=');
            break; // ＝
        case 0xFF0B:
            out[i] = QLatin1Char('+');
            break; // ＋
        case 0xFF0D:
            out[i] = QLatin1Char('-');
            break; // －
        case 0xFF0A:
            out[i] = QLatin1Char('*');
            break; // ＊
        case 0xFF0F:
            out[i] = QLatin1Char('/');
            break; // ／
        case 0xFF3E:
            out[i] = QLatin1Char('^');
            break; // ＾
        case 0x3000:
            out[i] = QLatin1Char(' ');
            break; // 全角空格
        default:
            break;
        }
    }
    return out;
}

QString NormalizeName(const QString& raw)
{
    const QString name = raw.trimmed().toLower();
    if (name == QStringLiteral("θ") || name == QStringLiteral("theta")) {
        return QStringLiteral("theta");
    }
    if (name == QStringLiteral("π")) {
        return QStringLiteral("pi");
    }
    return name;
}

bool CompileExpression(const QString& text, int from, int to, const QString& variable, QVector<Instruction>* program,
                       Issue* issue)
{
    Compiler compiler(text, from, to, variable);
    return compiler.Compile(program, issue);
}

bool EvaluateConstant(const QString& text, int from, int to, double* value, Issue* issue)
{
    if (from >= to) {
        return FailIssue(issue, ErrorCode::INVALID_RANGE, from);
    }
    QVector<Instruction> program;
    if (!CompileExpression(text, from, to, QString(), &program, issue)) {
        return false;
    }
    if (!EvaluateProgram(program, 0.0, value)) {
        return FailIssue(issue, ErrorCode::INVALID_RANGE, from);
    }
    return true;
}

bool EvaluateProgram(const QVector<Instruction>& program, double variable, double* value)
{
    double stack[64];
    int top = 0;
    for (const Instruction& instruction : program) {
        switch (instruction.kind) {
        case INSTRUCTION_CONST:
            if (top >= 64) {
                return false;
            }
            stack[top++] = instruction.value;
            break;
        case INSTRUCTION_VARIABLE:
            if (top >= 64) {
                return false;
            }
            stack[top++] = variable;
            break;
        case INSTRUCTION_NEG:
            if (top < 1) {
                return false;
            }
            stack[top - 1] = -stack[top - 1];
            break;
        case INSTRUCTION_FUNC:
            if (top < 1) {
                return false;
            }
            stack[top - 1] = ApplyBuiltin(instruction.function, stack[top - 1]);
            break;
        default: {
            if (top < 2) {
                return false;
            }
            const double rhs = stack[--top];
            const double lhs = stack[top - 1];
            switch (instruction.kind) {
            case INSTRUCTION_ADD:
                stack[top - 1] = lhs + rhs;
                break;
            case INSTRUCTION_SUB:
                stack[top - 1] = lhs - rhs;
                break;
            case INSTRUCTION_MUL:
                stack[top - 1] = lhs * rhs;
                break;
            case INSTRUCTION_DIV:
                stack[top - 1] = lhs / rhs;
                break;
            case INSTRUCTION_POW:
                stack[top - 1] = std::pow(lhs, rhs);
                break;
            default:
                return false;
            }
            break;
        }
        }
        // 每步都验有限性：对数的负定义域、除零、tan 奇点都在这里被砍掉。
        if (top > 0 && !std::isfinite(stack[top - 1])) {
            return false;
        }
    }
    if (top != 1) {
        return false;
    }
    *value = stack[0];
    return true;
}

QStringList FunctionNames()
{
    QStringList names;
    for (const BuiltinDef& def : BUILTINS) {
        names.append(QString::fromLatin1(def.name));
    }
    return names;
}

} // namespace FunctionPlot
