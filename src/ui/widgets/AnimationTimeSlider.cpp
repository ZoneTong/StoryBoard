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
// 量程：默认 10 秒，临近末尾续 5 秒，封顶 60 秒（由动画域统一钳制）。
constexpr int DEFAULT_SPAN_SECONDS = 10;
constexpr int SPAN_STEP_SECONDS = 5;
// "临近末尾"取 1 秒：够早，手指还没顶到头量程就长了，拖动不会被打断。
constexpr int GROW_THRESHOLD_SECONDS = 1;
} // namespace

AnimationTimeSlider::AnimationTimeSlider(QWidget* parent) : QSlider(Qt::Horizontal, parent)
{
    // 要接键盘就得能拿焦点：左右键按 1 秒步进是这版点检动画的主要手段。
    setFocusPolicy(Qt::StrongFocus);
    // 长度从 10 秒起，用到末尾再自己续，避免一上来就摆一条 60 秒的空轨。
    setRange(0, DEFAULT_SPAN_SECONDS * animation::FRAMES_PER_SECOND);
}

void AnimationTimeSlider::EnsureSpanFor(int frame)
{
    const int threshold = GROW_THRESHOLD_SECONDS * animation::FRAMES_PER_SECOND;
    if (frame < maximum() - threshold) {
        return;
    }
    // 按 5 秒步长补齐，直到容得下目标帧：一次调用就要够得着，否则程序性 setValue 会被钳在旧末尾。
    int grown = maximum();
    while (frame >= grown - threshold && grown < animation::MAX_FRAME_INDEX) {
        grown = qMin(grown + SPAN_STEP_SECONDS * animation::FRAMES_PER_SECOND, animation::MAX_FRAME_INDEX);
    }
    if (grown != maximum()) {
        setMaximum(grown);
        // 量程一变，刻度按新比例画、手柄也要按新比例重排：只改 maximum 时
        // sliderPosition 还停在旧像素上，拖动途中手柄与刻度会错位。
        setSliderPosition(value());
        update();
    }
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
    const int frame = SnapFrame(FrameForPosition(event->pos().x()));
    EnsureSpanFor(frame);
    setValue(frame);
    event->accept();
}

void AnimationTimeSlider::mouseMoveEvent(QMouseEvent* event)
{
    if (!isSliderDown()) {
        QSlider::mouseMoveEvent(event);
        return;
    }
    const int frame = SnapFrame(FrameForPosition(event->pos().x()));
    EnsureSpanFor(frame);
    setValue(frame);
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
        // 向右走出当前量程时先把轨续长，否则最后一步会被钳在旧末尾。
        const int next = value() + step;
        EnsureSpanFor(next);
        setValue(next);
        event->accept();
        return;
    }
    QSlider::keyPressEvent(event);
}
