#include "canvas/CanvasViewCursor.h"

#include "canvas/CanvasView.h"

#include <QColor>
#include <QCursor>
#include <QPainter>
#include <QPen>
#include <QPixmap>
#include <QPointF>
#include <QPolygonF>

namespace {

// 画笔光标画成一支斜握的笔：笔尖就是热点，比十字更接近“笔落在这里”的手感。
// 深色描边加亮色内芯，白底与深色画布上都看得清，也不遮挡落点附近的内容。
QCursor PenCursor()
{
    static const QCursor PEN_CURSOR = [] {
        QPixmap pixmap(32, 32);
        pixmap.fill(Qt::transparent);
        QPainter painter(&pixmap);
        painter.setRenderHint(QPainter::Antialiasing, true);

        painter.setPen(QPen(QColor(17, 24, 39), 5.0, Qt::SolidLine, Qt::RoundCap));
        painter.drawLine(QPointF(26.0, 6.0), QPointF(10.0, 22.0));
        painter.setPen(QPen(QColor(249, 250, 251), 2.0, Qt::SolidLine, Qt::RoundCap));
        painter.drawLine(QPointF(25.5, 6.5), QPointF(11.0, 21.0));

        // 笔尖三角指向左下，尖端落在热点 (4,28) 上。
        painter.setPen(Qt::NoPen);
        painter.setBrush(QColor(17, 24, 39));
        painter.drawPolygon(QPolygonF({QPointF(10.5, 21.5), QPointF(4.0, 28.0), QPointF(12.5, 23.5)}));
        painter.end();
        return QCursor(pixmap, 4, 28);
    }();
    return PEN_CURSOR;
}

} // namespace

CanvasViewCursor::CanvasViewCursor(CanvasView* view) : m_view(view) {}

void CanvasViewCursor::Refresh(ToolMode mode, bool panning)
{
    if (panning) {
        m_view->viewport()->setCursor(Qt::ClosedHandCursor);
        return;
    }
    switch (mode) {
    case ToolMode::VIEW:
        m_view->viewport()->setCursor(Qt::OpenHandCursor);
        break;
    case ToolMode::BRUSH:
        m_view->viewport()->setCursor(PenCursor());
        break;
    case ToolMode::EDIT:
        m_view->viewport()->setCursor(Qt::ArrowCursor);
        break;
    case ToolMode::ANIMATION:
        // 停一下：动画模式不做画布级指针区分，保留箭头即可。
        m_view->viewport()->setCursor(Qt::ArrowCursor);
        break;
    }
}
