#include "app/AnimationPlaybackService.h"
#include "app/DockPanelController.h"
#include "canvas/CanvasView.h"
#include "scene/CanvasScene.h"
#include "ui/mainwindow/MainWindow.h"
#include "ui/panels/properties/PropertiesPanel.h"
#include "ui/panels/properties/PropertiesPanelAnimationCard.h"

#include <QStatusBar>

void MainWindow::ConnectAnimationCard()
{
    // 卡片只发意图，时钟与结算都在服务里；这条连接晚于编辑面板的创建，
    // 早一步（构造函数前半段）拿到的是空面板，播放/停止/拖动滑杆会全部没反应。
    if (!m_docks || !m_animation) {
        return;
    }
    PropertiesPanel* panel = m_docks->propertiesPanel();
    PropertiesPanelAnimationCard* card = panel ? panel->AnimationCard() : nullptr;
    if (!card) {
        return;
    }

    connect(card, &PropertiesPanelAnimationCard::PlayPauseRequested, this,
            [this]() { m_animation->TogglePlayPause(); });
    connect(card, &PropertiesPanelAnimationCard::StopRequested, this, [this]() {
        if (!m_scene || !m_scene->IsPlaybackActive()) {
            // 没在播时的"停止"没有可还原的姿态：说一句，别让按钮看起来是坏的。
            statusBar()->showMessage(tr("Nothing is playing right now"), 3000);
            return;
        }
        m_animation->Stop();
    });
    connect(card, &PropertiesPanelAnimationCard::SeekRequested, this, [this](qreal t) {
        m_animation->SetTime(t);
        // 拖到关键帧刻度就该立刻呈现该帧姿态：这里再显式应用一次（幂等），
        // 不依赖服务内部"播放态或动画模式"的判定。
        if (m_scene && m_scene->mode() == ToolMode::ANIMATION) {
            // 没在播放时越过末帧不钳制：这一刻以后没有帧，画面就停在刚摆的位置。
            m_scene->ApplyPoseAt(t, !m_animation->IsPlaying());
        }
    });
    connect(card, &PropertiesPanelAnimationCard::KeyframeAdded, this, [this](qreal t) {
        if (!m_scene) {
            return;
        }
        if (t < 0.0) {
            statusBar()->showMessage(tr("Select an item before adding keyframes"), 4000);
            return;
        }
        const qreal end = m_scene->AnimationEndTime();
        if (end > 0.0) {
            statusBar()->showMessage(
                tr("Keyframe at %1s · animation is %2s long · Space to play").arg(t, 0, 'f', 2).arg(end, 0, 'f', 2),
                4000);
        } else {
            // 只有一个时刻时长为 0，播放不会有任何位移：这时必须把下一步说出来。
            statusBar()->showMessage(
                tr("Keyframe at %1s · only one time so far: drag the slider and add a second one").arg(t, 0, 'f', 2),
                6000);
        }
    });
    // 播放态一变（开播 / 暂停 / 播完 / 停止）就刷卡片：否则图标和停止按钮的可点性停在旧状态。
    connect(m_animation.get(), &AnimationPlaybackService::StateChanged, card, [card]() { card->Refresh(); });
    // 导出/导入的进度与失败原因都从卡片发上来：卡片不摸状态栏，统一由主窗口播报。
    connect(card, &PropertiesPanelAnimationCard::StatusMessage, this,
            [this](const QString& message) { statusBar()->showMessage(message, 4000); });
    // 播放推进时让滑杆跟着走动：只挪指针，不回发 seek。
    connect(m_animation.get(), &AnimationPlaybackService::TimeChanged, card,
            &PropertiesPanelAnimationCard::FollowPlayback);
    connect(card, &PropertiesPanelAnimationCard::AnimationCleared, this, [this]() {
        if (m_animation) {
            m_animation->Stop();
        }
        if (IsAnimationMode()) {
            ExitAnimationMode();
            statusBar()->showMessage(tr("Animation cleared, exited animation mode"), 3000);
        }
    });
}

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

    // 编辑模式播放到一半按 A：先结算停播再进，否则会把"半路姿态"抓成进入快照，
    // 没轨道的属性就卡在半路。停播等于回到 0 帧，正好是要编排的起点。
    if (m_scene->IsPlaying() || m_scene->IsPreviewPaused()) {
        StopPlaybackIfAny();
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
        // 进模式时同样不把"末帧之后"的图元拽回末帧：让它停在用户上次摆的位置。
        m_scene->ApplyPoseAt(t, true);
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
