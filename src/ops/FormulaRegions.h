#pragma once

#include <QList>
#include <QPainterPath>
#include <QPointF>
#include <QVector>

// 函数采样出的闭合链 → 填充区域。切环与画笔共用 ClosedLoops（同一套自交判定、
// 同一条预算与容差），差别只在保留策略：画笔挑最大的一圈，这里全留。
namespace FormulaRegions {

// 一条闭合链最多能拆出的区域数，防止病态输入（乱序多段）拆出成百上千块。
constexpr int MAX_REGIONS = 32;

// 返回该环围出的每个区域一条路径；空列表表示这条链没有可填充的面积。
QList<QPainterPath> FromRing(const QVector<QPointF>& ring);

} // namespace FormulaRegions
