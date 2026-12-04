#pragma once

#include <QString>

// CanvasScene 各功能单元共用的常量集中在这里，避免拆到多个 TU 后出现两份漂移的副本。
namespace scene_constants {

constexpr qreal MIN_CANVAS_SIDE = 200.0;
constexpr qreal MAX_CANVAS_SIDE = 12000.0;
constexpr int MAX_ITEM_HEIGHT = 999999;
constexpr qreal LAYER_Z_STRIDE = 1000000.0;
constexpr int FIRST_USER_LAYER_ID = 1;
// 自适应导出在最小包围框外留的余量（每边 2px）：贴边裁图会被抗锯齿与像素取整削掉一丝。
constexpr qreal EXPORT_FIT_PADDING = 2.0;
// 棋盘格是长度单位基准：每格固定 64 逻辑像素（需求 16：由 32 扩大一倍）。
// 棋盘绘制与函数生成的「1 单位 = 1 格」共用这一份，避免两处 64 各自漂移。
constexpr qreal GRID_TILE_SIZE = 64.0;
// 背景层是数据里的固定层名：落盘写英文，界面上的显示名由图层行 / 属性行各取译文。
inline const QString BACKGROUND_LAYER_NAME = QStringLiteral("Background");

// 用户图层的默认名以 id 生成：落盘存的是这个中性写法，显示层再翻成当前语言，
// 英文界面不会出现「图层 2」这种中文默认名。
inline QString DefaultLayerName(int layerId)
{
    return QStringLiteral("Layer %1").arg(layerId);
}

// 默认层名是生成的元数据，显示层按当前语言翻成「Layer N / 图层 N」。
inline bool IsDefaultLayerName(const QString& name, int layerId)
{
    return name == DefaultLayerName(layerId);
}

} // namespace scene_constants
