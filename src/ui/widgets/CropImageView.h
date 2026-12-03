#pragma once

#include <QImage>
#include <QRect>
#include <QWidget>
#include <functional>

// 裁剪预览：等比铺满控件，裁剪框存像素坐标，鼠标可拖四角 / 四边中点或整体平移，
// 在框外按下则当场起一个新框。裁剪框变化通过回调通知对话框刷新尺寸标签。
class CropImageView : public QWidget {
  public:
    explicit CropImageView(QWidget* parent = nullptr);

    void SetImage(const QImage& image);
    void SetChangeHandler(const std::function<void()>& handler);
    QRect CropRect() const;
    void SetCropRect(const QRect& rect);
    // 图片在控件里的绘制区域：等比铺进去掉页边后的空间。
    QRect DisplayRect() const;
    QRect MapToWidget(const QRect& pixelRect) const;

  protected:
    void paintEvent(QPaintEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;

  private:
    enum class Handle {
        NONE,
        NEW,
        MOVE,
        LEFT,
        RIGHT,
        TOP,
        BOTTOM,
        TOP_LEFT,
        TOP_RIGHT,
        BOTTOM_LEFT,
        BOTTOM_RIGHT
    };

    void Notify();
    QPoint ToPixel(const QPoint& widgetPoint) const;
    Handle HitTest(const QPoint& pos) const;
    void UpdateCursor(Handle handle);
    void ApplyDrag(const QPoint& pixel);
    QRect ClampCrop(const QRect& candidate) const;

    QImage m_image;
    QRect m_crop;
    Handle m_activeHandle = Handle::NONE;
    QRect m_cropAtPress;
    QPoint m_anchorPixel;
    std::function<void()> m_onChanged;
};
