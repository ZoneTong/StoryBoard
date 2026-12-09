#include "app/AnimationPlaybackService.h"

#include "canvas/CanvasView.h"
#include "items/CanvasItem.h"
#include "scene/AnimationDomain.h"
#include "scene/CanvasScene.h"
#include "ui/mainwindow/MainWindow.h"

#include <QGraphicsItem>
#include <QStatusBar>
#include <QtMath>
#include <algorithm>

namespace {
constexpr int TICK_INTERVAL_MS = 16;
} // namespace

AnimationPlaybackService::AnimationPlaybackService(MainWindow* window) : QObject(window), m_window(window)
{
    m_timer.setInterval(TICK_INTERVAL_MS);
    connect(&m_timer, &QTimer::timeout, this, &AnimationPlaybackService::OnTick);
}

bool AnimationPlaybackService::IsPlaying() const
{
    const CanvasScene* scene = m_window ? m_window->Scene() : nullptr;
    return scene && scene->IsPlaying();
}

bool AnimationPlaybackService::IsPreviewPaused() const
{
    const CanvasScene* scene = m_window ? m_window->Scene() : nullptr;
    return scene && scene->IsPreviewPaused();
}

void AnimationPlaybackService::Enter(CanvasScene* scene, bool fromStart)
{
    if (!scene) {
        return;
    }
    scene->PreparePoseOverride();
    if (m_window->View()) {
        m_window->View()->FinishCurrentStroke();
        m_window->View()->EndTextEdit();
    }
    if (fromStart) {
        scene->SetAnimationTime(0.0);
    }
    scene->SetPlaybackRunning(true);
    scene->ApplyPoseAt(scene->AnimationTime());
    m_elapsed.restart();
    m_timer.start();
    emit StateChanged();
}

void AnimationPlaybackService::Play()
{
    CanvasScene* scene = m_window ? m_window->Scene() : nullptr;
    if (!scene || scene->IsPlaying()) {
        return;
    }
    const qreal end = scene->AnimationEndTime();
    if (end <= 0.0) {
        // 时长 0：没有可播的内容。入口不只在动画卡里，空格与工具栏按钮同样按得到，
        // 静默返回会被当成"按钮坏了"，所以直接说清缺什么。
        if (m_window) {
            m_window->statusBar()->showMessage(tr("Nothing to play yet: keyframes at two different times are required"),
                                               4000);
        }
        return;
    }
    if (!scene->IsPlaybackActive()) {
        Enter(scene, true);
        return;
    }
    // 暂停态续播：循环关且已到末帧 → 先归 0，否则按了像没反应。
    if (!scene->AnimationLoop() && scene->AnimationTime() >= end) {
        scene->SetAnimationTime(0.0);
    }
    scene->SetPlaybackRunning(true);
    scene->ApplyPoseAt(scene->AnimationTime());
    m_elapsed.restart();
    m_timer.start();
    emit StateChanged();
}

void AnimationPlaybackService::Pause()
{
    CanvasScene* scene = m_window ? m_window->Scene() : nullptr;
    if (!scene || !scene->IsPlaying()) {
        return;
    }
    m_timer.stop();
    // 暂停态的可写性由 ToolMode 决定：动画模式 = 动画暂停（可写、恢复选中框）。
    scene->SetPlaybackRunning(false);
    if (scene->mode() == ToolMode::ANIMATION) {
        scene->ShowPlaybackSelection();
    }
    emit StateChanged();
}

void AnimationPlaybackService::Stop()
{
    CanvasScene* scene = m_window ? m_window->Scene() : nullptr;
    if (!scene || !scene->IsPlaybackActive()) {
        return;
    }
    m_timer.stop();
    scene->SettlePlaybackStop();
    emit StateChanged();
    emit TimeChanged(scene->AnimationTime());
}

void AnimationPlaybackService::TogglePlayPause()
{
    if (IsPlaying()) {
        Pause();
    } else {
        Play();
    }
}

void AnimationPlaybackService::SetTime(qreal t)
{
    CanvasScene* scene = m_window ? m_window->Scene() : nullptr;
    if (!scene) {
        return;
    }
    const qreal clamped = qBound(0.0, t, animation::MAX_DURATION_SECONDS);
    scene->SetAnimationTime(clamped);
    // 只有播放态或动画模式才改画面：撰写态拖滑杆不该动图元。
    // 没在跑时（编辑态 scrub）越过末帧不再钳制，保留刚摆好的位置；播放中仍按末帧钳制。
    if (scene->IsPlaybackActive() || scene->mode() == ToolMode::ANIMATION) {
        scene->ApplyPoseAt(clamped, !scene->IsPlaying());
    }
    emit TimeChanged(clamped);
}

void AnimationPlaybackService::AdvanceForTest(int dtMs)
{
    CanvasScene* scene = m_window ? m_window->Scene() : nullptr;
    if (!scene || !scene->IsPlaying()) {
        return;
    }
    qreal t = scene->AnimationTime() + static_cast<qreal>(dtMs) / 1000.0;
    const qreal end = scene->AnimationEndTime();
    if (end > 0.0 && t >= end) {
        if (scene->AnimationLoop()) {
            t = std::fmod(t, end);
        } else {
            t = end;
        }
    }
    scene->SetAnimationTime(t);
    scene->ApplyPoseAt(t);
    if (end > 0.0 && t >= end && !scene->AnimationLoop()) {
        FinishAtEnd(scene);
    }
    emit TimeChanged(t);
}

void AnimationPlaybackService::OnTick()
{
    CanvasScene* scene = m_window ? m_window->Scene() : nullptr;
    if (!scene || !scene->IsPlaying()) {
        m_timer.stop();
        return;
    }
    const qint64 dtMs = m_elapsed.restart();
    AdvanceForTest(static_cast<int>(qMax<qint64>(0, dtMs)));
}

void AnimationPlaybackService::FinishAtEnd(CanvasScene* scene)
{
    // 循环关：停在末帧、保持播放态（空格从头重播，停止才还原）。
    m_timer.stop();
    scene->SetPlaybackRunning(false);
    if (scene->mode() == ToolMode::ANIMATION) {
        scene->ShowPlaybackSelection();
    }
    emit StateChanged();
}

void AnimationPlaybackService::StopSession(CanvasScene* scene)
{
    if (!scene || !scene->IsPlaybackActive()) {
        return;
    }
    m_timer.stop();
    scene->SettlePlaybackStop();
    emit StateChanged();
}
