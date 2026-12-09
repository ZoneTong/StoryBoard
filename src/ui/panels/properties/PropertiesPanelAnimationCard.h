#pragma once

#include <QWidget>

class CanvasItem;
class CanvasScene;
class QCheckBox;
class QDoubleSpinBox;
class QLabel;
class QListWidget;
class QListWidgetItem;
class QPushButton;
class QSlider;
class QToolButton;

// 动画卡：播放区 + 三属性行 + 时间滑杆 + 打帧/删帧 + 帧列表 + 循环开关。
// 属性行走"直改 setter、不入栈"的口径；打帧/删帧才产生命令。
class PropertiesPanelAnimationCard : public QWidget {
    Q_OBJECT
  public:
    explicit PropertiesPanelAnimationCard(CanvasScene* scene, QWidget* parent = nullptr);
    void SetScene(CanvasScene* scene);
    void Refresh();

  signals:
    void PlayPauseRequested();
    void StopRequested();
    void SeekRequested(qreal t);
    void AnimationCleared();
    // 打完一帧后播报时刻：让"加了却没反应"变成看得见的一句话（时长仍为 0 时也说得清）。
    void KeyframeAdded(qreal t);

  private:
    void ApplyProperties();
    // 滑杆位置换算成秒写进标签：拖动时就必须跟着变，不能等下一次整卡刷新。
    void UpdateTimeLabel();
    void AddKeyframe();
    void DeleteKeyframeAtSlider();
    void OnLoopToggled(bool on);
    // 双击帧行：只把该帧的缓动翻面，值不动。
    void ToggleEasingAt(QListWidgetItem* row);
    // 右键帧行：跳到该帧 / 反转缓动 / 删除该帧（删除是最小粒度，不依赖滑杆位置）。
    void ShowFrameMenu(const QPoint& position);
    void SeekToFrameRow(QListWidgetItem* row);
    void DeleteFrameRow(QListWidgetItem* row);
    // 按 uid 在当前选中里找图元；行数据里的 uid 可能已被删掉。
    CanvasItem* ItemByUid(const QString& uid) const;
    bool IsReadOnly() const;

    CanvasScene* m_scene = nullptr;
    bool m_refreshing = false;

    QToolButton* m_playPause = nullptr;
    QToolButton* m_stop = nullptr;
    // 非动画模式下这张卡是只读的（只有播放可用），用一行小字说明去哪儿改帧。
    QLabel* m_modeHint = nullptr;
    QCheckBox* m_loop = nullptr;
    QLabel* m_timeLabel = nullptr;
    QSlider* m_slider = nullptr;
    QDoubleSpinBox* m_x = nullptr;
    QDoubleSpinBox* m_y = nullptr;
    QDoubleSpinBox* m_rotation = nullptr;
    QDoubleSpinBox* m_opacity = nullptr;
    QPushButton* m_addKey = nullptr;
    QPushButton* m_deleteKey = nullptr;
    QListWidget* m_frames = nullptr;
};
