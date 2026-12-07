#include "items/CanvasItem.h"
#include "items/lines/LineAbstractItem.h"
#include "items/polygon/PolygonItem.h"
#include "items/properties/StrokeAttributes.h"
#include "scene/CanvasScene.h"
#include "scene/Commands.h"
#include "scene/SceneConstants.h"

#include <QImage>
#include <QPainter>
#include <QPen>
#include <QPixmap>
#include <QUndoStack>
#include <QWidget>
#include <QtMath>

QRectF CanvasScene::CanvasRect() const
{
    return QRectF(m_canvasOrigin, m_canvasSize);
}

void CanvasScene::ApplyCanvasRect(const QRectF& rect)
{
    const QRectF normalized = rect.normalized();
    const QSizeF bounded(
        qBound(scene_constants::MIN_CANVAS_SIDE, normalized.width(), scene_constants::MAX_CANVAS_SIDE),
        qBound(scene_constants::MIN_CANVAS_SIDE, normalized.height(), scene_constants::MAX_CANVAS_SIDE));
    const QPointF origin(normalized.left(), normalized.top());
    if (qFuzzyCompare(bounded.width(), m_canvasSize.width()) &&
        qFuzzyCompare(bounded.height(), m_canvasSize.height()) && origin == m_canvasOrigin) {
        return;
    }
    m_canvasOrigin = origin;
    m_canvasSize = bounded;
    UpdateSceneExtent();
    update();
    emit canvasSizeChanged(m_canvasSize);
}

void CanvasScene::ApplyCanvasSize(const QSizeF& size)
{
    ApplyCanvasRect(QRectF(m_canvasOrigin, size));
}

void CanvasScene::SetCanvasSizeWithUndo(const QSizeF& size)
{
    SetCanvasRectWithUndo(QRectF(m_canvasOrigin, size));
}

void CanvasScene::SetCanvasRectWithUndo(const QRectF& rect)
{
    const QRectF before = CanvasRect();
    ApplyCanvasRect(rect);
    CommitCanvasRect(before);
}

void CanvasScene::CommitCanvasRect(const QRectF& before)
{
    const QRectF after = CanvasRect();
    if (before == after) {
        return;
    }
    if (m_undoStack) {
        m_undoStack->push(new CanvasSizeCommand(this, before, after, tr("Resize canvas")));
    }
}

void CanvasScene::SetCanvasBackground(const CanvasBackground& background)
{
    m_background = background;
    update();
    emit backgroundChanged();
}

void CanvasScene::ReplaceCanvasBackground(const CanvasBackground& background, const QString& text)
{
    if (background == m_background) {
        return;
    }

    if (m_undoStack) {
        m_undoStack->push(
            new BackgroundCommand(this, m_background, background, text.isEmpty() ? tr("Change background") : text));
    } else {
        SetCanvasBackground(background);
    }
}

void CanvasScene::SetShowGrid(bool enabled)
{
    if (m_showGrid == enabled) {
        return;
    }
    m_showGrid = enabled;
    update();
}

namespace {

// 导出包围框要覆盖“画出来的每一个像素”，而不是几何框：描线以路径为中心向外占半个线宽，
// 图形还要算上描边与圆角连接，文字按字形，线条两端箭头比线宽宽得多（头长 4 倍线宽）。
// 统一走 PaintedShape（各类图元自己知道画到哪），再补箭头这一块，避免逐类型手写外扩。
QRectF PaintBoundsOf(CanvasItem* item)
{
    QRectF rect = item->SceneContentRect();
    if (rect.isEmpty()) {
        return rect;
    }
    const QPainterPath painted = item->PaintedShape();
    if (!painted.isEmpty()) {
        rect = rect.united(item->sceneTransform().map(painted).boundingRect());
    }
    if (auto* line = dynamic_cast<LineAbstractItem*>(item)) {
        const QRectF arrowRect = line->ArrowSceneBounds();
        if (!arrowRect.isEmpty()) {
            rect = rect.united(arrowRect);
        }
    }
    // 多边形只把“有面积的填充层”报给 PaintedShape，描边是另画的斜接（Miter）描边：
    // 尖角外伸最多一个线宽，按线宽外扩兜住尖角，避免导出时尖角被削。
    if (auto* polygon = dynamic_cast<PolygonItem*>(item)) {
        const qreal width = qMax<qreal>(0.0, polygon->StrokeWidth());
        rect = rect.adjusted(-width, -width, width, width);
    }
    return rect;
}

} // namespace

