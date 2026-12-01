#include "items/geometry/StrokeGeometry.h"

#include <QPainter>
#include <QPainterPathStroker>
#include <QTransform>
#include <QtMath>

namespace StrokeGeometry {

namespace {

QTransform ContentScale(const QSizeF& baseSize, const QSizeF& contentSize)
{
    QTransform transform;
    transform.scale(contentSize.width() / baseSize.width(), contentSize.height() / baseSize.height());
    return transform;
}

} // namespace

QPainterPath Outline(const QPainterPath& path, const QSizeF& baseSize, const QSizeF& contentSize)
{
    if (baseSize.isEmpty() || path.isEmpty()) {
        return QPainterPath();
    }

    return ContentScale(baseSize, contentSize).map(path);
}

QPainterPath Painted(const QPainterPath& path, const QSizeF& baseSize, const QSizeF& contentSize, qreal penWidth)
{
    if (path.isEmpty() || baseSize.isEmpty()) {
        return QPainterPath();
    }

    // 先在基坐标按真实笔宽描边、再整体映射到内容坐标：仿射变换与闵可夫斯基和可交换，
    // 所以这样得到的带宽与画笔画出来的各向异性笔迹严格重合。原来是把已经缩放好的
    // 中心线按“平均缩放 × 笔宽”再描一遍，非等比缩放下横向带偏宽、纵向带偏窄，
    // 遮挡掩膜与可见笔画错位（下层图元在笔画边上露白 / 被多裁）。
    QPainterPathStroker stroker;
    stroker.setWidth(qMax<qreal>(1.0, penWidth));
    stroker.setCapStyle(Qt::RoundCap);
    stroker.setJoinStyle(Qt::RoundJoin);
    return ContentScale(baseSize, contentSize).map(stroker.createStroke(path));
}

QPainterPath HitScaled(const QPainterPath& path, const QSizeF& baseSize, const QSizeF& contentSize, qreal penWidth,
                       qreal viewScale)
{
    if (baseSize.isEmpty()) {
        return QPainterPath();
    }

    const QTransform transform = ContentScale(baseSize, contentSize);
    const QPainterPath scaled = transform.map(path);

    // 笔迹带宽与 Painted 同一口径（基坐标按真实笔宽描边后映射），非等比缩放时命中区
    // 与笔画重合；容差按屏幕像素给，留在内容坐标里保持各向同性，让细线也点得到。
    QPainterPathStroker stroker;
    stroker.setWidth(qMax<qreal>(2.0, penWidth));
    // 圆头收尾与 Render 的笔一致：平头时端面正好穿过端点，端点本身是边界点，
    // 端点手柄会时灵时不灵。
    stroker.setCapStyle(Qt::RoundCap);
    stroker.setJoinStyle(Qt::RoundJoin);
    QPainterPath result = transform.map(stroker.createStroke(path));

    // 容差带用 united 合并：addPath 是子路径叠加，重叠处按填充规则会互相挖洞，
    // 端点一类落在重叠区的点就会“看得见、点不到”。
    const qreal tolerance = qMin<qreal>(4.0 / qMax<qreal>(0.001, viewScale), 16.0);
    if (tolerance > 0.0) {
        QPainterPathStroker loose;
        loose.setWidth(tolerance);
        loose.setCapStyle(Qt::RoundCap);
        loose.setJoinStyle(Qt::RoundJoin);
        result = result.united(loose.createStroke(scaled));
    }
    return result;
}

void Render(QPainter* painter, const QPainterPath& path, const QSizeF& baseSize, const QSizeF& contentSize,
            const QColor& color, qreal penWidth, Qt::PenStyle style)
{
    if (baseSize.isEmpty() || path.isEmpty()) {
        return;
    }

    const qreal scaleX = contentSize.width() / baseSize.width();
    const qreal scaleY = contentSize.height() / baseSize.height();

    painter->save();
    painter->scale(scaleX, scaleY);
    QPen pen(color);
    pen.setWidthF(penWidth);
    pen.setStyle(style);
    pen.setCapStyle(Qt::RoundCap);
    pen.setJoinStyle(Qt::RoundJoin);
    painter->setPen(pen);
    painter->setBrush(Qt::NoBrush);
    painter->drawPath(path);
    painter->restore();
}

} // namespace StrokeGeometry
