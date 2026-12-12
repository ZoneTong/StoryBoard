#pragma once

#include <QWidget>

class AnimationTimeSlider;
class CanvasItem;
class CanvasScene;
class QCheckBox;
class QDoubleSpinBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QListWidgetItem;
class QPushButton;
class QToolButton;

namespace animation {
struct Clip;
}

// 动画卡：播放区 + 三属性行 + 时间滑杆 + 打帧/删帧 + 帧列表 + 循环开关。
// 属性行走"直改 setter、不入栈"的口径；打帧/删帧才产生命令。
// 这张卡只在动画模式出现：普通模式下连带播放按钮一起收掉，不与普通属性混排。
class PropertiesPanelAnimationCard : public QWidget {
    Q_OBJECT
  public:
    explicit PropertiesPanelAnimationCard(CanvasScene* scene, QWidget* parent = nullptr);
    void SetScene(CanvasScene* scene);
    void Refresh();
    // 播放推进时由服务驱动：只挪滑杆和读数，绝不回发 SeekRequested。
    void FollowPlayback(qreal t);

  signals:
    void PlayPauseRequested();
    void StopRequested();
    void SeekRequested(qreal t);
    void AnimationCleared();
    // 打完一帧后播报时刻：让"加了却没反应"变成看得见的一句话（时长仍为 0 时也说得清）。
    void KeyframeAdded(qreal t);
    // 导出/导入的状态与错误都走这条：卡片不摸状态栏，由 MainWindow 统一播报。
    void StatusMessage(const QString& message);

  private:
    void ApplyProperties();
    // 程序性挪指针的唯一入口：先扩量程、再屏蔽信号，避免回发 SeekRequested。
    void SetSliderFrame(int frame);
    // 滑杆位置换算成秒写进读数框：没在编辑时跟着滑杆走，编辑时让位给用户输入。
    void UpdateTimeDisplay();
    // 把当前选中图元的关键帧时刻交给滑杆画刻度、做吸附。
    void SyncSliderMarkers();
    void AddKeyframe();
    void DeleteKeyframeAtSlider();
    // 导出：单选且有动画时，把三轨写成 .sbanim（version + clip JSON + calls 函数调用文本）。
    void ExportAnimation();
    // 导入：读 .sbanim，逐选中图元整体替换动画（ItemAnimationCommand，一个宏、一步撤销）。
    void ImportAnimation();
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
    QCheckBox* m_loop = nullptr;
    // 当前秒数可直接改：回车后把滑杆挪到该位置，失焦则回到跟随滑杆的读数。
    QLineEdit* m_timeEdit = nullptr;
    QLabel* m_timeTotal = nullptr;
    AnimationTimeSlider* m_slider = nullptr;
    QDoubleSpinBox* m_x = nullptr;
    QDoubleSpinBox* m_y = nullptr;
    QDoubleSpinBox* m_rotation = nullptr;
    QDoubleSpinBox* m_opacity = nullptr;
    QPushButton* m_addKey = nullptr;
    QPushButton* m_deleteKey = nullptr;
    QPushButton* m_exportKey = nullptr;
    QPushButton* m_importKey = nullptr;
    QListWidget* m_frames = nullptr;
};