QRectF CanvasScene::ContentRect() const
{
    QRectF rect;
    bool hasItem = false;
    const QList<CanvasItem*> items = CanvasItems();
    for (CanvasItem* item : items) {
        if (!item->isVisible()) {
            continue;
        }
        const QRectF itemRect = PaintBoundsOf(item);
        if (itemRect.isEmpty()) {
            continue;
        }
        if (!hasItem) {
            rect = itemRect;
            hasItem = true;
        } else {
            rect = rect.united(itemRect);
        }
    }
    return hasItem ? rect : QRectF();
}

QRectF CanvasScene::LayerContentRect(int layerId) const
{
    QRectF rect;
    bool hasItem = false;
    for (CanvasItem* item : CanvasItems()) {
        if (item->LayerId() != layerId || !item->isVisible()) {
            continue;
        }
        const QRectF itemRect = PaintBoundsOf(item);
        if (itemRect.isEmpty()) {
            continue;
        }
        rect = hasItem ? rect.united(itemRect) : itemRect;
        hasItem = true;
    }
    return hasItem ? rect : QRectF();
}

void CanvasScene::UpdateSceneExtentForItems(const QList<CanvasItem*>& items)
{
    // 拖动 / 微调松手时只要几件图元动了，没必要为一次 50ms 上下的全场景内容包围框
    // 重算买单（3200 件实测 52–54ms，松手那一下肉眼可见）。这里只按改动图元自身
    // 的外包判断：仍落在现有 sceneRect 内就不用重算，超出才按它扩出去。
    // sceneRect 只决定滚动范围与可平移边界，画布绘制本身不受它裁剪；
    // 因此宁可留一点余量，也不做逐件 PaintedShape 的精确外包。
    QRectF changed;
    bool hasChanged = false;
    for (CanvasItem* item : items) {
        if (!item || item->scene() != this) {
            continue;
        }
        const QRectF bounds = item->sceneBoundingRect();
        if (bounds.isEmpty()) {
            continue;
        }
        changed = hasChanged ? changed.united(bounds) : bounds;
        hasChanged = true;
    }
    if (!hasChanged) {
        return;
    }
    QRectF extent = sceneRect();
    if (extent.contains(changed)) {
        // 图元被挪回上一次全量范围之内：把之前为它撑开的那一圈收回去，滚动条不会一直留着。
        if (extent != m_fullExtent && m_fullExtent.isValid() && m_fullExtent.contains(changed)) {
            setSceneRect(m_fullExtent);
        }
        return;
    }
    extent = extent.united(CanvasRect());
    extent = extent.united(changed.adjusted(-400.0, -400.0, 400.0, 400.0));
    setSceneRect(extent);
}

void CanvasScene::UpdateSceneExtent()
{
    QRectF extent = CanvasRect();
    const QRectF content = ContentRect();
    if (!content.isEmpty()) {
        extent = extent.united(content);
    }
    extent = extent.adjusted(-400.0, -400.0, 400.0, 400.0);
    m_fullExtent = extent;
    if (sceneRect() != extent) {
        setSceneRect(extent);
    }
}

QImage CanvasScene::RenderImage(const QRectF& area, qreal scale)
{
    if (area.isEmpty() || scale <= 0.0) {
        return QImage();
    }

    QSizeF pixelSize(area.width() * scale, area.height() * scale);
    constexpr qreal MAX_SIDE = 12000.0;
    if (pixelSize.width() > MAX_SIDE || pixelSize.height() > MAX_SIDE) {
        const qreal factor = qMin(MAX_SIDE / pixelSize.width(), MAX_SIDE / pixelSize.height());
        pixelSize *= factor;
    }

    const QSize finalSize(qMax(1, qCeil(pixelSize.width())), qMax(1, qCeil(pixelSize.height())));
    QImage image(finalSize, QImage::Format_ARGB32_Premultiplied);
    image.fill(Qt::transparent);

    QPainter painter(&image);
    painter.setRenderHints(QPainter::Antialiasing | QPainter::TextAntialiasing | QPainter::SmoothPixmapTransform);

    m_exporting = true;
    render(&painter, QRectF(0.0, 0.0, finalSize.width(), finalSize.height()), area, Qt::IgnoreAspectRatio);
    m_exporting = false;

    painter.end();
    return image;
}

