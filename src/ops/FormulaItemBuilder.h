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

// 生成未挂场景的图元；返回空列表表示这条公式没有可见几何。
QList<CanvasItem*> Build(const FunctionPlot::Result& result, const Placement& placement, const Style& style);

} // namespace FormulaItems
