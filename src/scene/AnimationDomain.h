#pragma once

#include <QJsonObject>
#include <QList>
#include <QPointF>
#include <QSizeF>

class CanvasItem;

// 画布动画的纯数据层：轨道 / 帧 / 缓动 / 求值 / 四项快照。
// 不含时钟、不碰撤销栈，自检可以直接调这里验证插值与持久化。
namespace animation {

enum class Prop {
    POS = 0,
    ROTATION = 1,
    OPACITY = 2
};
enum class Easing {
    LINEAR = 0,
    SMOOTH = 1
};

// 时长上限 60s 含端点：60.0s = 3600 帧允许，再往后拒绝。
inline constexpr qreal MAX_DURATION_SECONDS = 60.0;
inline constexpr int FRAMES_PER_SECOND = 60;
inline constexpr int MAX_FRAME_INDEX = 3600;

struct PosFrame {
    qreal t = 0.0;
    QPointF v;
    Easing easing = Easing::LINEAR;
};

struct NumFrame {
    qreal t = 0.0;
    qreal v = 0.0;
    Easing easing = Easing::LINEAR;
};

// 一个图元的动画：三条轨道各自按 t 升序，同帧号覆盖。
struct Clip {
    QList<PosFrame> pos;
    QList<NumFrame> rotation;
    QList<NumFrame> opacity;

    bool IsEmpty() const { return pos.isEmpty() && rotation.isEmpty() && opacity.isEmpty(); }
    void Clear();
    bool HasTrack(Prop prop) const;
    int FrameCount(Prop prop) const;
    // 全画布末帧：三条轨道的最大 t；无帧为 0。
    qreal EndTime() const;
};

// 帧号换算：round(t*60)。同帧覆盖与去重都按它判，不依赖浮点相等。
int FrameIndex(qreal t);
qreal FrameTime(int index);
qreal SnapTime(qreal t);

qreal Ease(qreal progress, Easing easing);
// 区间外钳制（首帧前取首帧值、末帧后取末帧值），段内按目标帧缓动。
qreal EvalNum(const QList<NumFrame>& frames, qreal t);
QPointF EvalPos(const QList<PosFrame>& frames, qreal t);

// 写一帧（同帧号覆盖）。返回 false 表示值、缓动都没变（防抖用）。
bool SetFrame(QList<NumFrame>& frames, qreal t, qreal value, Easing easing);
bool SetFrame(QList<PosFrame>& frames, qreal t, const QPointF& value, Easing easing);
bool RemoveFrame(QList<NumFrame>& frames, qreal t);
bool RemoveFrame(QList<PosFrame>& frames, qreal t);

QJsonObject ToJson(const Clip& clip);
Clip FromJson(const QJsonObject& json);
// 粘贴/复制画布：pos 帧随偏移整体平移，旋转与透明度原样。
void TranslatePos(Clip& clip, const QPointF& delta);

// 四项快照：进入播放态时抓、停止时还原。size 只记录（尺寸不参与求值与还原）。
struct PlaybackPose {
    QPointF pos;
    qreal rotation = 0.0; // 显示角：与写入侧同一个口，直线不会偏掉方向分量
    qreal opacity = 1.0;
    QSizeF size;

    static PlaybackPose Capture(const CanvasItem* item);
    void ApplyTo(CanvasItem* item) const;
};

// 把时刻 t 的轨道取值写进图元；没有轨道的属性不写，size 永不写。
// holdPastLast：t 超过该属性末帧时不再钳制到末帧值，保留图元当前位置
// （编辑态刚摆好的姿势不该被"末帧"拽回去；播放态仍按末帧钳制）。
void ApplyPoseAt(CanvasItem* item, const Clip& clip, qreal t, bool holdPastLast = false);

} // namespace animation
