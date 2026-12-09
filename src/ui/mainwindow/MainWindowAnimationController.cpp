#include "app/AnimationPlaybackService.h"
#include "app/DockPanelController.h"
#include "canvas/CanvasView.h"
#include "scene/CanvasScene.h"
#include "ui/mainwindow/MainWindow.h"

#include <QStatusBar>

bool MainWindow::IsAnimationMode() const
{
    return m_view && m_view->mode() == ToolMode::ANIMATION;
}

bool MainWindow::BlocksCanvasEdit() const
{
    if (!m_scene) {
        return false;
    }
    return m_scene->IsPlaying() || m_scene->IsPreviewPaused() || IsAnimationMode();
}

void MainWindow::ToggleAnimationMode()
{
    if (!m_view || !m_scene) {
        return;
    }
    if (m_view->IsTextEditing()) {
        // 动作是可勾选的：拒绝进入时要把勾选状态退回去，否则菜单里会留着假勾。
        if (m_animationModeAct) {
            m_animationModeAct->setChecked(false);
        }
        return;
    }
    if (IsAnimationMode()) {
        ExitAnimationMode();
        return;
    }

    // 播放中进模式会把"半路姿态"抓成进入快照，停止后没有轨道的属性会卡在半路：先停再进。
    if (m_scene->IsPlaying() || m_scene->IsPreviewPaused()) {
        if (m_animationModeAct) {
            m_animationModeAct->setChecked(false);
        }
        statusBar()->showMessage(tr("Stop playback before switching to animation mode"), 4000);
        return;
    }

    // 门槛只拦进入：真·空画布（无动画、无选中）不给进，否则进去是一块死面板。
    if (!m_scene->HasAnimation() && m_scene->selectedItems().isEmpty()) {
        if (m_animationModeAct) {
            m_animationModeAct->setChecked(false);
        }
        statusBar()->showMessage(tr("Select an item before adding keyframes"), 3000);
        return;
    }

    m_modeBeforeAnimation = m_view->mode();
    // 动画卡长在编辑面板里：面板被关掉时按 A 会像"什么都没发生"，进来之前先把它请回来。
    if (m_docks && m_docks->PropertiesDock() && !m_docks->PropertiesDock()->isVisible()) {
        m_docks->PropertiesDock()->setVisible(true);
    }
    // 进场清一次"未打帧姿态"标记：这一场里摆过的姿势才需要在退出时提醒。
    m_scene->ClearPoseEdited();
    // 抓四项快照 + 记录选中 + 挂起派生同步；顺序在 PreparePoseOverride 内部保证。
    m_scene->PreparePoseOverride();
    qreal t = m_scene->AnimationTime();
    const qreal end = m_scene->AnimationEndTime();
    t = end > 0.0 ? qMin(t, end) : 0.0;
    m_scene->SetAnimationTime(t);
    // 不切模式以外的事：不推进时钟、不清选中、不 FitAll。
    m_view->SetMode(ToolMode::ANIMATION);
    if (m_scene->HasAnimation()) {
        m_scene->ApplyPoseAt(t);
    }
    UpdateModeUi();
    UpdateActions();
    UpdateStatusBar();
    UpdatePropertiesPanelDockVisibility();
    UpdateTitle();
    // 入口在菜单里，但操作面在编辑面板里：进来先说清下一步做什么，否则空面板像没生效。
    statusBar()->showMessage(tr("Animation mode: drag the time slider, change the pose, then click Add keyframe"),
                             6000);
}

void MainWindow::PausePlaybackIfAny()
{
    if (m_animation) {
        m_animation->Pause();
    }
}

void MainWindow::StopPlaybackIfAny()
{
    if (m_animation) {
        m_animation->Stop();
    }
}

void MainWindow::ExitAnimationMode()
{
    if (!m_view || !m_scene || !IsAnimationMode()) {
        return;
    }
    if (m_animation) {
        m_animation->Stop();
    }
    // 动画模式的姿态覆盖即使没在播放也要结算：有轨道取 Eval(0)、无轨道回快照、size 不动。
    const qreal memoryFrame = m_scene->AnimationTime();
    // 摆过姿态却没打帧的：这一退就会被还原，明确说一句，免得以为白丢了。
    const bool discardedPose = m_scene->PoseEdited();
    m_scene->ClearPoseEdited();
    m_scene->SettlePlaybackStop();
    // 滑杆位置只作为 UI 记忆保留，下次进模式直接跳回该帧。
    m_scene->SetAnimationTime(memoryFrame);

    const ToolMode back = m_modeBeforeAnimation == ToolMode::ANIMATION ? ToolMode::EDIT : m_modeBeforeAnimation;
    m_view->SetMode(back);
    UpdateModeUi();
    UpdateActions();
    UpdateStatusBar();
    UpdatePropertiesPanelDockVisibility();
    UpdateTitle();
    if (discardedPose) {
        statusBar()->showMessage(tr("Unkeyed pose changes were reverted when leaving animation mode"), 4000);
    }
}
