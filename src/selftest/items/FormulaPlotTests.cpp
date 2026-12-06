#include "ops/FormulaPlot.h"
#include "selftest/core/SelfTestContext.h"
#include "selftest/core/SelftestEntries.h"

#include <QtMath>

namespace {

QString Reason(const FunctionPlot::Result& result)
{
    return QStringLiteral("ok=%1 code=%2 chains=%3 bounds=%4,%5 %6x%7")
        .arg(result.ok)
        .arg(int(result.issue.code))
        .arg(result.chains.size())
        .arg(result.bounds.left())
        .arg(result.bounds.top())
        .arg(result.bounds.width())
        .arg(result.bounds.height());
}

} // namespace

void selftest::RunFormulaPlotTests(Context& ctx)
{
    // 单段显式正弦：一个单位 = 一格 = 64px，逻辑坐标 y 向下，公式值原样落。
    {
        const auto result = FunctionPlot::Sample(QStringLiteral("y = sin(x); x ∈ [0, 2*pi]"));
        ctx.Check(result.ok && result.chains.size() == 1, QStringLiteral("Formula samples a single sine chain"),
                  Reason(result));
        ctx.Check(qAbs(result.bounds.width() - 2.0 * M_PI * 64.0) < 2.0 && qAbs(result.bounds.height() - 128.0) < 2.0 &&
                      qAbs(result.bounds.top() + 64.0) < 2.0,
                  QStringLiteral("Sine spans 2*pi cells wide and 2 cells tall"), Reason(result));
    }

    // 运算优先级与一元负号：2 + 3*4^2 = 50，-2^2 = -4。
    {
        const auto power = FunctionPlot::Sample(QStringLiteral("y = 2 + 3*4^2; x ∈ [0, 1]"));
        ctx.Check(power.ok && qAbs(power.chains.value(0).points.value(0).y() - 50.0 * 64.0) < 1.0,
                  QStringLiteral("Formula respects * and ^ precedence"), Reason(power));
        const auto unary = FunctionPlot::Sample(QStringLiteral("y = -2^2; x ∈ [0, 1]"));
        ctx.Check(unary.ok && qAbs(unary.chains.value(0).points.value(0).y() + 4.0 * 64.0) < 1.0,
                  QStringLiteral("Formula binds unary minus looser than power"), Reason(unary));
    }

    // 极点：tan 在 ±pi/2 两侧各采到超大反号值，要断链丢弃，不能把包围盒撑到天上。
    {
        const auto pole = FunctionPlot::Sample(QStringLiteral("y = tan(x); x ∈ [-3, 3]"));
        const qreal limit = 8.0 * 64.0 * 2.0 + 1.0;
        ctx.Check(pole.ok && pole.chains.size() >= 2 && !pole.scaled && pole.bounds.height() <= limit,
                  QStringLiteral("A pole breaks the chain instead of stretching the bounds"), Reason(pole));
        const auto reciprocal = FunctionPlot::Sample(QStringLiteral("y = 1/x; x ∈ [-1, 1]"));
        ctx.Check(reciprocal.ok && reciprocal.chains.size() >= 2 && !reciprocal.scaled,
                  QStringLiteral("A reciprocal also breaks at its pole"), Reason(reciprocal));
    }

    // 极点落在 x 轴上：x = tan(y) 就是 y = tan(x) 的转置，断链、包围盒口径必须一致。
    {
        const auto xPole = FunctionPlot::Sample(QStringLiteral("x = tan(y); y ∈ [-3, 3]"));
        const qreal limit = 8.0 * 64.0 * 2.0 + 1.0;
        ctx.Check(xPole.ok && xPole.chains.size() >= 2 && !xPole.scaled && xPole.bounds.width() <= limit,
                  QStringLiteral("A pole in the x direction also breaks the chain"), Reason(xPole));
        const auto xReciprocal = FunctionPlot::Sample(QStringLiteral("x = 1/y; y ∈ [-1, 1]"));
        ctx.Check(xReciprocal.ok && xReciprocal.chains.size() >= 2 && !xReciprocal.scaled &&
                      xReciprocal.bounds.width() <= limit,
                  QStringLiteral("A reciprocal in x keeps the same bounds as its y twin"), Reason(xReciprocal));
        const auto parametric = FunctionPlot::Sample(QStringLiteral("x = tan(t); y = t; t ∈ [-3, 3]"));
        ctx.Check(parametric.ok && parametric.chains.size() >= 2 && !parametric.scaled,
                  QStringLiteral("A parametric pole on x breaks the chain too"), Reason(parametric));
    }

    // 参数式椭圆：半轴 3 与 2 个单位，闭合成环。
    {
        const auto result = FunctionPlot::Sample(QStringLiteral("x = 3*cos(t); y = 2*sin(t); t ∈ [0, 2*pi]"));
        ctx.Check(result.ok && result.chains.size() == 1 && result.chains.value(0).closed,
                  QStringLiteral("Parametric ellipse closes into one loop"), Reason(result));
        ctx.Check(qAbs(result.bounds.width() - 384.0) < 2.0 && qAbs(result.bounds.height() - 256.0) < 2.0,
                  QStringLiteral("Parametric ellipse keeps both semi-axes"), Reason(result));
    }

    // 极坐标圆：r = 2 覆盖 4 个单位见方。
    {
        const auto result = FunctionPlot::Sample(QStringLiteral("r = 2; θ ∈ [0, 2*pi]"));
        ctx.Check(result.ok && result.chains.value(0).closed && qAbs(result.bounds.width() - 256.0) < 2.0,
                  QStringLiteral("Polar radius closes a circle of 4 cells"), Reason(result));
    }

    // 四段矩形（段序写反、区间也写反）自动排序并闭合成环。
    {
        const auto result = FunctionPlot::Sample(
            QStringLiteral("y = 1; x ∈ [0, 2] | x = 0; y ∈ [1, 0] | y = 0; x ∈ [0, 2] | x = 2; y ∈ [0, 1]"));
        ctx.Check(result.ok && result.chains.size() == 1 && result.chains.value(0).closed,
                  QStringLiteral("Four loose segments join into a closed rectangle"), Reason(result));
        ctx.Check(qAbs(result.bounds.width() - 128.0) < 1.0 && qAbs(result.bounds.height() - 64.0) < 1.0,
                  QStringLiteral("Joined rectangle keeps 2x1 cells"), Reason(result));
        const auto ordered = FunctionPlot::Sample(QStringLiteral("y = 2; x ∈ [4, 6] | y = 0; x ∈ [0, 2]"));
        ctx.Check(ordered.ok && ordered.canonical.startsWith(QStringLiteral("y = 0; x ∈ [0, 2]")),
                  QStringLiteral("Canonical text orders segments by lower bound"), ordered.canonical);
    }

    // 定义域断裂：1/x 在 0 附近断成两条链，而不是连成一条竖线。
    {
        const auto result = FunctionPlot::Sample(QStringLiteral("y = 1/x; x ∈ [-1, 1]"));
        ctx.Check(result.ok && result.chains.size() >= 2, QStringLiteral("Singularity splits the chain"),
                  Reason(result));
        // 同符号的垂直渐近线不翻号，1/x² 也必须在极点断开，否则一根竖线把包围盒撑爆。
        const auto sameSide = FunctionPlot::Sample(QStringLiteral("y = 1/x^2; x ∈ [-1, 1]"));
        ctx.Check(sameSide.ok && sameSide.chains.size() >= 2 && !sameSide.scaled,
                  QStringLiteral("A same-sign asymptote splits without shrinking the curve"), Reason(sameSide));
    }

    // 振幅超限等比缩小，标记留给备注写「已缩放 1:N」。
    {
        const auto result = FunctionPlot::Sample(QStringLiteral("y = 1000*x; x ∈ [0, 1]"));
        ctx.Check(result.ok && result.scaled && qAbs(result.bounds.height() - 128.0 * 64.0) < 2.0,
                  QStringLiteral("Oversized amplitude scales down uniformly"), Reason(result));
    }

    // 错误码：缺区间、空区间、圆括号区间、隐式乘号、未知函数、逗号分隔。
    {
        const auto missing = FunctionPlot::Sample(QStringLiteral("y = sin(x)"));
        ctx.Check(missing.issue.code == FunctionPlot::ErrorCode::MISSING_RANGE,
                  QStringLiteral("Missing range reports E2"), Reason(missing));
        const auto empty = FunctionPlot::Sample(QStringLiteral("y = x; x ∈ [1, 1]"));
        ctx.Check(empty.issue.code == FunctionPlot::ErrorCode::INVALID_RANGE, QStringLiteral("Empty range reports E3"),
                  Reason(empty));
        const auto paren = FunctionPlot::Sample(QStringLiteral("y = x; x ∈ (0, 1)"));
        ctx.Check(paren.issue.code == FunctionPlot::ErrorCode::SYNTAX, QStringLiteral("Parenthesised range reports E4"),
                  Reason(paren));
        const auto implicit = FunctionPlot::Sample(QStringLiteral("y = 2x; x ∈ [0, 1]"));
        ctx.Check(implicit.issue.code == FunctionPlot::ErrorCode::EXPRESSION,
                  QStringLiteral("Implicit multiplication reports E1"), Reason(implicit));
        const auto unknown = FunctionPlot::Sample(QStringLiteral("y = sin(z); x ∈ [0, 1]"));
        ctx.Check(unknown.issue.code == FunctionPlot::ErrorCode::EXPRESSION,
                  QStringLiteral("Unknown variable reports E1"), Reason(unknown));
        const auto comma = FunctionPlot::Sample(QStringLiteral("y = sin(x), x ∈ [0, 1]"));
        ctx.Check(comma.issue.code == FunctionPlot::ErrorCode::SYNTAX,
                  QStringLiteral("Comma separated clauses report E4"), Reason(comma));
        // 合法但画不出来（值远超画布）要与语法错误分开：提示不该把人引去改表达式。
        const auto farAway = FunctionPlot::Sample(QStringLiteral("y = 1e300*x; x ∈ [0, 1]"));
        ctx.Check(farAway.issue.code == FunctionPlot::ErrorCode::NOTHING_TO_DRAW,
                  QStringLiteral("A legal plot that falls outside the canvas reports its own code"), Reason(farAway));
    }

    ctx.Check(FunctionPlot::FunctionNames().size() >= 15, QStringLiteral("Formula exposes the supported function list"),
              QString::number(FunctionPlot::FunctionNames().size()));
}
