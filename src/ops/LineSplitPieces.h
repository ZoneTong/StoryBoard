#pragma once

#include <QList>
#include <QPointF>
#include <QVector>

class CanvasItem;
class LineAbstractItem;

// 需求 26：线条分割里「线被线切」的几何工具。刀线与被切线都取中心线的折线
// 采样做线段求交，按交点把被切线截断成互不相连的若干段；每段生成一条与原
// 图元同款（颜色 / 线宽 / 线型）的描线，刀本身不被消耗。
namespace LineSplitPieces {

// 描线中心线的场景折线采样（与绘制同一条链：内容尺寸缩放 + 镜像 + 场景变换）。
QVector<QPointF> ScenePolyline(const LineAbstractItem* line);

// 按刀线截断目标折线：返回截断后的各段，段数 <= 1 表示刀线没把它切断。
QList<QVector<QPointF>> Cut(const QVector<QPointF>& subject, const QVector<QPointF>& knife);

// 用一段折线生成与被切图元同款的描线：直线仍产出直线，其余形态产出曲线。
// 箭头只保留在整条笔迹的最外两端：首段带起始箭头、末段带结束箭头。
CanvasItem* MakePiece(CanvasItem* source, const QVector<QPointF>& points, bool withStartArrow, bool withEndArrow);

} // namespace LineSplitPieces
