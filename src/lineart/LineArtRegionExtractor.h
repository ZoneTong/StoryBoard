#pragma once

#include "lineart/LineArtConverter.h"
#include "lineart/LineArtRegionModel.h"

#include <QImage>

namespace LineArtInternal {

// 颜色量化取主色 → 8 邻域连通域切块 → 相邻近似色块合并。
// 输入必须是 RGB32 图像；返回逐像素标签与每个色块的统计信息。
// backgroundMask 非空时，标 1 的像素不参与切块（标签保持 -1），背景因此不再产生轮廓。
RegionMap BuildRegions(const QImage& image, const LineArtConverter::Options& options,
                       const QVector<quint8>& backgroundMask = {});

} // namespace LineArtInternal
