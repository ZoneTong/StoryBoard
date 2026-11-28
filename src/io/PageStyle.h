#pragma once

#include <QImage>
#include <QSize>
#include <QString>

class QPainter;
class QRectF;

// 导出页面的页眉 / 页脚 / 页码。三项都为空时不占任何边距，保持原来的出图尺寸。
struct PageStyle {
    QString header;
    QString footer;
    // 页脚右侧（页脚为空时居中）画「当前 / 总页数」。
    bool pageNumbers = false;

    bool Active() const { return !header.trimmed().isEmpty() || !footer.trimmed().isEmpty() || pageNumbers; }
};

namespace PageDecoration {

// 字号按内容尺寸走：大图不至于被小字淹没，缩略图也不至于字比图大。
int FontPixelFor(const QSize& content);
// 上下各留一条同样高的带，约为字号的两倍。
int BandHeightFor(const QSize& content);

// 带装饰后的整页尺寸；样式未启用时原样返回。
QSize DecoratedSize(const QSize& content, const PageStyle& style);

// 在整页坐标系里画标题与页码：page 是整页矩形，content 是内容矩形（边缘差即页边带）。
void Paint(QPainter* painter, const QRectF& page, const QRectF& content, const PageStyle& style, int index, int total);

// 位图出口：把内容放到白底页面上，再画装饰。样式未启用时直接返回原图。
QImage Decorate(const QImage& content, const PageStyle& style, int index, int total);

} // namespace PageDecoration
