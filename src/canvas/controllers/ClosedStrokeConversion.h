#pragma once

#include "items/properties/FillAttributes.h"

#include <QColor>
#include <QPainterPath>
#include <QRectF>
#include <QString>
#include <Qt>

class CurveItem;
class PolygonItem;

// 闭合笔画的面积转换：画笔收笔后首尾相接时，把笔迹中心线围出的最大一块连通填充
// 区域提取成一个多边形图元（只保留围出面积的外轮廓，非轮廓的内圈不保留），
// 其余连通块与原始笔迹都不保留。任何一步判定不通过都只填原因码，调用方据此回退到原有笔画逻辑。
namespace ClosedStroke {

// 转换时套用的工具栏样式：填充取工具栏的样式与颜色，描线沿用画笔颜色、宽度和描线样式。
struct Style {
    QColor fillColor;
    FillStyle fillStyle = FillStyle::NONE;
    QColor strokeColor;
    qreal strokeWidth = 1.0;
    Qt::PenStyle strokeStyle = Qt::SolidLine;
};

// 一次转换的完整结果：item 非空表示转换成功（尚未挂进场景，由调用方提交），
// 其余字段同时用于日志校准，失败时也尽量填满。
struct Result {
    PolygonItem* item = nullptr;
    QString reason;
    qreal gap = 0.0;
    qreal gapLimit = 0.0;
    qreal length = 0.0;
    qreal area = 0.0;
    qreal minArea = 0.0;
    int elements = 0;
    int parts = 0;
    int rings = 0;
    int vertices = 0;
    // 收笔回头穿过已有轨迹而闭合（首尾并未靠拢）时为 true，日志据此区分两种闭合方式。
    bool crossed = false;
    QRectF bounds;
};

Result Convert(const CurveItem& stroke, const Style& style);

// 日志明细：字段名固定，便于按值筛选与横向比对。
QString Describe(const Result& result);

} // namespace ClosedStroke
