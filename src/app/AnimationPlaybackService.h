#pragma once

#include <QElapsedTimer>
#include <QObject>
#include <QTimer>

class CanvasScene;
class MainWindow;

// 播放服务的唯一职责：驱动时钟。时间推进用实测 dt（QTimer 只负责唤醒），
// 播放态标志、滑杆时刻、四项快照都存在场景里，所以切页换绑不会串状态。
class AnimationPlaybackService : public QObject {
    Q_OBJECT
  public:
    explicit AnimationPlaybackService(MainWindow* window);

    void TogglePlayPause();
    void Play();
    void Pause();
    // 停止：按属性逐项还原到静止姿态并恢复选中（走场景的结算口）。
    void Stop();

    // 滑杆：推进中拖动 = seek（时钟从新时刻继续），暂停/编辑态拖动 = 就地 scrub。
    void SetTime(qreal t);
    // 自检入口：注入毫秒，与真实 tick 同一语义（不注入帧数）。
    void AdvanceForTest(int dtMs);

    bool IsPlaying() const;
    bool IsPreviewPaused() const;

    // 换绑前停旧会话：只有真在播放态才结算。
    void StopSession(CanvasScene* scene);

  signals:
    void StateChanged();
    void TimeChanged(qreal t);

  private:
    void OnTick();
    // 进入播放态（抓快照 / 挂起派生 / 记录选中），fromStart 决定是否先归 0。
    void Enter(CanvasScene* scene, bool fromStart);
    void FinishAtEnd(CanvasScene* scene);

    MainWindow* m_window = nullptr;
    QTimer m_timer;
    QElapsedTimer m_elapsed;
};
