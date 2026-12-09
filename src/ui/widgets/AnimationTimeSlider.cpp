#include "ui/widgets/AnimationTimeSlider.h"

#include "scene/AnimationDomain.h"

#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QStyle>
#include <QStyleOptionSlider>
#include <algorithm>
#include <utility>

namespace {
// 吸附半径：6 像素。换算成帧数后"靠近"就跳，够粘手又不至于抢走正常拖动。
constexpr qreal SNAP_PIXELS = 6.0;
} // namespace

AnimationTimeSlider::AnimationTimeSlider(QWidget* parent) : QSlider(Qt::Horizontal, parent)
{
    // 要接键盘就得能拿焦点：左右键按 1 秒步进是这版点检动画的主要手段。
    setFocusPolicy(Qt::StrongFocus);
}

void AnimationTimeSlider::SetMarkers(const QList<qreal>& times)
{
    QList<int> frames;
    frames.reserve(times.size());
    for (const qreal t : times) {
        frames.append(animation::FrameIndex(t));
    }
    std::sort(frames.begin(), frames.end());
    frames.erase(std::unique(frames.begin(), frames.end()), frames.end());
    if (frames == m_markerFrames) {
        return;
    }
    m_markerFrames = frames;
    update();
}

QRect AnimationTimeSlider::GrooveRect() const
{
    QStyleOptionSlider option;
    initStyleOption(&option);
    return style()->subControlRect(QStyle::CC_Slider, &option, QStyle::SC_SliderGroove, this);
}

int AnimationTimeSlider::FrameForPosition(int x) const
{
    const QRect groove = GrooveRect();
    QStyleOptionSlider option;
    initStyleOption(&option);
    const int handle = style()->pixelMetric(QStyle::PM_SliderLength, &option, this);
    const int span = groove.width() - handle;
    if (span <= 0) {
        return minimum();
    }
    return QStyle::sliderValueFromPosition(minimum(), maximum(), x - groove.x() - handle / 2, span, option.upsideDown);
}

int AnimationTimeSlider::SnapFrame(int frame) const
{
    if (m_markerFrames.isEmpty()) {
        return frame;
    }
    const QRect groove = GrooveRect();
    QStyleOptionSlider option;
    initStyleOption(&option);
    const int handle = style()->pixelMetric(QStyle::PM_SliderLength, &option, this);
    const int span = qMax(1, groove.width() - handle);
    const qreal framesPerPixel = static_cast<qreal>(maximum() - minimum()) / static_cast<qreal>(span);
    const int threshold = qMax(1, qRound(SNAP_PIXELS * framesPerPixel));
    int best = frame;
    int bestDistance = threshold + 1;
    for (const int marker : std::as_const(m_markerFrames)) {
        const int distance = qAbs(marker - frame);
        if (distance < bestDistance) {
            bestDistance = distance;
            best = marker;
        }
    }
    return bestDistance <= threshold ? best : frame;
}

void AnimationTimeSlider::paintEvent(QPaintEvent* event)
{
    QSlider::paintEvent(event);
    if (m_markerFrames.isEmpty() || maximum() <= minimum()) {
        return;
    }
    QPainter painter(this);
    const QRectF groove = GrooveRect();
    QColor tick = palette().color(QPalette::Highlight).darker(115);
    tick.setAlpha(200);
    // 刻度从轨心画到轨底再往下探 4px：手柄盖住轨心时下面那截仍然露得出来。
    const qreal top = groove.center().y() - 1.0;
    const qreal bottom = groove.bottom() + 4.0;
    for (const int marker : std::as_const(m_markerFrames)) {
        const qreal ratio = static_cast<qreal>(marker - minimum()) / static_cast<qreal>(maximum() - minimum());
        const qreal x = groove.left() + ratio * groove.width();
        painter.fillRect(QRectF(x - 0.5, top, 1.5, bottom - top), tick);
    }
}

void AnimationTimeSlider::mousePressEvent(QMouseEvent* event)
{
    if (event->button() != Qt::LeftButton || maximum() <= minimum()) {
        QSlider::mousePressEvent(event);
        return;
    }
    setSliderDown(true);
    setValue(SnapFrame(FrameForPosition(event->pos().x())));
    event->accept();
}

void AnimationTimeSlider::mouseMoveEvent(QMouseEvent* event)
{
    if (!isSliderDown()) {
        QSlider::mouseMoveEvent(event);
        return;
    }
    setValue(SnapFrame(FrameForPosition(event->pos().x())));
    event->accept();
}

void AnimationTimeSlider::mouseReleaseEvent(QMouseEvent* event)
{
    if (isSliderDown()) {
        setSliderDown(false);
        event->accept();
        return;
    }
    QSlider::mouseReleaseEvent(event);
}

void AnimationTimeSlider::keyPressEvent(QKeyEvent* event)
{
    // 左右键按 1 秒走，Shift+左右留给 1 帧：逐秒点检，需要贴帧时再收细。
    const int step = (event->modifiers() & Qt::ShiftModifier) ? 1 : animation::FRAMES_PER_SECOND;
    if (event->key() == Qt::Key_Left) {
        setValue(value() - step);
        event->accept();
        return;
    }
    if (event->key() == Qt::Key_Right) {
        setValue(value() + step);
        event->accept();
        return;
    }
    QSlider::keyPressEvent(event);
}
