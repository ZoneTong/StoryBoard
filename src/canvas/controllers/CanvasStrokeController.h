#pragma once

#include "items/properties/FillAttributes.h"

#include <QColor>
#include <QPoint>
#include <QString>
#include <Qt>
#include <QtGlobal>

class CanvasScene;
class CanvasView;
class CurveItem;

// 画笔交互：进行中的自由笔画、画笔颜色 / 粗细 / 收尾平滑容差，按下起笔、移动加点、
// 收尾提交或取消。图层锁定 / 隐藏时给出状态栏提示，不起笔。
// 工具栏的填充样式与填充色也下发到这里：闭合的笔画要按它们落成多边形图元。
class CanvasStrokeController {
  public:
    explicit CanvasStrokeController(CanvasView* view, CanvasScene* scene);

    QColor BrushColor() const { return m_brushColor; }
    qreal BrushWidth() const { return m_brushWidth; }
    qreal StrokeSmoothing() const { return m_strokeSmoothing; }
    bool HasActiveStroke() const { return m_activeStroke != nullptr; }

    void SetBrushColor(const QColor& color);
    void SetBrushWidth(qreal width);
    void SetStrokeSmoothing(qreal tolerance);
    void SetFillStyle(FillStyle style) { m_fillStyle = style; }
    void SetStrokeStyle(Qt::PenStyle style) { m_strokeStyle = style; }
    void SetFillColor(const QColor& color)
    {
        if (color.isValid()) {
            m_fillColor = color;
        }
    }

    // 起笔；图层不可写时发状态栏提示并返回 false。
    bool BeginStroke(const QPoint& viewportPos);
    void AppendPoint(const QPoint& viewportPos);
    void FinishStroke();
    void CancelStroke();

  private:
    // 收笔后首尾相接、且工具栏填充不为"无"时，把中心线围出的最大连通区域落成多边形；
    // 返回是否已转换并提交（原笔画随之丢弃）。
    bool TryConvertClosedStroke(CurveItem* stroke);

    CanvasView* m_view = nullptr;
    CanvasScene* m_scene = nullptr;
    CurveItem* m_activeStroke = nullptr;
    QString m_startTargetUid;
    QPoint m_lastViewportPos;
    QColor m_brushColor = QColor(30, 41, 59);
    qreal m_brushWidth = 4.0;
    qreal m_strokeSmoothing = 2.0;
    FillStyle m_fillStyle = FillStyle::NONE;
    QColor m_fillColor;
    Qt::PenStyle m_strokeStyle = Qt::SolidLine;
};
