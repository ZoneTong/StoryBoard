#include "ui/icons/IconShapeGraphicIcons.h"

#include <QPainter>
#include <QPainterPath>
#include <QtMath>

namespace IconPainting {

namespace {

void DrawShapes(QPainter& painter, IconId)
{
    painter.drawRoundedRect(QRectF(3.0, 3.0, 11.0, 9.0), 1.8, 1.8);
    painter.drawEllipse(QPointF(15.5, 15.0), 5.5, 5.5);
    QPainterPath triangle;
    triangle.moveTo(8.0, 21.0);
    triangle.lineTo(3.5, 13.5);
    triangle.lineTo(12.5, 13.5);
    triangle.closeSubpath();
    painter.drawPath(triangle);
}

void DrawImage(QPainter& painter, IconId)
{
    painter.drawRoundedRect(QRectF(3.0, 4.0, 18.0, 16.0), 2.0, 2.0);
    painter.drawEllipse(QPointF(8.5, 9.0), 2.0, 2.0);
    QPainterPath hills;
    hills.moveTo(4.0, 18.0);
    hills.lineTo(9.5, 12.0);
    hills.lineTo(13.5, 16.0);
    hills.lineTo(16.5, 13.0);
    hills.lineTo(20.0, 18.0);
    painter.drawPath(hills);
}

void DrawLineArt(QPainter& painter, IconId)
{
    // 一个画框加里面一条单线轮廓，表达“把图片描成线稿”。
    painter.drawRoundedRect(QRectF(3.0, 4.0, 18.0, 16.0), 2.0, 2.0);
    QPainterPath contour;
    contour.moveTo(5.5, 17.0);
    contour.lineTo(9.0, 10.5);
    contour.lineTo(12.5, 14.5);
    contour.lineTo(16.0, 8.5);
    contour.lineTo(18.5, 17.0);
    painter.drawPath(contour);
}

void DrawBackground(QPainter& painter, IconId)
{
    painter.drawRoundedRect(QRectF(3.0, 4.0, 18.0, 16.0), 2.0, 2.0);
    painter.save();
    painter.setClipRect(QRectF(4.0, 5.0, 16.0, 14.0));
    painter.fillRect(QRectF(4.0, 5.0, 5.0, 5.0), painter.pen().color());
    painter.fillRect(QRectF(14.0, 5.0, 5.0, 5.0), painter.pen().color());
    painter.fillRect(QRectF(9.0, 10.0, 5.0, 5.0), painter.pen().color());
    painter.fillRect(QRectF(4.0, 15.0, 5.0, 4.0), painter.pen().color());
    painter.fillRect(QRectF(19.0, 15.0, 1.5, 4.0), painter.pen().color());
    painter.restore();
}

void DrawGrid(QPainter& painter, IconId)
{
    painter.drawRoundedRect(QRectF(3.0, 3.0, 18.0, 18.0), 1.5, 1.5);
    painter.drawLine(QPointF(9.0, 3.0), QPointF(9.0, 21.0));
    painter.drawLine(QPointF(15.0, 3.0), QPointF(15.0, 21.0));
    painter.drawLine(QPointF(3.0, 9.0), QPointF(21.0, 9.0));
    painter.drawLine(QPointF(3.0, 15.0), QPointF(21.0, 15.0));
}

void DrawPalette(QPainter& painter, IconId)
{
    QPainterPath palette;
    palette.moveTo(12.0, 3.0);
    palette.cubicTo(5.0, 3.0, 2.0, 9.0, 3.2, 14.5);
    palette.cubicTo(4.5, 20.5, 10.0, 21.5, 12.5, 19.0);
    palette.cubicTo(14.0, 17.5, 12.0, 16.0, 13.5, 14.5);
    palette.cubicTo(15.0, 13.0, 21.5, 15.0, 21.0, 9.5);
    palette.cubicTo(20.6, 5.5, 16.5, 3.0, 12.0, 3.0);
    painter.drawPath(palette);
    painter.setBrush(painter.pen().color());
    painter.drawEllipse(QPointF(8.5, 8.5), 1.4, 1.4);
    painter.drawEllipse(QPointF(13.0, 7.0), 1.4, 1.4);
    painter.drawEllipse(QPointF(7.5, 13.0), 1.4, 1.4);
    painter.setBrush(Qt::NoBrush);
    painter.drawEllipse(QPointF(16.0, 12.0), 1.8, 1.8);
}

void DrawCorner(QPainter& painter, IconId)
{
    // 一角带圆弧的方框，表达“矩形圆角”。
    QPainterPath frame;
    frame.moveTo(4.0, 16.5);
    frame.lineTo(4.0, 10.0);
    frame.quadTo(4.0, 4.0, 10.0, 4.0);
    frame.lineTo(20.0, 4.0);
    painter.drawPath(frame);
    painter.setBrush(painter.pen().color());
    painter.setPen(Qt::NoPen);
    painter.drawEllipse(QPointF(6.8, 6.8), 1.4, 1.4);
}

void DrawSmooth(QPainter& painter, IconId)
{
    // 一条手绘波浪线加两个控制点，表达“把抖动收敛成平滑曲线”。
    QPainterPath wave;
    wave.moveTo(2.5, 16.0);
    wave.cubicTo(6.0, 4.0, 10.5, 21.0, 14.5, 10.0);
    wave.cubicTo(17.5, 3.0, 20.0, 12.0, 21.5, 16.0);
    painter.drawPath(wave);
    painter.setBrush(painter.pen().color());
    painter.drawEllipse(QPointF(2.5, 16.0), 1.5, 1.5);
    painter.drawEllipse(QPointF(21.5, 16.0), 1.5, 1.5);
    painter.setBrush(Qt::NoBrush);
}

void DrawRoute(QPainter& painter, IconId)
{
    // 横纵轴折线：左下起、竖直上行后横折到右上，两端点各一枚连接点。
    QPainterPath elbow;
    elbow.moveTo(3.5, 18.0);
    elbow.lineTo(3.5, 7.0);
    elbow.lineTo(18.5, 7.0);
    painter.drawPath(elbow);
    painter.setBrush(painter.pen().color());
    painter.drawEllipse(QPointF(3.5, 18.0), 1.5, 1.5);
    painter.drawEllipse(QPointF(18.5, 7.0), 1.5, 1.5);
    painter.setBrush(Qt::NoBrush);
}

void DrawOpacity(QPainter& painter, IconId)
{
    // 左实右虚的圆，表达“不透明度”。
    QPainterPath left;
    left.moveTo(12.0, 3.5);
    left.arcTo(QRectF(3.5, 3.5, 17.0, 17.0), 90.0, 180.0);
    left.closeSubpath();
    painter.setBrush(painter.pen().color());
    painter.drawPath(left);
    painter.setBrush(Qt::NoBrush);
    painter.setPen(QPen(painter.pen().color(), 1.9, Qt::DashLine, Qt::RoundCap, Qt::RoundJoin));
    painter.drawArc(QRectF(3.5, 3.5, 17.0, 17.0), -90 * 16, 180 * 16);
}

void DrawAngleRight(QPainter& painter, IconId)
{
    // 底角 A：顶点在左下，一条边沿底边向右、另一条斜向右上，开口朝右。
    painter.drawLine(QPointF(4.0, 18.0), QPointF(20.0, 18.0));
    painter.drawLine(QPointF(4.0, 18.0), QPointF(18.5, 6.0));
}

void DrawAngleLeft(QPainter& painter, IconId)
{
    // 底角 B：顶点在右下，一条边沿底边向左、另一条斜向左上，开口朝左。
    painter.drawLine(QPointF(20.0, 18.0), QPointF(4.0, 18.0));
    painter.drawLine(QPointF(20.0, 18.0), QPointF(5.5, 6.0));
}

void DrawArrowStart(QPainter& painter, IconId)
{
    // 起点箭头：箭头朝左，落在线的左端。
    painter.drawLine(QPointF(4.0, 12.0), QPointF(19.0, 12.0));
    painter.drawLine(QPointF(4.0, 12.0), QPointF(9.0, 7.5));
    painter.drawLine(QPointF(4.0, 12.0), QPointF(9.0, 16.5));
}

void DrawArrowEnd(QPainter& painter, IconId)
{
    // 终点箭头：与起点图标左右镜像，箭头朝右。
    painter.drawLine(QPointF(5.0, 12.0), QPointF(20.0, 12.0));
    painter.drawLine(QPointF(20.0, 12.0), QPointF(15.0, 7.5));
    painter.drawLine(QPointF(20.0, 12.0), QPointF(15.0, 16.5));
}

void DrawSineCycles(QPainter& painter, IconId)
{
    // 正弦周期数：一个波峰，波峰下方一支左右双向箭头，表达周期沿轴往复推进。
    // 波峰与箭杆都关于 x=12 居中对称。
    QPainterPath wave;
    wave.moveTo(6.0, 13.0);
    wave.cubicTo(9.0, 5.5, 15.0, 5.5, 18.0, 13.0);
    painter.drawPath(wave);
    painter.drawLine(QPointF(4.0, 19.5), QPointF(20.0, 19.5));
    painter.drawLine(QPointF(4.0, 19.5), QPointF(7.0, 17.0));
    painter.drawLine(QPointF(4.0, 19.5), QPointF(7.0, 22.0));
    painter.drawLine(QPointF(20.0, 19.5), QPointF(17.0, 17.0));
    painter.drawLine(QPointF(20.0, 19.5), QPointF(17.0, 22.0));
}

void DrawSineAmplitude(QPainter& painter, IconId)
{
    // 正弦振幅：一个波峰，波峰右侧一支上下双向箭头，表达波峰到谷的高度。
    QPainterPath wave;
    wave.moveTo(3.0, 18.0);
    wave.cubicTo(5.5, 4.0, 10.5, 4.0, 13.0, 18.0);
    painter.drawPath(wave);
    painter.drawLine(QPointF(19.0, 6.0), QPointF(19.0, 21.0));
    painter.drawLine(QPointF(19.0, 6.0), QPointF(16.3, 8.8));
    painter.drawLine(QPointF(19.0, 6.0), QPointF(21.7, 8.8));
    painter.drawLine(QPointF(19.0, 21.0), QPointF(16.3, 18.2));
    painter.drawLine(QPointF(19.0, 21.0), QPointF(21.7, 18.2));
}

namespace {

// 椭圆半轴两行的公共轮廓：中心 (12,12)、半长轴 9、半短轴 6。
// 半轴是从中心量到轮廓的量，所以线段从中心出发，不是从焦点出发（焦半径语义不同）。
constexpr QPointF AXIS_CENTER(12.0, 12.0);

void DrawAxisEllipse(QPainter& painter)
{
    painter.drawEllipse(QRectF(3.0, 6.0, 18.0, 12.0));
}

void DrawAxisCenterDot(QPainter& painter, const QPointF& center)
{
    // 先取颜色再换成 NoPen：换成 NoPen 之后 pen().color() 已经不是图标色了。
    const QColor color = painter.pen().color();
    painter.save();
    painter.setPen(Qt::NoPen);
    painter.setBrush(color);
    painter.drawEllipse(center, 1.1, 1.1);
    painter.restore();
}

} // namespace

void DrawAxisMajor(QPainter& painter, IconId)
{
    // 长半轴：椭圆 + 中心点 + 从中心沿长轴量到右顶点的横线。
    DrawAxisEllipse(painter);
    DrawAxisCenterDot(painter, AXIS_CENTER);
    painter.drawLine(AXIS_CENTER, QPointF(21.0, 12.0));
}

void DrawAxisMinor(QPainter& painter, IconId)
{
    // 短半轴：椭圆 + 中心点 + 从中心竖直量到上顶点的短线。
    DrawAxisEllipse(painter);
    DrawAxisCenterDot(painter, AXIS_CENTER);
    painter.drawLine(AXIS_CENTER, QPointF(12.0, 6.0));
}

QPointF PolarPoint(const QPointF& center, qreal radius, qreal degrees)
{
    const qreal radians = qDegreesToRadians(degrees);
    return QPointF(center.x() + radius * qCos(radians), center.y() - radius * qSin(radians));
}

// 扇形角度行图标（按设计稿 64 格 SVG「扇形角度图标.svg」改写）
// 起始角 = 0° 基线到 30° 起始边之间的虚线小扇形；扫过角 = 30°~150° 的实线扇形；
// 两段弧末端各收一枚顺着顺时针张开的开口箭头。设计稿是 64 格细线（线宽 0.4~1.1 格），
// 直接等比缩到 16px 会整条消失，所以线宽、虚线节奏、箭头翼长按 16px 观感放大，几何比例不动。
constexpr QPointF SECTOR_CENTER(12.0, 17.2);
constexpr qreal SECTOR_RADIUS = 10.4;
constexpr qreal SECTOR_BASE_ANGLE = 0.0;
constexpr qreal SECTOR_START_EDGE = 30.0;
constexpr qreal SECTOR_END_EDGE = 150.0;
constexpr qreal SECTOR_SPOKE_PEN = 1.35;
constexpr qreal SECTOR_ARC_PEN = 1.9;
constexpr qreal SECTOR_ARROW_WING = 3.9;
constexpr qreal SECTOR_ARROW_ANGLE = 26.0;
constexpr qreal SECTOR_ARROW_PEN = 1.25;

QRectF SectorRing()
{
    return QRectF(SECTOR_CENTER.x() - SECTOR_RADIUS, SECTOR_CENTER.y() - SECTOR_RADIUS, SECTOR_RADIUS * 2.0,
                  SECTOR_RADIUS * 2.0);
}

// Qt 的 dashPattern 以笔宽为单位，传实长要先除以笔宽。
QPen SectorDashPen(QPen pen, qreal onLength, qreal offLength)
{
    QVector<qreal> pattern;
    pattern << onLength / pen.widthF() << offLength / pen.widthF();
    pen.setStyle(Qt::CustomDashLine);
    pen.setDashPattern(pattern);
    return pen;
}

void DrawSectorSpoke(QPainter& painter, qreal degrees, bool dashed)
{
    QPen pen(painter.pen().color(), SECTOR_SPOKE_PEN, Qt::SolidLine, Qt::RoundCap);
    if (dashed) {
        pen = SectorDashPen(pen, 2.4, 1.7);
    }
    painter.save();
    painter.setBrush(Qt::NoBrush);
    painter.setPen(pen);
    painter.drawLine(SECTOR_CENTER, PolarPoint(SECTOR_CENTER, SECTOR_RADIUS, degrees));
    painter.restore();
}

void DrawSectorArc(QPainter& painter, qreal from, qreal to, bool dashed)
{
    QPainterPath arc;
    arc.arcMoveTo(SectorRing(), from);
    arc.arcTo(SectorRing(), from, to - from);

    QPen pen(painter.pen().color(), SECTOR_ARC_PEN, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
    if (dashed) {
        pen = SectorDashPen(pen, 2.2, 1.5);
    }
    painter.save();
    painter.setBrush(Qt::NoBrush);
    painter.setPen(pen);
    painter.drawPath(arc);
    painter.restore();
}

// 弧线末端的开口箭头：两翼从弧端点沿顺时针切向各张开 SECTOR_ARROW_ANGLE。
void DrawSectorArrowHead(QPainter& painter, qreal degrees)
{
    const QColor ink = painter.pen().color();
    const qreal radians = qDegreesToRadians(degrees);
    const QPointF tip = PolarPoint(SECTOR_CENTER, SECTOR_RADIUS, degrees);
    const qreal tangentAngle = qAtan2(qCos(radians), qSin(radians));

    QPainterPath chevron;
    for (int i = 0; i < 2; ++i) {
        const qreal wingAngle = tangentAngle + (i == 0 ? 1.0 : -1.0) * qDegreesToRadians(SECTOR_ARROW_ANGLE);
        chevron.moveTo(tip);
        chevron.lineTo(tip + QPointF(qCos(wingAngle), qSin(wingAngle)) * SECTOR_ARROW_WING);
    }
    painter.save();
    painter.setBrush(Qt::NoBrush);
    painter.setPen(QPen(ink, SECTOR_ARROW_PEN, Qt::SolidLine, Qt::RoundCap));
    painter.drawPath(chevron);
    painter.restore();
}

void DrawSectorStartWedge(QPainter& painter)
{
    DrawSectorSpoke(painter, SECTOR_BASE_ANGLE, true);
    DrawSectorSpoke(painter, SECTOR_START_EDGE, true);
    DrawSectorArc(painter, SECTOR_BASE_ANGLE, SECTOR_START_EDGE, true);

    painter.save();
    painter.setPen(Qt::NoPen);
    painter.setBrush(painter.pen().color());
    painter.drawEllipse(PolarPoint(SECTOR_CENTER, SECTOR_RADIUS, SECTOR_BASE_ANGLE), 0.6, 0.6);
    painter.restore();

    DrawSectorArrowHead(painter, SECTOR_START_EDGE);
}

void DrawSectorSweepWedge(QPainter& painter)
{
    DrawSectorSpoke(painter, SECTOR_START_EDGE, false);
    DrawSectorSpoke(painter, SECTOR_END_EDGE, false);
    DrawSectorArc(painter, SECTOR_START_EDGE, SECTOR_END_EDGE, false);
    DrawSectorArrowHead(painter, SECTOR_END_EDGE);
}

void DrawSector(QPainter& painter, IconId)
{
    DrawSectorStartWedge(painter);
    DrawSectorSweepWedge(painter);
}

// 扇形起始角 / 扫过角行图标（按设计稿重绘）：半圆量角器，左半直径与起始边为实线，
// 右半基线与剩余弧为虚线；左端起始射线与起始边端点各带一枚箭头。
constexpr QPointF SECTOR_ANGLE_CENTER(12.0, 17.0);
constexpr qreal SECTOR_ANGLE_RADIUS = 10.0;
constexpr qreal SECTOR_ANGLE_EDGE = 60.0;
constexpr qreal SECTOR_ANGLE_PEN = 1.6;
constexpr qreal SECTOR_ANGLE_ARROW_WING = 3.7;
constexpr qreal SECTOR_ANGLE_ARROW_ANGLE = 26.0;
constexpr qreal SECTOR_ANGLE_ARROW_PEN = 1.7;
constexpr qreal SECTOR_ANGLE_ARROW_OUTSET = 0.7;
constexpr qreal SECTOR_ANGLE_RAY_ANGLE = 140.0;
constexpr qreal SECTOR_ANGLE_RAY_LEN = 2.6;
constexpr qreal SECTOR_ANGLE_RAY_WING = 2.7;

QRectF SectorAngleRing()
{
    return QRectF(SECTOR_ANGLE_CENTER.x() - SECTOR_ANGLE_RADIUS, SECTOR_ANGLE_CENTER.y() - SECTOR_ANGLE_RADIUS,
                  SECTOR_ANGLE_RADIUS * 2.0, SECTOR_ANGLE_RADIUS * 2.0);
}

void DrawSectorAngleSpoke(QPainter& painter, qreal degrees, bool dashed)
{
    QPen pen(painter.pen().color(), SECTOR_ANGLE_PEN, Qt::SolidLine, Qt::RoundCap);
    if (dashed) {
        pen = SectorDashPen(pen, 2.2, 1.6);
    }
    painter.save();
    painter.setBrush(Qt::NoBrush);
    painter.setPen(pen);
    painter.drawLine(SECTOR_ANGLE_CENTER, PolarPoint(SECTOR_ANGLE_CENTER, SECTOR_ANGLE_RADIUS, degrees));
    painter.restore();
}

void DrawSectorAngleArc(QPainter& painter, qreal from, qreal to, bool dashed)
{
    QPainterPath arc;
    arc.arcMoveTo(SectorAngleRing(), from);
    arc.arcTo(SectorAngleRing(), from, to - from);

    QPen pen(painter.pen().color(), SECTOR_ANGLE_PEN, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin);
    if (dashed) {
        pen = SectorDashPen(pen, 2.0, 1.5);
    }
    painter.save();
    painter.setBrush(Qt::NoBrush);
    painter.setPen(pen);
    painter.drawPath(arc);
    painter.restore();
}

// 起始边端点的开口箭头：尖端沿半径探出轮廓，两翼沿切线两侧张开。
void DrawSectorAngleArrow(QPainter& painter, qreal degrees)
{
    const QColor ink = painter.pen().color();
    const qreal radians = qDegreesToRadians(degrees);
    const QPointF tip = PolarPoint(SECTOR_ANGLE_CENTER, SECTOR_ANGLE_RADIUS + SECTOR_ANGLE_ARROW_OUTSET, degrees);
    const qreal tangentAngle = qAtan2(qCos(radians), qSin(radians));

    QPainterPath chevron;
    for (int i = 0; i < 2; ++i) {
        const qreal wingAngle = tangentAngle + (i == 0 ? 1.0 : -1.0) * qDegreesToRadians(SECTOR_ANGLE_ARROW_ANGLE);
        chevron.moveTo(tip);
        chevron.lineTo(tip + QPointF(qCos(wingAngle), qSin(wingAngle)) * SECTOR_ANGLE_ARROW_WING);
    }
    painter.save();
    painter.setBrush(Qt::NoBrush);
    painter.setPen(QPen(ink, SECTOR_ANGLE_ARROW_PEN, Qt::SolidLine, Qt::RoundCap));
    painter.drawPath(chevron);
    painter.restore();
}

// 左端起始射线端点的线性箭头：杆沿射线方向伸出，尖端两翼往回张开。
void DrawSectorAngleRayArrow(QPainter& painter, const QPointF& origin)
{
    const QColor ink = painter.pen().color();
    const qreal radians = qDegreesToRadians(SECTOR_ANGLE_RAY_ANGLE);
    const QPointF dir(qCos(radians), -qSin(radians));
    const QPointF tip = origin + dir * SECTOR_ANGLE_RAY_LEN;

    QPainterPath chevron;
    for (int i = 0; i < 2; ++i) {
        const qreal wingAngle =
            qDegreesToRadians(SECTOR_ANGLE_RAY_ANGLE + 180.0) + (i == 0 ? 1.0 : -1.0) * qDegreesToRadians(30.0);
        chevron.moveTo(tip);
        chevron.lineTo(tip + QPointF(qCos(wingAngle), qSin(wingAngle)) * SECTOR_ANGLE_RAY_WING);
    }
    painter.save();
    painter.setBrush(Qt::NoBrush);
    painter.setPen(QPen(ink, SECTOR_ANGLE_ARROW_PEN, Qt::SolidLine, Qt::RoundCap));
    painter.drawLine(origin, tip - dir * 0.6);
    painter.drawPath(chevron);
    painter.restore();
}

void DrawSectorAngle(QPainter& painter, IconId)
{
    // 实线：扫过弧（180°→起始边）、左半直径、起始边半径。
    DrawSectorAngleArc(painter, 180.0, SECTOR_ANGLE_EDGE, false);
    DrawSectorAngleSpoke(painter, 180.0, false);
    DrawSectorAngleSpoke(painter, SECTOR_ANGLE_EDGE, false);
    // 虚线：剩余弧（起始边→0°）、右半基线直径、右端直角标记。
    DrawSectorAngleArc(painter, SECTOR_ANGLE_EDGE, 0.0, true);
    DrawSectorAngleSpoke(painter, 0.0, true);

    const QPointF right = PolarPoint(SECTOR_ANGLE_CENTER, SECTOR_ANGLE_RADIUS, 0.0);
    painter.save();
    painter.setBrush(Qt::NoBrush);
    painter.setPen(SectorDashPen(QPen(painter.pen().color(), SECTOR_ANGLE_PEN, Qt::SolidLine, Qt::RoundCap), 2.0, 1.5));
    painter.drawLine(right, QPointF(right.x(), right.y() + 3.2));
    painter.restore();

    // 左端起始角小弧，与射线端点的线性箭头。
    const QPointF left = PolarPoint(SECTOR_ANGLE_CENTER, SECTOR_ANGLE_RADIUS, 180.0);
    painter.save();
    painter.setBrush(Qt::NoBrush);
    painter.setPen(QPen(painter.pen().color(), SECTOR_ANGLE_PEN, Qt::SolidLine, Qt::RoundCap));
    QPainterPath corner;
    corner.arcMoveTo(QRectF(left.x() - 3.2, left.y() - 3.2, 6.4, 6.4), 180.0);
    corner.arcTo(QRectF(left.x() - 3.2, left.y() - 3.2, 6.4, 6.4), 180.0, -40.0);
    painter.drawPath(corner);
    painter.restore();
    DrawSectorAngleRayArrow(painter, left);

    DrawSectorAngleArrow(painter, SECTOR_ANGLE_EDGE);
}

void DrawFunction(QPainter& painter, IconId)
{
    // 坐标轴加一条公式曲线：与「正弦波」图元的波纹图标区分开，表达“按公式出图”。
    painter.drawLine(QPointF(4.0, 3.5), QPointF(4.0, 20.0));
    painter.drawLine(QPointF(4.0, 20.0), QPointF(21.0, 20.0));
    QPainterPath curve;
    curve.moveTo(5.5, 17.5);
    curve.cubicTo(9.0, 18.5, 7.5, 8.5, 12.0, 8.5);
    curve.cubicTo(16.0, 8.5, 15.5, 14.0, 20.0, 9.5);
    painter.drawPath(curve);
}

constexpr struct IconEntry {
    IconId id;
    void (*draw)(QPainter&, IconId);
} ENTRIES[] = {
    {IconId::SHAPES, DrawShapes},
    {IconId::IMAGE, DrawImage},
    {IconId::LINE_ART, DrawLineArt},
    {IconId::BACKGROUND, DrawBackground},
    {IconId::GRID, DrawGrid},
    {IconId::PALETTE, DrawPalette},
    {IconId::CORNER, DrawCorner},
    {IconId::SMOOTH, DrawSmooth},
    {IconId::ROUTE, DrawRoute},
    {IconId::OPACITY, DrawOpacity},
    {IconId::ANGLE_RIGHT, DrawAngleRight},
    {IconId::ANGLE_LEFT, DrawAngleLeft},
    {IconId::ARROW_START, DrawArrowStart},
    {IconId::ARROW_END, DrawArrowEnd},
    {IconId::SINE_CYCLES, DrawSineCycles},
    {IconId::SINE_AMPLITUDE, DrawSineAmplitude},
    {IconId::AXIS_MAJOR, DrawAxisMajor},
    {IconId::AXIS_MINOR, DrawAxisMinor},
    {IconId::SECTOR, DrawSector},
    {IconId::SECTOR_ANGLE, DrawSectorAngle},
    {IconId::FUNCTION, DrawFunction},
};

} // namespace

bool PaintShapeGraphic(QPainter& painter, IconId id)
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
