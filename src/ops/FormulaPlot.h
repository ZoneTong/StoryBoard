#pragma once

#include <QPointF>
#include <QRectF>
#include <QString>
#include <QStringList>
#include <QVector>

// 函数画线：一条数学文本 → 若干条像素坐标折线。
// 语法解析、求值、断点拆分、抽稀与多段连链都在这里完成；场景侧只负责落图元与样式。
namespace FunctionPlot {

enum class Form {
    EXPLICIT_Y = 0, // y = f(x); x ∈ [a, b]
    EXPLICIT_X,     // x = g(y); y ∈ [a, b]
    PARAMETRIC,     // x = g(t); y = h(t); t ∈ [a, b]
    POLAR           // r = f(θ); θ ∈ [a, b]
};

// 错误码与文案分离：码给逻辑与自检，文案由界面按当前语言生成。
enum class ErrorCode {
    NONE = 0,
    EXPRESSION = 1,    // 表达式非法（未知名称、括号不配、隐式乘号）
    MISSING_RANGE = 2, // 缺区间或参数子句
    INVALID_RANGE = 3, // 区间非法（上限 ≤ 下限、非有限、跨度超限）
    SYNTAX = 4,        // 写法不认识（逗号分隔、圆括号区间、缺分隔符）
    TOO_MANY_BRANCHES = 5,
    // 表达式本身合法，只是这段区间里没有一个点落得进画布：值超出裁剪范围，
    // 或者整段没有实数解。与「表达式非法」分开，提示才不会把人引去改语法。
    NOTHING_TO_DRAW = 6
};

struct Issue {
    ErrorCode code = ErrorCode::NONE;
    int position = -1; // 归一后文本里的字符下标，-1 表示不定位
};

struct SampleOptions {
    qreal pixelsPerUnit = 64.0;  // 1 公式单位 = 1 棋盘格
    qreal densityPerPixel = 1.0; // 采样密度（点 / 像素）
    int maxSamplesPerBranch = 2048;
    int maxBranches = 16;
    qreal maxSpanCells = 128.0;    // 区间跨度上限（格）
    qreal joinTolerance = 16.0;    // 端点相接阈值（px，0.25 格）
    qreal simplifyTolerance = 0.4; // RDP 容差（px）
    int maxNodesPerChain = 256;
};

struct Chain {
    QVector<QPointF> points; // 像素坐标，原点为公式 (0, 0)，y 轴已翻到屏幕方向
    bool closed = false;
    QVector<int> segments; // 参与本链的分段序号，供日志与备注
};

struct Result {
    bool ok = false;
    bool anyValid = false;
    Issue issue;
    QVector<Chain> chains;
    QRectF bounds;
    QString canonical; // 整条规范化文本（多段以 " | " 连接）
    int segmentCount = 0;
    bool scaled = false; // 振幅超限后等比缩小
    qreal scale = 1.0;   // 缩放系数，remarks 里的 1:N 取 1/scale
};

Result Sample(const QString& text, const SampleOptions& options = SampleOptions());

QStringList FunctionNames();

} // namespace FunctionPlot
