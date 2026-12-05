#pragma once

#include "ops/FormulaShapeClassifier.h"

#include <QLineF>
#include <QtMath>
#include <cmath>

// 识别族内部共用的几何口径与细分识别器。仅供 FormulaShapeClassifier.cpp 与
// FormulaShapeCurves.cpp 使用，不对外暴露：容差一变，两个文件的判定要同时变。
namespace FunctionPlot {
namespace detail {

// 双门槛：形状误差不过 1.5px 一律不认，宁可落多边形。
inline constexpr qreal TOLERANCE_PX = 1.5;

inline qreal DistanceToSegment(const QPointF& point, const QPointF& start, const QPointF& end)
{
    const qreal dx = end.x() - start.x();
    const qreal dy = end.y() - start.y();
    const qreal lengthSquared = dx * dx + dy * dy;
    if (lengthSquared < 1e-9) {
        return QLineF(point, start).length();
    }
    qreal t = ((point.x() - start.x()) * dx + (point.y() - start.y()) * dy) / lengthSquared;
    t = qBound(0.0, t, 1.0);
    return QLineF(point, QPointF(start.x() + t * dx, start.y() + t * dy)).length();
}

// 正弦：半周期以上、两个以上极值才认。
ShapeGuess GuessSine(const QVector<QPointF>& points);

// 角线：两段共顶点、等长的直线（角度图元的两条射线同半径，腿不等长表达不了）。
ShapeGuess GuessAngle(const QVector<QPointF>& points);

// 扇形：一条直径 + 一段过圆心的弧。
ShapeGuess GuessSector(const QVector<QPointF>& ring);

} // namespace detail
} // namespace FunctionPlot
