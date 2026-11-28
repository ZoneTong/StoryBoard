#pragma once

#include "lineart/LineArtConverter.h"

#include <QImage>
#include <QVector>

namespace LineArtInternal {

// 从画框边界向内做一次颜色连续泛洪，返回逐像素背景标记（1 = 背景，0 = 主体）。
// 纯色底会被整片吃掉；渐变底靠“相邻像素色差小”逐级走进去，不需要知道渐变方向。
// 关掉背景抑制或图像过小时返回空表，调用方按“没有蒙版”处理。
QVector<quint8> MaskBackground(const QImage& image, const LineArtConverter::Options& options);

} // namespace LineArtInternal
