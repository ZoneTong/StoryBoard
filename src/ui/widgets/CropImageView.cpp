#include "ui/widgets/CropImageView.h"

#include <QColor>
#include <QList>
#include <QMouseEvent>
#include <QPainter>
#include <QtMath>

namespace {

// 裁剪框最小 8 像素：再小就等于误点，不让用户把图片裁成看不见的一条。
constexpr int MIN_CROP_SIDE = 8;
// 把手判定半径（控件像素），比把手本身大一圈，方便抓取。
constexpr int HANDLE_HIT_RADIUS = 9;
constexpr int HANDLE_SIZE = 8;
constexpr int VIEW_MARGIN = 16;

} // namespace

CropImageView::CropImageView(QWidget* parent) : QWidget(parent)
{
    setMinimumSize(520, 360);
    setMouseTracking(true);
    setCursor(Qt::CrossCursor);
}

void CropImageView::SetImage(const QImage& image)
{
    m_image = image;
    m_crop = image.isNull() ? QRect() : QRect(QPoint(0, 0), image.size());
    update();
}

void CropImageView::SetChangeHandler(const std::function<void()>& handler)
{
    m_onChanged = handler;
}

QRect CropImageView::CropRect() const
{
    return m_crop;
}

void CropImageView::SetCropRect(const QRect& rect)
{
    m_crop = ClampCrop(rect);
    update();
}

QRect CropImageView::DisplayRect() const
{
    if (m_image.isNull()) {
        return QRect();
    }
    const QRect area = rect().adjusted(VIEW_MARGIN, VIEW_MARGIN, -VIEW_MARGIN, -VIEW_MARGIN);
    if (area.isEmpty()) {
        return QRect();
    }
    const qreal scale =
        qMin(static_cast<qreal>(area.width()) / m_image.width(), static_cast<qreal>(area.height()) / m_image.height());
    const QSize size(qMax(1, qRound(m_image.width() * scale)), qMax(1, qRound(m_image.height() * scale)));
    QRect display(QPoint(0, 0), size);
    display.moveCenter(area.center());
    return display;
}

QRect CropImageView::MapToWidget(const QRect& pixelRect) const
{
    const QRect display = DisplayRect();
    if (display.isEmpty() || m_image.isNull()) {
        return QRect();
    }
    const qreal scale = static_cast<qreal>(display.width()) / m_image.width();
    return QRect(display.left() + qRound(pixelRect.left() * scale), display.top() + qRound(pixelRect.top() * scale),
                 qMax(1, qRound(pixelRect.width() * scale)), qMax(1, qRound(pixelRect.height() * scale)));
}

void CropImageView::paintEvent(QPaintEvent*)
{
    QPainter painter(this);
    painter.fillRect(rect(), QColor(30, 34, 40));
    const QRect display = DisplayRect();
    if (display.isEmpty()) {
        return;
    }
    painter.setRenderHint(QPainter::SmoothPixmapTransform);
    painter.drawImage(display, m_image);

    const QRect crop = MapToWidget(m_crop);
    // 框外压暗，一眼能看出要丢掉哪部分。
    const QColor dim(12, 14, 18, 130);
    painter.fillRect(QRect(display.left(), display.top(), display.width(), crop.top() - display.top()), dim);
    painter.fillRect(QRect(display.left(), crop.bottom() + 1, display.width(), display.bottom() - crop.bottom()), dim);
    painter.fillRect(QRect(display.left(), crop.top(), crop.left() - display.left(), crop.height()), dim);
    painter.fillRect(QRect(crop.right() + 1, crop.top(), display.right() - crop.right(), crop.height()), dim);

    painter.setRenderHint(QPainter::Antialiasing, false);
    painter.setPen(QPen(QColor(255, 255, 255), 1));
    painter.drawRect(crop);
    // 三分线只做参考，不参与裁剪计算。
    painter.setPen(QPen(QColor(255, 255, 255, 70), 1, Qt::DashLine));
    for (int i = 1; i <= 2; ++i) {
        const int x = crop.left() + crop.width() * i / 3;
        const int y = crop.top() + crop.height() * i / 3;
        painter.drawLine(x, crop.top(), x, crop.bottom());
        painter.drawLine(crop.left(), y, crop.right(), y);
    }
    // 四角大把手 + 四边中点小把手：边中点也能拖，只是不如角上显眼。
    const int edgeHandle = HANDLE_SIZE - 2;
    const QList<QRect> handles{
        QRect(crop.left(), crop.top(), HANDLE_SIZE, HANDLE_SIZE),
        QRect(crop.right() - HANDLE_SIZE + 1, crop.top(), HANDLE_SIZE, HANDLE_SIZE),
        QRect(crop.left(), crop.bottom() - HANDLE_SIZE + 1, HANDLE_SIZE, HANDLE_SIZE),
        QRect(crop.right() - HANDLE_SIZE + 1, crop.bottom() - HANDLE_SIZE + 1, HANDLE_SIZE, HANDLE_SIZE),
        QRect(crop.center().x() - edgeHandle / 2, crop.top(), edgeHandle, edgeHandle),
        QRect(crop.center().x() - edgeHandle / 2, crop.bottom() - edgeHandle + 1, edgeHandle, edgeHandle),
        QRect(crop.left(), crop.center().y() - edgeHandle / 2, edgeHandle, edgeHandle),
        QRect(crop.right() - edgeHandle + 1, crop.center().y() - edgeHandle / 2, edgeHandle, edgeHandle)};
    for (const QRect& handle : handles) {
        painter.fillRect(handle, Qt::white);
    }
}

