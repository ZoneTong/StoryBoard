#pragma once

#include <QPointF>
#include <QRectF>
#include <QVector>

// 采样链的图元识别：命中就落既有图形族，不命中就保持曲线 / 多边形。
// 全部以像素坐标判断，双门槛：形状误差不过 1.5px 一律不认，宁可落多边形。
namespace FunctionPlot {

enum class ShapeKind {
    NONE = 0,
    LINE,  // 直线
    ARC,   // 圆弧（非整圆）
    SINE,  // 正弦（半周期以上、两个以上极值才认）
    ANGLE, // 角线：两段共顶点、等长的直线
    ELLIPSE,
    SECTOR,
    RECTANGLE,
    TRIANGLE,
    PARALLELOGRAM,
    DIAMOND,
    HEXAGON
};

struct ShapeGuess {
    ShapeKind kind = ShapeKind::NONE;
    QRectF box;           // 轴对齐包围盒（场景坐标）
    qreal rotation = 0.0; // 角度制，矩形 / 平行四边形用
    QPointF start;        // 直线
    QPointF end;          // 直线
    QPointF center;       // 圆弧
    qreal radius = 0.0;
    qreal startAngle = 0.0; // 角度制，屏幕坐标（y 向下）
    qreal sweep = 0.0;
    int cycles = 1;
    qreal amplitude = 0.0;
    bool wideSine = false; // 拟合成立但周期超过 12，落回自由曲线
    int vertices = 0;      // 抽稀后的顶点数，供自检与日志定位用
};

// 线条族：开口链优先认直线、正弦，最后认圆弧。
ShapeGuess ClassifyLine(const QVector<QPointF>& points);

// 面族：闭合环优先认椭圆 / 扇形 / 矩形 / 三角形 / 平行四边形 / 菱形 / 正六边形。
ShapeGuess ClassifyFace(const QVector<QPointF>& ring);

} // namespace FunctionPlot
