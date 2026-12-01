#include "lineart/LineArtPipeline.h"

#include "lineart/LineArtBackground.h"
#include "lineart/LineArtContourProcessor.h"
#include "lineart/LineArtPreprocessor.h"
#include "lineart/LineArtRegionExtractor.h"
#include "lineart/LineArtRegionModel.h"

#include <QColor>
#include <QSize>
#include <QVector>
#include <algorithm>

namespace LineArtInternal {

using LineArtConverter::Options;
using LineArtConverter::Outline;
using LineArtConverter::Result;

Result ExtractAtSide(const QImage& base, const Options& options, int side)
{
    Result result;
    const QImage image = FitToSide(base, side);

    const int width = image.width();
    const int height = image.height();
    if (width < 4 || height < 4) {
        result.error = QStringLiteral("The image is too small to trace.");
        return result;
    }
    result.imageSize = QSize(width, height);

    // 底色就一片纯色时不必往下走：切块也只会得到“找不到色块”。
    const QImage rgbImage =
        image.format() == QImage::Format_RGB32 ? image : image.convertToFormat(QImage::Format_RGB32);
    const QRgb reference = reinterpret_cast<const QRgb*>(rgbImage.constScanLine(0))[0];
    bool uniformImage = true;
    for (int y = 0; y < height && uniformImage; ++y) {
        const QRgb* line = reinterpret_cast<const QRgb*>(rgbImage.constScanLine(y));
        for (int x = 0; x < width; ++x) {
            if (qAbs(qRed(line[x]) - qRed(reference)) > 24 || qAbs(qGreen(line[x]) - qGreen(reference)) > 24 ||
                qAbs(qBlue(line[x]) - qBlue(reference)) > 24) {
                uniformImage = false;
                break;
            }
        }
    }
    if (uniformImage) {
        result.error = QStringLiteral("The image is almost all flat background; nothing is left to trace.");
        return result;
    }

    // 背景先整片扣掉：纯色底与渐变底都不会再被当成色块描一圈。
    QVector<quint8> backgroundMask = MaskBackground(image, options);
    for (const quint8 flag : backgroundMask) {
        result.backgroundPixels += flag ? 1 : 0;
    }
    // 蒙版几乎吃掉整幅（98% 以上）说明它认错了，例如整张都是柔和明暗的实拍图；
    // 这时宁可按旧口径来，也别把画面清空。
    if (result.backgroundPixels >= width * height * 49 / 50) {
        backgroundMask.clear();
        result.backgroundPixels = 0;
    }

    const RegionMap regions = BuildRegions(image, options, backgroundMask);
    result.regionCount = regions.regions.size();

    // ---- 挑出色块：去掉整张图的底色和太小的碎块 ----
    const qint64 imageArea = static_cast<qint64>(width) * height;
    QVector<int> candidates;
    candidates.reserve(regions.regions.size());
    for (int index = 0; index < regions.regions.size(); ++index) {
        const RegionData& region = regions.regions.at(index);
        const bool touchesBorder =
            region.minX <= 0 || region.minY <= 0 || region.maxX >= width - 1 || region.maxY >= height - 1;
        // 贴着画框又占了很大面积的那一块就是整张图的底色，描它的外框没有意义。
        if (touchesBorder && region.area >= imageArea / 5) {
            continue;
        }
        // 横跨整幅（或纵贯整幅）的大块通常是渐变底色被量化出来的条带，同理跳过。
        const bool spansWidth = region.minX <= 0 && region.maxX >= width - 1;
        const bool spansHeight = region.minY <= 0 && region.maxY >= height - 1;
        if ((spansWidth || spansHeight) && region.area >= imageArea / 12) {
            continue;
        }
        if (region.area < qMax(4, options.minRegionArea)) {
            continue;
        }
        candidates.append(index);
    }
    // 大色块先描、小色块后描：小细节压在共享边界上面，看起来更清楚。
    std::stable_sort(candidates.begin(), candidates.end(), [&regions](int first, int second) {
        return regions.regions.at(first).area > regions.regions.at(second).area;
    });
    // 候选色块数量必须在按 maxRegions 截断之前统计：自适应降采样拿它跟
    // adaptiveRegionLimit 比，统计晚一步就永远只会看到截断后的上限值，降采样失效。
    result.candidateCount = candidates.size();
    if (options.maxRegions > 0 && candidates.size() > options.maxRegions) {
        candidates.resize(options.maxRegions);
        result.truncated = true;
    }
    candidates.squeeze();


    for (int index : candidates) {
        const RegionData& region = regions.regions.at(index);
        const QVector<QPointF> contour = TraceContour(regions.labels, width, height, region.seed, index);
        const QVector<QPointF> points = BuildOutlinePoints(contour, region.area, options);
        if (points.isEmpty()) {
            continue;
        }

        Outline outline;
        outline.points = points;
        outline.area = region.area;
        const qint64 count = qMax<qint64>(1, region.area);
        outline.color = QColor(static_cast<int>(region.sumR / count), static_cast<int>(region.sumG / count),
                               static_cast<int>(region.sumB / count));
        result.outlines.append(outline);
    }

    if (result.outlines.isEmpty()) {
        result.error = QStringLiteral("No color blocks were found in the image.");
        return result;
    }

    result.ok = true;
    return result;
}

} // namespace LineArtInternal
