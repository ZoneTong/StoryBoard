#pragma once

#include <QColor>
#include <QImage>
#include <QPointF>
#include <QSize>
#include <QString>
#include <QVector>

// 把图片按量化后的色块切开，再描出每个色块的轮廓，供“导入图片线稿化”生成笔画图元。
// 处理流程：限制尺寸 → 颜色量化取主色 → 8 邻域连通域切块 → 逐块边界跟踪 → RDP 简化。
namespace LineArtConverter {

struct Options {
    // 处理时图像长边上限。太小会丢细节，太大会变慢。
    int maxProcessingSide = 900;
    // 每个通道的量化级数（2~64）。级数越少，越容易把相近颜色并成同一块。
    int colorLevels = 6;
    // 保留的主色数量。超出这个数量的零碎颜色会归到最接近的主色。
    int maxPaletteColors = 24;
    // 颜色距离小于该值（RGB 欧氏距离）的颜色格子会并进同一个主色，
    // 用来吃掉抗锯齿和细微色差，避免同一个色块被切成一圈圈的过渡带。
    // 调小能让颜色接近底色的小道具独立成块，代价是过渡带可能重新出现。
    qreal paletteMergeDistance = 48.0;
    // 小于该像素面积的色块不描边（按处理尺度统计）。
    int minRegionArea = 12;
    // 相邻色块的颜色近似度：两块空间相邻的色块，平均颜色距离小于该值时视为同一种
    // 颜色的碎块，并成同一个色块再描外轮廓。0 表示不合并。
    // 它和 paletteMergeDistance 的区别：后者合并的是“同一种颜色”，会把挨在一起的
    // 相近颜色直接并进同一个主色；前者发生在连通域之后，只动空间上相邻的碎块，
    // 因此可以放心把 paletteMergeDistance 调小来保住小道具，再用这里消除碎线。
    qreal adjacentMergeDistance = 48.0;
    // 最多描多少个色块。0（默认）表示不设上限，图里有多少块就描多少块；
    // 只在调用方显式给出正数时才截断，并在 Result::truncated 里报告。
    int maxRegions = 0;
    // 色块过多时自动降低处理尺寸：候选色块数量超过 adaptiveRegionLimit 时，
    // 按 sqrt(阈值/数量) 缩小处理长边重算，笔画数量被压住，但整块区域不会像截断那样消失。
    // 默认开启，用户可在参数对话框里取消勾选。
    bool adaptiveDownscale = true;
    // 触发自适应降采样的候选色块数量阈值。
    int adaptiveRegionLimit = 2000;
    // 降采样后处理长边的下限，缩得太狠会把结构一起糊掉。
    int minAdaptiveSide = 320;
    // 背景抑制：从画框边界向内按颜色连续性泛洪，纯色与渐变底色会整片被认成背景，
    // 这些像素不进入切块，也就不会被描成一圈外框。关掉即回到只看面积与贴边的旧行为。
    bool suppressBackground = true;
    // 泛洪时相邻像素允许的颜色台阶（RGB 欧氏距离）。平滑渐变的每像素变化远小于它，
    // 留一点余量还能吃掉 JPEG 噪点。
    qreal backgroundStepTolerance = 10.0;
    // 从画框算起允许累计的颜色漂移。浅底压到中灰约 170，200 能整片吃掉又不至于
    // 顺着硬边泛进主体；真要吃掉九成以上时整块蒙版会被丢掉，回落旧口径。
    qreal backgroundDriftTolerance = 200.0;
    // 轮廓简化容差（处理尺度像素）。线稿按折线绘制，容差留小一点，圆弧才不像多边形；
    // 太小的话像素阶梯又会被当成真实拐点留下来。
    qreal simplifyTolerance = 0.6;
    // 抗锯齿产生的极细条带（平均宽度小于该像素值）不描边，避免沿着色块描出一圈细环。
    qreal minRegionThickness = 1.0;
    // 生成笔画的线宽（场景坐标）。按需求固定为 1，不能再粗。
    qreal strokeWidth = 1.0;
};

struct Outline {
    // 处理尺度下的像素坐标；闭合轮廓的首尾点相同。
    QVector<QPointF> points;
    // 该色块的平均颜色，用作笔画颜色。
    QColor color;
    int area = 0;
};

struct Result {
    bool ok = false;
    // ok 为 false 时的原因（英文源串，交给调用方翻译）。
    QString error;
    // 处理尺度下的图像尺寸，调用方据此换算到场景坐标。
    QSize imageSize;
    QVector<Outline> outlines;
    // 识别到的色块数量（含被当作背景跳过的整片底色）。
    int regionCount = 0;
    // 只有显式设置了 maxRegions 上限且真的截断时才为 true。
    bool truncated = false;
    // 候选色块数量（截断之前），用于判断是否触发了自适应降采样。
    int candidateCount = 0;
    // 被认成背景、未参与切块的像素数（处理尺度）。
    int backgroundPixels = 0;
};

Result Extract(const QImage& image, const Options& options = Options());

} // namespace LineArtConverter
