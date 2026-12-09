#include "scene/AnimationDomain.h"

#include "items/CanvasItem.h"

#include <QJsonArray>
#include <algorithm>
#include <cmath>

namespace animation {
namespace {

// 落盘统一 6 位小数：60s 满量程下往返误差 < 0.0002 帧。
qreal RoundForFile(qreal value)
{
    return std::round(value * 1000000.0) / 1000000.0;
}

QString PropKey(Prop prop)
{
    switch (prop) {
    case Prop::POS:
        return QStringLiteral("pos");
    case Prop::ROTATION:
        return QStringLiteral("rotation");
    case Prop::OPACITY:
        return QStringLiteral("opacity");
    }
    return QString();
}

QString EasingKey(Easing easing)
{
    return easing == Easing::SMOOTH ? QStringLiteral("smooth") : QStringLiteral("linear");
}

Easing EasingFromKey(const QString& key)
{
    return key == QStringLiteral("smooth") ? Easing::SMOOTH : Easing::LINEAR;
}

qreal SegmentProgress(qreal t, qreal from, qreal to, Easing easing)
{
    if (to <= from) {
        return 1.0;
    }
    const qreal progress = (t - from) / (to - from);
    return Ease(qBound(0.0, progress, 1.0), easing);
}

// 轨道必须按 t 升序且一个帧号只留一帧。读入后统一整理，后续求值不再防御。
template <typename Frame> void NormalizeFrames(QList<Frame>& frames)
{
    std::stable_sort(frames.begin(), frames.end(),
                     [](const Frame& a, const Frame& b) { return FrameIndex(a.t) < FrameIndex(b.t); });
    QList<Frame> deduped;
    deduped.reserve(frames.size());
    for (const Frame& frame : std::as_const(frames)) {
        if (!deduped.isEmpty() && FrameIndex(deduped.last().t) == FrameIndex(frame.t)) {
            deduped.last() = frame;
        } else {
            deduped.append(frame);
        }
    }
    frames = deduped;
}

template <typename Frame> int IndexOfFrame(const QList<Frame>& frames, qreal t)
{
    const int index = FrameIndex(t);
    for (int i = 0; i < frames.size(); ++i) {
        if (FrameIndex(frames.at(i).t) == index) {
            return i;
        }
    }
    return -1;
}

template <typename Frame> int InsertPosition(const QList<Frame>& frames, qreal t)
{
    const int index = FrameIndex(t);
    for (int i = 0; i < frames.size(); ++i) {
        if (FrameIndex(frames.at(i).t) > index) {
            return i;
        }
    }
    return frames.size();
}

template <typename Frame, typename Value, typename GetValue>
Value EvalFrames(const QList<Frame>& frames, qreal t, GetValue getValue, const Value& fallback)
{
    if (frames.isEmpty()) {
        return fallback;
    }
    if (t <= frames.first().t) {
        return getValue(frames.first());
    }
    if (t >= frames.last().t) {
        return getValue(frames.last());
    }
    for (int i = 1; i < frames.size(); ++i) {
        const Frame& next = frames.at(i);
        if (t <= next.t) {
            const Frame& prev = frames.at(i - 1);
            const qreal eased = SegmentProgress(t, prev.t, next.t, next.easing);
            return getValue(prev) + (getValue(next) - getValue(prev)) * eased;
        }
    }
    return getValue(frames.last());
}

} // namespace

void Clip::Clear()
{
    pos.clear();
    rotation.clear();
    opacity.clear();
}

bool Clip::HasTrack(Prop prop) const
{
    switch (prop) {
    case Prop::POS:
        return !pos.isEmpty();
    case Prop::ROTATION:
        return !rotation.isEmpty();
    case Prop::OPACITY:
        return !opacity.isEmpty();
    }
    return false;
}

int Clip::FrameCount(Prop prop) const
{
    switch (prop) {
    case Prop::POS:
        return pos.size();
    case Prop::ROTATION:
        return rotation.size();
    case Prop::OPACITY:
        return opacity.size();
    }
    return 0;
}

qreal Clip::EndTime() const
{
    qreal end = 0.0;
    if (!pos.isEmpty()) {
        end = qMax(end, pos.last().t);
    }
    if (!rotation.isEmpty()) {
        end = qMax(end, rotation.last().t);
    }
    if (!opacity.isEmpty()) {
        end = qMax(end, opacity.last().t);
    }
    return end;
}

int FrameIndex(qreal t)
{
    return qRound(t * FRAMES_PER_SECOND);
}

qreal FrameTime(int index)
{
    return static_cast<qreal>(index) / FRAMES_PER_SECOND;
}

qreal SnapTime(qreal t)
{
    return FrameTime(FrameIndex(t));
}

qreal Ease(qreal progress, Easing easing)
{
    if (easing == Easing::SMOOTH) {
        return progress * progress * (3.0 - 2.0 * progress);
    }
    return progress;
}

qreal EvalNum(const QList<NumFrame>& frames, qreal t)
{
    return EvalFrames<NumFrame, qreal>(frames, t, [](const NumFrame& frame) { return frame.v; }, 0.0);
}

QPointF EvalPos(const QList<PosFrame>& frames, qreal t)
{
    const QPointF fallback;
    return EvalFrames<PosFrame, QPointF>(frames, t, [](const PosFrame& frame) { return frame.v; }, fallback);
}

bool SetFrame(QList<NumFrame>& frames, qreal t, qreal value, Easing easing)
{
    const qreal snapped = SnapTime(t);
    const int index = IndexOfFrame(frames, snapped);
    if (index >= 0) {
        NumFrame& frame = frames[index];
        if (frame.easing == easing && qFuzzyCompare(frame.v + 1.0, value + 1.0)) {
            return false;
        }
        frame.v = value;
        frame.easing = easing;
        frame.t = snapped;
        return true;
    }
    frames.insert(InsertPosition(frames, snapped), NumFrame{snapped, value, easing});
    return true;
}

bool SetFrame(QList<PosFrame>& frames, qreal t, const QPointF& value, Easing easing)
{
    const qreal snapped = SnapTime(t);
    const int index = IndexOfFrame(frames, snapped);
    if (index >= 0) {
        PosFrame& frame = frames[index];
        if (frame.easing == easing && qFuzzyCompare(frame.v.x() + 1.0, value.x() + 1.0) &&
            qFuzzyCompare(frame.v.y() + 1.0, value.y() + 1.0)) {
            return false;
        }
        frame.v = value;
        frame.easing = easing;
        frame.t = snapped;
        return true;
    }
    frames.insert(InsertPosition(frames, snapped), PosFrame{snapped, value, easing});
    return true;
}

bool RemoveFrame(QList<NumFrame>& frames, qreal t)
{
    const int index = IndexOfFrame(frames, t);
    if (index < 0) {
        return false;
    }
    frames.removeAt(index);
    return true;
}

bool RemoveFrame(QList<PosFrame>& frames, qreal t)
{
    const int index = IndexOfFrame(frames, t);
    if (index < 0) {
        return false;
    }
    frames.removeAt(index);
    return true;
}

QJsonObject ToJson(const Clip& clip)
{
    QJsonArray tracks;

    if (!clip.pos.isEmpty()) {
        QJsonArray frames;
        for (const PosFrame& frame : clip.pos) {
            QJsonObject entry;
            entry.insert(QStringLiteral("t"), RoundForFile(frame.t));
            entry.insert(QStringLiteral("v"), QJsonArray{frame.v.x(), frame.v.y()});
            entry.insert(QStringLiteral("easing"), EasingKey(frame.easing));
            frames.append(entry);
        }
        tracks.append(QJsonObject{{QStringLiteral("prop"), PropKey(Prop::POS)}, {QStringLiteral("frames"), frames}});
    }
    if (!clip.rotation.isEmpty()) {
        QJsonArray frames;
        for (const NumFrame& frame : clip.rotation) {
            QJsonObject entry;
            entry.insert(QStringLiteral("t"), RoundForFile(frame.t));
            entry.insert(QStringLiteral("v"), frame.v);
            entry.insert(QStringLiteral("easing"), EasingKey(frame.easing));
            frames.append(entry);
        }
        tracks.append(
            QJsonObject{{QStringLiteral("prop"), PropKey(Prop::ROTATION)}, {QStringLiteral("frames"), frames}});
    }
    if (!clip.opacity.isEmpty()) {
        QJsonArray frames;
        for (const NumFrame& frame : clip.opacity) {
            QJsonObject entry;
            entry.insert(QStringLiteral("t"), RoundForFile(frame.t));
            entry.insert(QStringLiteral("v"), frame.v);
            entry.insert(QStringLiteral("easing"), EasingKey(frame.easing));
            frames.append(entry);
        }
        tracks.append(
            QJsonObject{{QStringLiteral("prop"), PropKey(Prop::OPACITY)}, {QStringLiteral("frames"), frames}});
    }

    QJsonObject json;
    json.insert(QStringLiteral("tracks"), tracks);
    return json;
}

Clip FromJson(const QJsonObject& json)
{
    Clip clip;
    const QJsonArray tracks = json.value(QStringLiteral("tracks")).toArray();
    for (const QJsonValue& trackValue : tracks) {
        const QJsonObject track = trackValue.toObject();
        const QString prop = track.value(QStringLiteral("prop")).toString();
        const QJsonArray frames = track.value(QStringLiteral("frames")).toArray();
        if (prop == PropKey(Prop::POS)) {
            for (const QJsonValue& frameValue : frames) {
                const QJsonObject entry = frameValue.toObject();
                const QJsonArray value = entry.value(QStringLiteral("v")).toArray();
                if (value.size() != 2) {
                    continue;
                }
                const qreal t = entry.value(QStringLiteral("t")).toDouble(-1.0);
                if (t < 0.0 || FrameIndex(t) > MAX_FRAME_INDEX) {
                    continue;
                }
                clip.pos.append(PosFrame{SnapTime(t), QPointF(value.at(0).toDouble(), value.at(1).toDouble()),
                                         EasingFromKey(entry.value(QStringLiteral("easing")).toString())});
            }
            NormalizeFrames(clip.pos);
        } else if (prop == PropKey(Prop::ROTATION) || prop == PropKey(Prop::OPACITY)) {
            QList<NumFrame> parsed;
            for (const QJsonValue& frameValue : frames) {
                const QJsonObject entry = frameValue.toObject();
                const qreal t = entry.value(QStringLiteral("t")).toDouble(-1.0);
                if (t < 0.0 || FrameIndex(t) > MAX_FRAME_INDEX) {
                    continue;
                }
                parsed.append(NumFrame{SnapTime(t), entry.value(QStringLiteral("v")).toDouble(0.0),
                                       EasingFromKey(entry.value(QStringLiteral("easing")).toString())});
            }
            NormalizeFrames(parsed);
            if (prop == PropKey(Prop::ROTATION)) {
                clip.rotation = parsed;
            } else {
                clip.opacity = parsed;
            }
        }
    }
    return clip;
}

void TranslatePos(Clip& clip, const QPointF& delta)
{
    for (PosFrame& frame : clip.pos) {
        frame.v += delta;
    }
}

PlaybackPose PlaybackPose::Capture(const CanvasItem* item)
{
    PlaybackPose pose;
    if (!item) {
        return pose;
    }
    pose.pos = item->pos();
    pose.rotation = item->DisplayRotationAngle();
    pose.opacity = item->ItemOpacity();
    pose.size = item->ContentSize();
    return pose;
}

void PlaybackPose::ApplyTo(CanvasItem* item) const
{
    if (!item) {
        return;
    }
    // size 不还原：动画模式允许改尺寸，回快照等于把用户刚拉的尺寸静默吞掉。
    item->setPos(pos);
    item->SetDisplayRotationAngle(rotation);
    item->SetItemOpacity(opacity);
}

void ApplyPoseAt(CanvasItem* item, const Clip& clip, qreal t, bool holdPastLast)
{
    if (!item) {
        return;
    }
    // 超过该属性末帧时，是一条"再无帧可看"的尾巴：holdPastLast 下不写，保留图元当前位置；
    // 播放态仍按末帧钳制，否则播到末尾会跳回摆姿势前的样子。
    if (clip.HasTrack(Prop::POS) && !(holdPastLast && t > clip.pos.last().t)) {
        item->setPos(EvalPos(clip.pos, t));
    }
    if (clip.HasTrack(Prop::ROTATION) && !(holdPastLast && t > clip.rotation.last().t)) {
        item->SetDisplayRotationAngle(EvalNum(clip.rotation, t));
    }
    if (clip.HasTrack(Prop::OPACITY) && !(holdPastLast && t > clip.opacity.last().t)) {
        item->SetItemOpacity(qBound(0.0, EvalNum(clip.opacity, t), 1.0));
    }
}

} // namespace animation