QImage CanvasScene::RenderLayerImage(const QRectF& area, qreal scale, int layerId)
{
    if (!HasLayer(layerId)) {
        return QImage();
    }

    const QList<CanvasItem*> items = CanvasItems();
    QList<bool> previousVisibility;
    previousVisibility.reserve(items.size());
    for (CanvasItem* item : items) {
        previousVisibility.append(item->isVisible());
        item->setVisible(item->LayerId() == layerId && IsLayerVisible(layerId));
    }

    QImage image = RenderImage(area, scale);

    for (int i = 0; i < items.size() && i < previousVisibility.size(); ++i) {
        items.at(i)->setVisible(previousVisibility.at(i));
    }
    return image;
}

void CanvasScene::RenderVector(QPainter* painter, const QRectF& area, const QRectF& target, int layerId)
{
    if (!painter || area.isEmpty() || target.isEmpty()) {
        return;
    }

    // 逐图层导出：只留目标图层的图元可见，画完立刻还原，和位图逐层导出的口径一致。
    const QList<CanvasItem*> items = CanvasItems();
    QList<bool> previousVisibility;
    if (layerId >= 0) {
        previousVisibility.reserve(items.size());
        for (CanvasItem* item : items) {
            previousVisibility.append(item->isVisible());
            item->setVisible(item->LayerId() == layerId && IsLayerVisible(layerId));
        }
    }

    painter->save();
    painter->setRenderHints(QPainter::Antialiasing | QPainter::TextAntialiasing | QPainter::SmoothPixmapTransform);
    m_exporting = true;
    render(painter, target, area, Qt::IgnoreAspectRatio);
    m_exporting = false;
    painter->restore();

    if (layerId >= 0) {
        for (int i = 0; i < items.size() && i < previousVisibility.size(); ++i) {
            items.at(i)->setVisible(previousVisibility.at(i));
        }
    }
}

void CanvasScene::drawBackground(QPainter* painter, const QRectF& rect)
{
    const QRectF canvas = CanvasRect();
    const QRectF area = rect.intersected(canvas);
    if (area.isEmpty()) {
        return;
    }

    painter->save();
    painter->setClipRect(rect);
    DrawCanvasBackground(painter, area, !m_exporting && m_showGrid);
    painter->restore();

    if (!m_exporting) {
        QPen borderPen(QColor(15, 23, 42, 55));
        borderPen.setCosmetic(true);
        borderPen.setWidthF(1.0);
        painter->setPen(borderPen);
        painter->setBrush(Qt::NoBrush);
        painter->drawRect(canvas.adjusted(0.5, 0.5, -0.5, -0.5));
    }
}

