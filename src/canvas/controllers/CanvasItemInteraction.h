#pragma once

#include "items/lines/LineAbstractItem.h"
#include "items/polygon/PolygonPathState.h"
#include "items/properties/ItemProperties.h"
#include "items/properties/TextAttributes.h"

#include <QJsonObject>
#include <QMap>
#include <QPointF>
#include <QSizeF>
#include <QString>
#include <QVariant>
#include <Qt>

class CanvasItem;
class TextItem;
class PolygonItem;
class QGraphicsSceneHoverEvent;
class QGraphicsSceneMouseEvent;

// 图元拖动交互：移动（含成组联动快照）、缩放（含最小边长与等比约束）、旋转（含步长吸附），
// 以及由图元自己实现的“自定义句柄拖拽”（角度 / 端点等）。同时承接悬停与鼠标事件分发：
// 交互开始时记录快照，结束时通过场景推入撤销记录；图元本身只保留交互状态。
class CanvasItemInteraction {
  public:
    explicit CanvasItemInteraction(CanvasItem* item);

    void BeginMove(const QPointF& scenePos);
    void ApplyMove(const QPointF& scenePos);
    void BeginResize(int handle, const QPointF& scenePos);
    void ApplyResize(const QPointF& scenePos, Qt::KeyboardModifiers modifiers);
    void ApplyContainerTextSelfScale(const QPointF& scenePos);
    void BeginRotate(const QPointF& scenePos);
    void ApplyRotate(const QPointF& scenePos);
    void FinishInteraction();

    void OnHoverMove(QGraphicsSceneHoverEvent* event);
    void OnHoverLeave(QGraphicsSceneHoverEvent* event);
    void OnMousePress(QGraphicsSceneMouseEvent* event);
    void OnMouseMove(QGraphicsSceneMouseEvent* event);
    void OnMouseRelease(QGraphicsSceneMouseEvent* event);
    void UpdateHoverCursor(const QPointF& pos);

  private:
    // 自定义句柄拖拽只改角度 / 端点这类派生属性，GeometryCommand 回放不了，
    // 因此按属性快照把真正变过的项推成一条 ItemPropertyCommand。
    void PushCustomHandleChange(const QMap<PropertyKey, QVariant>& before, int handle);

    CanvasItem* m_item = nullptr;
    bool m_customDrag = false;
    QMap<PropertyKey, QVariant> m_customDragBefore;
    // 直线 / 曲线端点句柄改的是几何节点，属性快照回放不了，单独存一份 GeometryState。
    LineAbstractItem* m_lineCustomDrag = nullptr;
    LineAbstractItem::GeometryState m_lineGeometryBefore;
    // 端点 / 拐点拖拽前的真实场景坐标，用于日志记录“从哪个位置移到哪个位置”。
    QList<QPointF> m_lineKnotsSceneBefore;
    bool m_hasLineKnots = false;
    bool m_hasBindingSnapshot = false;
    QJsonObject m_startBindingBefore;
    QJsonObject m_endBindingBefore;
    // 多边形顶点拖动改的是路径与尺寸，属性快照与几何命令都回放不了，单独存一份路径快照。
    PolygonItem* m_polygonCustomDrag = nullptr;
    PolygonPathState m_polygonPathBefore;
    // 容器文字等比缩放：BeginResize 快照起始字号，ApplyResize 按比例写真实字号
    // （拖文字自身角柄按指针距离比，缩放容器按宽比带动），撤销与几何合成一条宏。
    struct TextScaleSnapshot {
        TextItem* text = nullptr;
        QFont startFont;
    };
    QVector<TextScaleSnapshot> m_textScales;
    bool m_textSelfScale = false;
};
