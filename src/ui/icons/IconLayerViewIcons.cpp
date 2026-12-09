#include "ui/icons/IconLayerViewIcons.h"

#include <QPainter>
#include <QPainterPath>

namespace IconPainting {

namespace {

void DrawView(QPainter& painter, IconId)
{
    QPainterPath eye;
    eye.moveTo(2.5, 12.0);
    eye.cubicTo(7.0, 5.0, 17.0, 5.0, 21.5, 12.0);
    eye.cubicTo(17.0, 19.0, 7.0, 19.0, 2.5, 12.0);
    painter.drawPath(eye);
    painter.setBrush(painter.pen().color());
    painter.drawEllipse(QPointF(12.0, 12.0), 3.1, 3.1);
}

void DrawLock(QPainter& painter, IconId)
{
    QPainterPath shackle;
    shackle.moveTo(8.0, 12.5);
    shackle.lineTo(8.0, 9.0);
    shackle.cubicTo(8.0, 3.8, 16.0, 3.8, 16.0, 9.0);
    shackle.lineTo(16.0, 12.5);
    painter.drawPath(shackle);
    const QColor lockColor = painter.pen().color();
    painter.setBrush(lockColor);
    painter.drawRoundedRect(QRectF(4.0, 12.5, 16.0, 9.0), 2.2, 2.2);
    painter.setBrush(QColor(255, 255, 255));
    painter.setPen(Qt::NoPen);
    painter.drawEllipse(QPointF(12.0, 16.0), 1.6, 1.6);
    painter.drawRect(QRectF(11.2, 16.0, 1.6, 3.2));
    painter.setPen(QPen(lockColor, 1.6));
    painter.setBrush(Qt::NoBrush);
}

void DrawLayerUp(QPainter& painter, IconId)
{
    // 双层页片整体上移，表达“跨图层移动”。
    painter.setBrush(QColor(255, 255, 255));
    painter.drawRect(QRectF(5.0, 7.0, 12.0, 15.0));
    painter.setBrush(Qt::NoBrush);
    painter.drawRect(QRectF(3.0, 5.0, 12.0, 15.0));
    painter.setBrush(painter.pen().color());
    painter.setPen(Qt::NoPen);
    painter.drawRect(QRectF(3.0, 5.0, 12.0, 15.0));
    painter.setBrush(Qt::NoBrush);
    painter.setPen(QPen(painter.pen().color(), 1.9, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    painter.setBrush(QColor(255, 255, 255));
    painter.drawRect(QRectF(3.0, 5.0, 12.0, 15.0));
    painter.setBrush(Qt::NoBrush);
    painter.drawLine(QPointF(18.5, 14.5), QPointF(18.5, 21.5));
    painter.drawLine(QPointF(18.5, 14.5), QPointF(15.8, 17.2));
    painter.drawLine(QPointF(18.5, 14.5), QPointF(21.2, 17.2));
}

void DrawLayerDown(QPainter& painter, IconId)
{
    painter.setBrush(QColor(255, 255, 255));
    painter.drawRect(QRectF(5.0, 2.0, 12.0, 15.0));
    painter.setBrush(Qt::NoBrush);
    painter.drawRect(QRectF(3.0, 4.0, 12.0, 15.0));
    painter.setBrush(painter.pen().color());
    painter.setPen(Qt::NoPen);
    painter.drawRect(QRectF(3.0, 4.0, 12.0, 15.0));
    painter.setBrush(Qt::NoBrush);
    painter.setPen(QPen(painter.pen().color(), 1.9, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    painter.setBrush(QColor(255, 255, 255));
    painter.drawRect(QRectF(3.0, 4.0, 12.0, 15.0));
    painter.setBrush(Qt::NoBrush);
    painter.drawLine(QPointF(18.5, 9.5), QPointF(18.5, 16.5));
    painter.drawLine(QPointF(18.5, 16.5), QPointF(15.8, 13.8));
    painter.drawLine(QPointF(18.5, 16.5), QPointF(21.2, 13.8));
}

void DrawOrderUp(QPainter& painter, IconId)
{
    // 方块上移一层，表达“层内顺序 +1”。
    painter.setBrush(painter.pen().color());
    painter.drawRect(QRectF(4.0, 12.0, 10.0, 9.0));
    painter.setBrush(Qt::NoBrush);
    painter.setPen(QPen(painter.pen().color(), 1.9, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    painter.setBrush(QColor(255, 255, 255));
    painter.drawRect(QRectF(10.0, 3.0, 10.0, 9.0));
    painter.setBrush(Qt::NoBrush);
    painter.drawLine(QPointF(15.5, 15.5), QPointF(15.5, 22.5));
    painter.drawLine(QPointF(15.5, 15.5), QPointF(12.8, 18.2));
    painter.drawLine(QPointF(15.5, 15.5), QPointF(18.2, 18.2));
}

void DrawOrderDown(QPainter& painter, IconId)
{
    painter.setBrush(painter.pen().color());
    painter.drawRect(QRectF(4.0, 3.0, 10.0, 9.0));
    painter.setBrush(Qt::NoBrush);
    painter.setPen(QPen(painter.pen().color(), 1.9, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
    painter.setBrush(QColor(255, 255, 255));
    painter.drawRect(QRectF(10.0, 12.0, 10.0, 9.0));
    painter.setBrush(Qt::NoBrush);
    painter.drawLine(QPointF(15.5, 8.5), QPointF(15.5, 15.5));
    painter.drawLine(QPointF(15.5, 15.5), QPointF(12.8, 12.8));
    painter.drawLine(QPointF(15.5, 15.5), QPointF(18.2, 12.8));
}

void DrawFullScreen(QPainter& painter, IconId)
{
    // 四角括号把画面铺满，中央留一块画布：全屏的语义与「适应窗口」区分开。
    constexpr qreal ARM = 6.0;
    constexpr qreal INSET = 3.0;
    constexpr qreal OUTER = 21.0;
    painter.drawLine(QPointF(INSET, INSET + ARM), QPointF(INSET, INSET));
    painter.drawLine(QPointF(INSET, INSET), QPointF(INSET + ARM, INSET));
    painter.drawLine(QPointF(OUTER - ARM, INSET), QPointF(OUTER, INSET));
    painter.drawLine(QPointF(OUTER, INSET), QPointF(OUTER, INSET + ARM));
    painter.drawLine(QPointF(OUTER, OUTER - ARM), QPointF(OUTER, OUTER));
    painter.drawLine(QPointF(OUTER, OUTER), QPointF(OUTER - ARM, OUTER));
    painter.drawLine(QPointF(INSET + ARM, OUTER), QPointF(INSET, OUTER));
    painter.drawLine(QPointF(INSET, OUTER), QPointF(INSET, OUTER - ARM));
    painter.setBrush(Qt::NoBrush);
    painter.drawRect(QRectF(8.5, 8.5, 7.0, 7.0));
}

void DrawLink(QPainter& painter, IconId)
{
    painter.save();
    painter.translate(12.0, 12.0);
    painter.rotate(-45.0);
    painter.drawRoundedRect(QRectF(-9.0, -4.0, 9.0, 8.0), 3.0, 3.0);
    painter.drawRoundedRect(QRectF(0.0, -4.0, 9.0, 8.0), 3.0, 3.0);
    painter.restore();
}

void DrawPlay(QPainter& painter, IconId)
{
    // 实心三角略微右移，视觉重心落在图标中心。
    QPainterPath triangle;
    triangle.moveTo(8.6, 5.4);
    triangle.lineTo(19.2, 12.0);
    triangle.lineTo(8.6, 18.6);
    triangle.closeSubpath();
    const QColor fillColor = painter.pen().color();
    painter.setPen(Qt::NoPen);
    painter.setBrush(fillColor);
    painter.drawPath(triangle);
}

void DrawPause(QPainter& painter, IconId)
{
    const QColor barColor = painter.pen().color();
    painter.setPen(Qt::NoPen);
    painter.setBrush(barColor);
    painter.drawRoundedRect(QRectF(7.6, 5.4, 3.4, 13.2), 1.0, 1.0);
    painter.drawRoundedRect(QRectF(13.0, 5.4, 3.4, 13.2), 1.0, 1.0);
}

void DrawStop(QPainter& painter, IconId)
{
    // 停止：实心圆角方块，与三角/双竖条是同一套播放控制语言。
    const QColor fillColor = painter.pen().color();
    painter.setPen(Qt::NoPen);
    painter.setBrush(fillColor);
    painter.drawRoundedRect(QRectF(6.8, 6.8, 10.4, 10.4), 1.6, 1.6);
}

void DrawFilm(QPainter& painter, IconId)
{
    // 照片底片：上下各一排齿孔，中间一条画面带用两条竖线分成三格，像连续几张底片。
    const QColor stroke = painter.pen().color();
    painter.setBrush(Qt::NoBrush);
    painter.drawRoundedRect(QRectF(3.2, 5.8, 17.6, 12.4), 1.5, 1.5);
    painter.setPen(Qt::NoPen);
    painter.setBrush(stroke);
    for (int i = 0; i < 4; ++i) {
        const qreal x = 4.6 + i * 4.0;
        painter.drawRect(QRectF(x, 6.9, 2.6, 1.5));
        painter.drawRect(QRectF(x, 15.6, 2.6, 1.5));
    }
    painter.setPen(QPen(stroke, 1.4));
    painter.drawLine(QPointF(9.0, 9.3), QPointF(9.0, 14.7));
    painter.drawLine(QPointF(15.0, 9.3), QPointF(15.0, 14.7));
}

constexpr struct IconEntry {
    IconId id;
    void (*draw)(QPainter&, IconId);
} ENTRIES[] = {
    {IconId::VIEW, DrawView},        {IconId::LOCK, DrawLock},
    {IconId::LINK, DrawLink},        {IconId::FULLSCREEN, DrawFullScreen},
    {IconId::LAYER_UP, DrawLayerUp}, {IconId::LAYER_DOWN, DrawLayerDown},
    {IconId::ORDER_UP, DrawOrderUp}, {IconId::ORDER_DOWN, DrawOrderDown},
    {IconId::PLAY, DrawPlay},        {IconId::PAUSE, DrawPause},
    {IconId::STOP, DrawStop},        {IconId::FILM, DrawFilm},
};

} // namespace

bool PaintLayerView(QPainter& painter, IconId id)
{
    for (const IconEntry& entry : ENTRIES) {
        if (entry.id == id) {
            entry.draw(painter, id);
            return true;
        }
    }
    return false;
}

} // namespace IconPainting
