#pragma once

#include <QList>
#include <QPainterPath>
#include <QPointF>
#include <QSizeF>

// 多边形几何的完整快照：各图层路径（内容区局部坐标）与原点、内容尺寸、基尺寸。
// 顶点拖动只改路径本身，位置与尺寸也随之变化，撤销 / 重做必须整份回放，
// 因此与样式快照（ShapeItemState）分开存，样式命令不受影响。
struct PolygonPathState {
    QList<QPainterPath> paths;
    QPointF pos;
    QSizeF contentSize;
    QSizeF baseSize;

    bool operator==(const PolygonPathState& other) const
    {
        return paths == other.paths && pos == other.pos && contentSize == other.contentSize &&
               baseSize == other.baseSize;
    }
    bool operator!=(const PolygonPathState& other) const { return !(*this == other); }
};
