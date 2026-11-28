#pragma once

#include <QDialog>
#include <QImage>
#include <QRect>
#include <QSize>

class CropImageView;
class QLabel;

// 图片裁剪：只裁剪像素，不动图元摆放。对话框里拖动八个把手选出保留区域，
// 确定后由调用方把裁好的像素塞回填充图片（保存时仍按内容哈希进 images 表）。
class CropImageDialog : public QDialog {
    Q_OBJECT
  public:
    explicit CropImageDialog(const QImage& image, QWidget* parent = nullptr);

    // 裁好的像素；裁剪框等于整张图时原样返回，避免无意义的重编码。
    QImage CroppedImage() const;
    // 供自检直接设定裁剪框（像素坐标，超出或过小的部分会被夹回合法范围）。
    void SetCropRect(const QRect& rect);
    QRect CropRect() const;
    QSize SourceSize() const { return m_source.size(); }

  private:
    void UpdateSizeLabel();
    void ResetCrop();

    QImage m_source;
    CropImageView* m_view = nullptr;
    QLabel* m_sizeLabel = nullptr;
};