void CanvasScene::DrawCanvasBackground(QPainter* painter, const QRectF& area, bool includeGrid) const
{
    const QRectF canvas = CanvasRect();

    // 默认背景层为无色（None）：不铺任何底色，画布区域保持纯透明；
    // 背景层隐藏时同样不绘制底，仅在设置了纯色或背景图时才覆盖画布。
    if (IsLayerVisible(BackgroundLayerId)) {
        switch (m_background.type) {
        case BackgroundType::NONE:
            break;
        case BackgroundType::COLOR:
            painter->fillRect(canvas, m_background.color);
            break;
        case BackgroundType::IMAGE: {
            const QPixmap& pixmap = m_background.image;
            if (pixmap.isNull()) {
                break;
            }
            if (m_background.mode == BackgroundMode::STRETCH) {
                painter->drawPixmap(canvas, pixmap, QRectF(pixmap.rect()));
            } else if (m_background.mode == BackgroundMode::TILE) {
                painter->drawTiledPixmap(canvas, pixmap);
            } else {
                const qreal factor = qMin(canvas.width() / pixmap.width(), canvas.height() / pixmap.height());
                QSizeF size(pixmap.width() * factor, pixmap.height() * factor);
                QRectF target(QPointF(0.0, 0.0), size);
                target.moveCenter(canvas.center());
                painter->drawPixmap(target, pixmap, QRectF(pixmap.rect()));
            }
            break;
        }
        }
    }

    // 透明背景：仅在屏幕视图上用白 / 浅灰棋盘格标识透明区域；离屏渲染与导出图保持纯透明，不画棋盘。
    const bool onScreen = dynamic_cast<const QWidget*>(painter->device()) != nullptr;
    if (onScreen && !m_exporting && IsLayerVisible(BackgroundLayerId) && m_background.type == BackgroundType::NONE) {
        DrawCheckerboard(painter, canvas);
    }

    // 有色背景或背景图时，棋盘格被遮住，改用 32px 备用参考网格（棋盘格半格，主网格 160px），
    // 不依赖用户是否手动打开辅助网格，保证任何背景都有统一的 1 格 = 32px 参照。
    const bool backgroundGrid = m_background.type != BackgroundType::NONE && IsLayerVisible(BackgroundLayerId);
    if (!includeGrid && !backgroundGrid) {
        return;
    }

    const qreal zoom = painter->worldTransform().m11();
    if (zoom < 0.18) {
        return;
    }
    const bool drawMinor = zoom >= 0.32;
    // 网格步长是棋盘格的一半：1 格 32px（棋盘格 64px），每 5 格一条主网格线（160px）。
    constexpr qreal STEP = 32.0;

    QPen minorPen(QColor(15, 23, 42, 13));
    minorPen.setCosmetic(true);
    minorPen.setWidthF(1.0);
    QPen majorPen(QColor(15, 23, 42, 30));
    majorPen.setCosmetic(true);
    majorPen.setWidthF(1.0);

    painter->save();
    painter->setClipRect(area);
    const int columns = qCeil(canvas.width() / STEP);
    for (int i = 0; i <= columns; ++i) {
        const bool major = (i % 5) == 0;
        if (!major && !drawMinor) {
            continue;
        }
        const qreal x = canvas.left() + i * STEP;
        painter->setPen(major ? majorPen : minorPen);
        painter->drawLine(QPointF(x, canvas.top()), QPointF(x, canvas.bottom()));
    }
    const int rows = qCeil(canvas.height() / STEP);
    for (int i = 0; i <= rows; ++i) {
        const bool major = (i % 5) == 0;
        if (!major && !drawMinor) {
            continue;
        }
        const qreal y = canvas.top() + i * STEP;
        painter->setPen(major ? majorPen : minorPen);
        painter->drawLine(QPointF(canvas.left(), y), QPointF(canvas.right(), y));
    }
    painter->restore();
}

void CanvasScene::DrawCheckerboard(QPainter* painter, const QRectF& canvas) const
{
    const qreal zoom = painter->worldTransform().m11();
    if (zoom < 0.18) {
        return;
    }

    // 棋盘格是长度单位基准：每格固定 64 逻辑像素（需求 16：由 32 扩大一倍），从画布左上角铺起，
    // 不再随画布尺寸等分；画布宽高不是 64 倍数时，右 / 下边缘保留残格。
    constexpr qreal TILE_SIZE = 64.0;
    const int columnsCount = qMax(1, qCeil(canvas.width() / TILE_SIZE));
    const int rowsCount = qMax(1, qCeil(canvas.height() / TILE_SIZE));
    const qreal tileWidth = TILE_SIZE;
    const qreal tileHeight = TILE_SIZE;
    const QColor white(255, 255, 255);
    const QColor lightGray(229, 231, 235);

    painter->save();
    painter->setClipRect(canvas);
    for (int row = 0; row < rowsCount; ++row) {
        for (int col = 0; col < columnsCount; ++col) {
            const QRectF tileRect(canvas.left() + col * tileWidth, canvas.top() + row * tileHeight, tileWidth,
                                  tileHeight);
            painter->fillRect(tileRect, ((row + col) % 2 == 0) ? white : lightGray);
        }
    }
    painter->restore();
}
