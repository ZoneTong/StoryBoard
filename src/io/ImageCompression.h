#pragma once

#include <QPixmap>
#include <QSize>
#include <QSizeF>

// 需求 16：画布内嵌图片按「显示尺寸的 2 倍」落盘。
// 插入原图常是 4000px 级照片，而画布上只画 900px 宽，文件里却存满分辨率；
// 按显示尺寸定上限后，文件体积随显示面积而不是原始像素增长。
// 只缩像素、不改编码格式（仍是 PNG），所以反复保存不会像转码 JPEG 那样逐代掉画质。
namespace ImageCompression {

// 显示尺寸的倍数：1× 导出与高分屏显示都够用；导出比例超过 2× 时由导出端插值放大。
constexpr qreal SUPERSAMPLE = 2.0;

// 单边上限，避免小画布上的超大图把文件撑爆。
constexpr int MAX_STORED_SIDE = 4096;

// 源图按显示尺寸算出应存的分辨率；不需要缩时原样返回。
QSize TargetSize(const QSize& source, const QSizeF& displaySize);

// 按 TargetSize 缩小图片；displaySize 无效时只应用单边上限。
QPixmap FitForDisplay(const QPixmap& image, const QSizeF& displaySize);

} // namespace ImageCompression