void CropImageView::mousePressEvent(QMouseEvent* event)
{
    if (event->button() != Qt::LeftButton || DisplayRect().isEmpty()) {
        return;
    }
    m_activeHandle = HitTest(event->pos());
    m_cropAtPress = m_crop;
    m_anchorPixel = ToPixel(event->pos());
    if (m_activeHandle == Handle::NONE) {
        // 在框外按下就当场起一个新框，和大多数截图工具的手感一致。
        m_activeHandle = Handle::NEW;
        m_crop = QRect(m_anchorPixel, QSize(1, 1));
        Notify();
    }
    update();
}

void CropImageView::mouseMoveEvent(QMouseEvent* event)
{
    if (DisplayRect().isEmpty()) {
        return;
    }
    if (m_activeHandle == Handle::NONE) {
        UpdateCursor(HitTest(event->pos()));
        return;
    }
    ApplyDrag(ToPixel(event->pos()));
    update();
    Notify();
}

void CropImageView::mouseReleaseEvent(QMouseEvent* event)
{
    if (event->button() != Qt::LeftButton) {
        return;
    }
    ApplyDrag(ToPixel(event->pos()));
    m_activeHandle = Handle::NONE;
    update();
    Notify();
}

void CropImageView::Notify()
{
    if (m_onChanged) {
        m_onChanged();
    }
}

QPoint CropImageView::ToPixel(const QPoint& widgetPoint) const
{
    const QRect display = DisplayRect();
    if (display.isEmpty()) {
        return QPoint();
    }
    const qreal scale = static_cast<qreal>(m_image.width()) / display.width();
    const QPoint pixel(qRound((widgetPoint.x() - display.left()) * scale),
                       qRound((widgetPoint.y() - display.top()) * scale));
    return QPoint(qBound(0, pixel.x(), m_image.width()), qBound(0, pixel.y(), m_image.height()));
}

CropImageView::Handle CropImageView::HitTest(const QPoint& pos) const
{
    const QRect crop = MapToWidget(m_crop);
    const QPoint corners[4] = {crop.topLeft(), crop.topRight(), crop.bottomLeft(), crop.bottomRight()};
    const Handle cornerHandles[4] = {Handle::TOP_LEFT, Handle::TOP_RIGHT, Handle::BOTTOM_LEFT, Handle::BOTTOM_RIGHT};
    for (int i = 0; i < 4; ++i) {
        if ((pos - corners[i]).manhattanLength() <= HANDLE_HIT_RADIUS * 2) {
            return cornerHandles[i];
        }
    }
    const QPoint edges[4] = {QPoint(crop.center().x(), crop.top()), QPoint(crop.center().x(), crop.bottom()),
                             QPoint(crop.left(), crop.center().y()), QPoint(crop.right(), crop.center().y())};
    const Handle edgeHandles[4] = {Handle::TOP, Handle::BOTTOM, Handle::LEFT, Handle::RIGHT};
    for (int i = 0; i < 4; ++i) {
        if ((pos - edges[i]).manhattanLength() <= HANDLE_HIT_RADIUS * 2) {
            return edgeHandles[i];
        }
    }
    return crop.contains(pos) ? Handle::MOVE : Handle::NONE;
}

