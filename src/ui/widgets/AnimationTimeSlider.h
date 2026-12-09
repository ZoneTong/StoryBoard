#pragma once

#include <QList>
#include <QSlider>

// 动画时间滑杆：在普通滑杆上加四件动画专用的事——
// 1. 轨上画出关键帧刻度，一眼看出片子有几个时刻；
// 2. 拖到刻度附近（6 像素）吸附到那一帧，手工对帧不用数像素；
// 3. 左右键按 1 秒步进（Shift 收细到 1 帧），方便逐秒点检；
// 4. 长度默认 10 秒，拖到临近末尾就自动再续 5 秒，封顶 60 秒。
class AnimationTimeSlider : public QSlider {
    Q_OBJECT
  public:
    explicit AnimationTimeSlider(QWidget* parent = nullptr);

    // 关键帧时刻（秒）。空表等于没有刻度，也不会吸附。
    void SetMarkers(const QList<qreal>& times);
    // 让量程容得下这一帧：临近末尾就续长，绝不缩回去。
    void EnsureSpanFor(int frame);

  protected:
    void paintEvent(QPaintEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;

  private:
    QRect GrooveRect() const;
    // 像素位置换算成帧号（与 Qt 的落点算法一致，避免自己按下和基类抖动对不齐）。
    int FrameForPosition(int x) const;
    int SnapFrame(int frame) const;

    QList<int> m_markerFrames;
};
