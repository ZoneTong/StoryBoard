#include "items/CanvasItem.h"
#include "scene/CanvasScene.h"

#include <QGraphicsItem>

bool CanvasScene::HasAnimation() const
{
    const QList<CanvasItem*> items = CanvasItems();
    for (const CanvasItem* item : items) {
        if (item->HasAnimation()) {
            return true;
        }
    }
    return false;
}

qreal CanvasScene::AnimationEndTime() const
{
    qreal end = 0.0;
    const QList<CanvasItem*> items = CanvasItems();
    for (const CanvasItem* item : items) {
        end = qMax(end, item->AnimationEndTime());
    }
    return end;
}

QList<CanvasItem*> CanvasScene::AnimatedItems() const
{
    QList<CanvasItem*> animated;
    const QList<CanvasItem*> items = CanvasItems();
    for (CanvasItem* item : items) {
        if (item->HasAnimation()) {
            animated.append(item);
        }
    }
    return animated;
}

void CanvasScene::ApplyPoseAt(qreal t, bool holdPastLast)
{
    // 只遍历带轨道的图元：无轨道图元整场播放都不被写。
    const QList<CanvasItem*> animated = AnimatedItems();
    for (CanvasItem* item : animated) {
        animation::ApplyPoseAt(item, item->Animation(), t, holdPastLast);
    }
}

void CanvasScene::CapturePlaybackPoses(const QList<CanvasItem*>& items)
{
    m_playbackPoses.clear();
    for (const CanvasItem* item : items) {
        if (item) {
            m_playbackPoses.insert(item->Uid(), animation::PlaybackPose::Capture(item));
        }
    }
}

bool CanvasScene::PlaybackPoseFor(const CanvasItem* item, animation::PlaybackPose* pose) const
{
    if (!item || !pose) {
        return false;
    }
    const auto it = m_playbackPoses.constFind(item->Uid());
    if (it == m_playbackPoses.constEnd()) {
        return false;
    }
    *pose = it.value();
    return true;
}

void CanvasScene::ClearPlaybackPoses()
{
    m_playbackPoses.clear();
}

void CanvasScene::PreparePoseOverride()
{
    // 快照范围 = 选中 ∪ 带轨道：前者是"摆过姿势但没打帧"的退路，后者必须有。
    QList<CanvasItem*> scope = AnimatedItems();
    const QList<QGraphicsItem*> selected = selectedItems();
    for (QGraphicsItem* entry : selected) {
        if (auto* item = dynamic_cast<CanvasItem*>(entry)) {
            if (!scope.contains(item)) {
                scope.append(item);
            }
        }
    }
    CapturePlaybackSelection();
    CapturePlaybackPoses(scope);
    // 先挂起派生同步，再求值：否则进入瞬间箭头会被吸到 t 姿态。
    SetDerivedSyncSuspended(true);
}

void CanvasScene::CapturePlaybackSelection()
{
    m_playbackSelection.clear();
    const QList<QGraphicsItem*> selected = selectedItems();
    for (QGraphicsItem* entry : selected) {
        if (auto* item = dynamic_cast<CanvasItem*>(entry)) {
            m_playbackSelection.append(item);
        }
    }
}

void CanvasScene::ShowPlaybackSelection()
{
    // 先恢复 flag（LeavePlayback / SetPlaybackRunning 已做），再 setSelected；
    // 顺序反了 setSelected 对不可选图元静默无效。
    DeferredUpdateScope scope(this);
    for (const QPointer<CanvasItem>& item : std::as_const(m_playbackSelection)) {
        if (item) {
            item->setSelected(true);
        }
    }
    RefreshSelectionOrder();
}

void CanvasScene::SettlePlaybackStop()
{
    const QList<CanvasItem*> items = CanvasItems();
    {
        DeferredUpdateScope scope(this);
        for (CanvasItem* item : items) {
            const animation::Clip& clip = item->Animation();
            animation::PlaybackPose pose;
            const bool hasPose = PlaybackPoseFor(item, &pose);
            if (!clip.HasTrack(animation::Prop::POS) && !clip.HasTrack(animation::Prop::ROTATION) &&
                !clip.HasTrack(animation::Prop::OPACITY) && !hasPose) {
                continue;
            }
            // 按属性逐项：有轨道取 Eval(0)，无轨道回快照；两条都没有就不碰（不是 0）。
            if (clip.HasTrack(animation::Prop::POS)) {
                item->setPos(animation::EvalPos(clip.pos, 0.0));
            } else if (hasPose) {
                item->setPos(pose.pos);
            }
            if (clip.HasTrack(animation::Prop::ROTATION)) {
                item->SetDisplayRotationAngle(animation::EvalNum(clip.rotation, 0.0));
            } else if (hasPose) {
                item->SetDisplayRotationAngle(pose.rotation);
            }
            if (clip.HasTrack(animation::Prop::OPACITY)) {
                item->SetItemOpacity(qBound(0.0, animation::EvalNum(clip.opacity, 0.0), 1.0));
            } else if (hasPose) {
                item->SetItemOpacity(pose.opacity);
            }
            // size 一律保留当前真实值：动画模式允许改尺寸，回快照等于把它吞掉。
        }
    }
    SetAnimationTime(0.0);
    SetDerivedSyncSuspended(false);
    LeavePlayback();
    ShowPlaybackSelection();
    ClearPlaybackSelection();
    ClearPlaybackPoses();
    SyncDerivedGeometry();
    update();
}

void CanvasScene::SyncDerivedGeometry()
{
    if (m_suspendDerivedSync) {
        return;
    }
    SyncArrowBindings();
    SyncContainerTexts();
}