void CropImageView::UpdateCursor(Handle handle)
{
    switch (handle) {
    case Handle::TOP_LEFT:
    case Handle::BOTTOM_RIGHT:
        setCursor(Qt::SizeFDiagCursor);
        break;
    case Handle::TOP_RIGHT:
    case Handle::BOTTOM_LEFT:
        setCursor(Qt::SizeBDiagCursor);
        break;
    case Handle::LEFT:
    case Handle::RIGHT:
        setCursor(Qt::SizeHorCursor);
        break;
    case Handle::TOP:
    case Handle::BOTTOM:
        setCursor(Qt::SizeVerCursor);
        break;
    case Handle::MOVE:
        setCursor(Qt::SizeAllCursor);
        break;
    default:
        setCursor(Qt::CrossCursor);
        break;
    }
}

void CropImageView::ApplyDrag(const QPoint& pixel)
{
    if (m_activeHandle == Handle::MOVE) {
        const QPoint offset = pixel - m_anchorPixel;
        QRect moved = m_cropAtPress.translated(offset);
        // 整块平移撞到图片边界就停住，不改变裁剪尺寸。
        if (moved.left() < 0) {
            moved.moveLeft(0);
        }
        if (moved.top() < 0) {
            moved.moveTop(0);
        }
        if (moved.right() >= m_image.width()) {
            moved.moveRight(m_image.width() - 1);
        }
        if (moved.bottom() >= m_image.height()) {
            moved.moveBottom(m_image.height() - 1);
        }
        m_crop = ClampCrop(moved);
        return;
    }
    if (m_activeHandle == Handle::NEW) {
        m_crop = ClampCrop(QRect(m_anchorPixel, pixel).normalized());
        return;
    }
    QRect changed = m_cropAtPress;
    if (m_activeHandle == Handle::LEFT || m_activeHandle == Handle::TOP_LEFT || m_activeHandle == Handle::BOTTOM_LEFT) {
        changed.setLeft(qMin(pixel.x(), changed.right() - MIN_CROP_SIDE + 1));
    }
    if (m_activeHandle == Handle::RIGHT || m_activeHandle == Handle::TOP_RIGHT ||
        m_activeHandle == Handle::BOTTOM_RIGHT) {
        changed.setRight(qMax(pixel.x(), changed.left() + MIN_CROP_SIDE - 1));
    }
    if (m_activeHandle == Handle::TOP || m_activeHandle == Handle::TOP_LEFT || m_activeHandle == Handle::TOP_RIGHT) {
        changed.setTop(qMin(pixel.y(), changed.bottom() - MIN_CROP_SIDE + 1));
    }
    if (m_activeHandle == Handle::BOTTOM || m_activeHandle == Handle::BOTTOM_LEFT ||
        m_activeHandle == Handle::BOTTOM_RIGHT) {
        changed.setBottom(qMax(pixel.y(), changed.top() + MIN_CROP_SIDE - 1));
    }
    m_crop = ClampCrop(changed);
}

QRect CropImageView::ClampCrop(const QRect& candidate) const
{
    if (m_image.isNull()) {
        return QRect();
    }
    QRect result = candidate.normalized();
    result.setRight(qBound(0, result.right(), m_image.width() - 1));
    result.setLeft(qBound(0, result.left(), m_image.width() - 1));
    result.setBottom(qBound(0, result.bottom(), m_image.height() - 1));
    result.setTop(qBound(0, result.top(), m_image.height() - 1));
    if (result.width() < MIN_CROP_SIDE) {
        result.setWidth(qMin(MIN_CROP_SIDE, m_image.width()));
    }
    if (result.height() < MIN_CROP_SIDE) {
        result.setHeight(qMin(MIN_CROP_SIDE, m_image.height()));
    }
    if (result.right() >= m_image.width()) {
        result.moveRight(m_image.width() - 1);
    }
    if (result.bottom() >= m_image.height()) {
        result.moveBottom(m_image.height() - 1);
    }
    return result;
}
