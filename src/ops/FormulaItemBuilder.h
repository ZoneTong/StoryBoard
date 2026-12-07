#pragma once

#include "items/properties/FillAttributes.h"
#include "ops/FormulaPlot.h"

#include <QColor>
#include <QList>
#include <QPointF>

class CanvasItem;

// 采样结果 → 图元列表。这一段原先埋在插入流程里、离不开弹窗，抽出来之后
// 识别与落图元本身就能单独自检；调用方仍负责命名、写备注、入栈与成组。
namespace FormulaItems {

struct Style {
    QColor stroke; // 无效表示不描线
    QColor fill;   // 无效表示不填充
    FillStyle fillStyle = FillStyle::NONE;
    qreal strokeWidth = 1.0;
};

struct Placement {
    QPointF origin; // 公式原点到场景的落点
    qreal scale = 1.0;
};

// 预览与落图元共用的基准倍率：整条曲线宽 2 格（128px），纯竖直线按高度归一。
qreal BaseScale(const FunctionPlot::Result& result);

// 各识别族的产物数量：只做识别、不建图元，供对话框在预览旁标注「会变成什么」。
struct KindCounts {
    int line = 0;
    int arc = 0;
    int sine = 0;
    int angle = 0;
    int ellipse = 0;
    int sector = 0;
    int rectangle = 0;
    int triangle = 0;
    int parallelogram = 0;
    int diamond = 0;
    int hexagon = 0;
    int polygonFace = 0;
    int curve = 0;
    // 正弦拟合成立但周期超过 12 的链数：这些链落成自由曲线，预览据此提示一句。
    int wideSine = 0;
};

KindCounts Count(const FunctionPlot::Result& result);

// 生成未挂场景的图元；返回空列表表示这条公式没有可见几何。
QList<CanvasItem*> Build(const FunctionPlot::Result& result, const Placement& placement, const Style& style);

} // namespace FormulaItems
