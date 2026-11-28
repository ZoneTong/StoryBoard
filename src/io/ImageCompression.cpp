#include "io/ImageCompression.h"

#include <algorithm>
#include <cmath>

QSize ImageCompression::TargetSize(const QSize& source, const QSizeF& displaySize)
{
    if (source.isEmpty()) {
        return source;
    }

    qreal limitWidth = MAX_STORED_SIDE;
    qreal limitHeight = MAX_STORED_SIDE;
    if (displaySize.width() > 0.0 && displaySize.height() > 0.0) {
        limitWidth = std::min<qreal>(limitWidth, displaySize.width() * SUPERSAMPLE);
        limitHeight = std::min<qreal>(limitHeight, displaySize.height() * SUPERSAMPLE);
    }

    if (source.width() <= limitWidth && source.height() <= limitHeight) {
        return source;
    }

    // 等比缩到两条上限之内：取更紧的那个方向的倍率，长边先触线。
    const qreal scale = std::min(limitWidth / source.width(), limitHeight / source.height());
    return QSize(std::max(1, static_cast<int>(std::round(source.width() * scale))),
                 std::max(1, static_cast<int>(std::round(source.height() * scale))));
}

QPixmap ImageCompression::FitForDisplay(const QPixmap& image, const QSizeF& displaySize)
{
    if (image.isNull()) {
        return image;
    }
    const QSize target = TargetSize(image.size(), displaySize);
    if (target == image.size()) {
        return image;
    }
    // 目标尺寸已按等比算出，这里用 IgnoreAspectRatio 是为了不让 scaled 再按整像素微调回原比例。
    return image.scaled(target, Qt::IgnoreAspectRatio, Qt::SmoothTransformation);
}
