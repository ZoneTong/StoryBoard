#pragma once

#include "ops/FormulaPlot.h"

#include <QVector>

// FormulaPlot 的内部约定：解析产物是「规范化的分段表 + 后缀指令流」，
// 采样侧只认这里的数据，不再回头看原始文本。
namespace FunctionPlot {

struct Span {
    int from = 0;
    int to = 0;
};

enum InstructionKind {
    INSTRUCTION_CONST = 0,
    INSTRUCTION_VARIABLE,
    INSTRUCTION_ADD,
    INSTRUCTION_SUB,
    INSTRUCTION_MUL,
    INSTRUCTION_DIV,
    INSTRUCTION_POW,
    INSTRUCTION_NEG,
    INSTRUCTION_FUNC
};

struct Instruction {
    int kind = INSTRUCTION_CONST;
    double value = 0.0;
    int function = 0;
    int position = 0;
};

struct Branch {
    Form form = Form::EXPLICIT_Y;
    QString variable;     // 自变量（已归一：x / y / t / theta）
    QString variableText; // 写法原样（θ 或 t），用于规范文本
    double lower = 0.0;
    double upper = 1.0;
    QVector<Instruction> first;  // y(x) / x(y) / x(t) / r(θ)
    QVector<Instruction> second; // y(t)，仅参数式
    QString canonical;
};

// 变量 / 常量名归一：θ 与 theta 同等对待，大小写不敏感。
QString NormalizeName(const QString& raw);

// 全角标点归一成半角，长度不变，错误位置可直接回指原文。
QString NormalizeText(const QString& text);

inline bool FailIssue(Issue* issue, ErrorCode code, int position)
{
    if (issue->code == ErrorCode::NONE) {
        issue->code = code;
        issue->position = position;
    }
    return false;
}

// 把 [from, to) 的表达式编译成后缀指令；variable 空表示只允许常量。
bool CompileExpression(const QString& text, int from, int to, const QString& variable, QVector<Instruction>* program,
                       Issue* issue);

// 区间端点这类纯常量表达式。
bool EvaluateConstant(const QString& text, int from, int to, double* value, Issue* issue);

// 解析整条文本；失败时 issue 里带码与位置，branches 可能只含部分分段。
bool ParseDocument(const QString& text, const SampleOptions& options, QVector<Branch>* branches, QString* canonical,
                   Issue* issue);

// 按指令流求值；中途出现 nan / inf 立即判失败，用来砍定义域外的采样点。
bool EvaluateProgram(const QVector<Instruction>& program, double variable, double* value);

} // namespace FunctionPlot
