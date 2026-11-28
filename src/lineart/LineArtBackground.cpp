#include "lineart/LineArtBackground.h"

#include <QHash>
#include <QtGlobal>
#include <QtMath>

namespace {

// 两个像素的 RGB 欧氏距离（与调色板合并用的是同一把尺子）。
qreal ColorDistance(QRgb first, QRgb second)
{
    const qreal dr = qRed(first) - qRed(second);
    const qreal dg = qGreen(first) - qGreen(second);
    const qreal db = qBlue(first) - qBlue(second);
    return qSqrt(dr * dr + dg * dg + db * db);
}

} // namespace

QVector<quint8> LineArtInternal::MaskBackground(const QImage& image, const LineArtConverter::Options& options)
{
    if (!options.suppressBackground) {
        return {};
    }

    const int width = image.width();
    const int height = image.height();
    if (width < 3 || height < 3) {
        return {};
    }
    const QImage rgb = image.format() == QImage::Format_RGB32 ? image : image.convertToFormat(QImage::Format_RGB32);

    const int total = width * height;
    const qreal stepLimit = qMax<qreal>(1.0, options.backgroundStepTolerance);
    const qreal driftLimit = qMax<qreal>(stepLimit, options.backgroundDriftTolerance);

    QVector<int> label(total, -1);
    QVector<qreal> drift(total, 0.0);
    QVector<int> queue;
    queue.reserve(total);

    // ---- 种子：画框一圈，按边框顺序给“相邻且色差小”的一段编同一个组 ----
    // 渐变底在画框上是一段连续变化的颜色，会被并成一个种子组；主体色与底色之间的
    // 硬跳变会切开编号，贴着边框的小主体因此不会和底色混成一团。
    QVector<int> perimeter;
    perimeter.reserve(2 * width + 2 * height);
    for (int x = 0; x < width; ++x) {
        perimeter.append(x);
    }
    for (int y = 1; y < height; ++y) {
        perimeter.append(y * width + width - 1);
    }
    if (height > 1) {
        for (int x = width - 2; x >= 0; --x) {
            perimeter.append((height - 1) * width + x);
        }
    }
    for (int y = height - 2; y >= 1; --y) {
        perimeter.append(y * width);
    }

    QVector<int> parent;
    auto findRoot = [&parent](int value) {
        while (parent.at(value) != value) {
            parent[value] = parent.at(parent.at(value));
            value = parent.at(value);
        }
        return value;
    };
    for (int i = 0; i < perimeter.size(); ++i) {
        const int index = perimeter.at(i);
        const int x = index % width;
        const int y = index / width;
        const QRgb colour = reinterpret_cast<const QRgb*>(rgb.constScanLine(y))[x];
        int group = -1;
        if (i > 0) {
            const int previous = perimeter.at(i - 1);
            const QRgb previousColour =
                reinterpret_cast<const QRgb*>(rgb.constScanLine(previous / width))[previous % width];
            if (ColorDistance(colour, previousColour) <= stepLimit) {
                group = findRoot(label.at(previous));
            }
        }
        if (group < 0) {
            group = parent.size();
            parent.append(group);
        }
        label[index] = group;
        queue.append(index);
    }

    // 按队列顺序扩散：每一步只跨“色差不超过一个台阶”的边，累计漂移超过上限就停，
    // 渐变能一路走到底，主体边缘的硬跳变会直接拦住。
    int head = 0;
    while (head < queue.size()) {
        const int index = queue.at(head++);
        const int x = index % width;
        const int y = index / width;
        const QRgb source = reinterpret_cast<const QRgb*>(rgb.constScanLine(y))[x];
        const qreal sourceDrift = drift.at(index);

        const int neighbours[4] = {x > 0 ? index - 1 : -1, x + 1 < width ? index + 1 : -1, y > 0 ? index - width : -1,
                                   y + 1 < height ? index + width : -1};
        for (int k = 0; k < 4; ++k) {
            const int neighbour = neighbours[k];
            if (neighbour < 0) {
                continue;
            }
            const QRgb colour = reinterpret_cast<const QRgb*>(rgb.constScanLine(neighbour / width))[neighbour % width];
            if (label.at(neighbour) >= 0) {
                // 两组在图中间碰上：说明它们本是同一片底色，合并编号。
                if (ColorDistance(source, colour) <= stepLimit) {
                    const int first = findRoot(label.at(index));
                    const int second = findRoot(label.at(neighbour));
                    if (first != second) {
                        parent[second] = first;
                    }
                }
                continue;
            }
            const qreal delta = ColorDistance(source, colour);
            if (delta > stepLimit) {
                continue;
            }
            const qreal next = sourceDrift + delta;
            if (next > driftLimit) {
                continue;
            }
            label[neighbour] = label.at(index);
            drift[neighbour] = next;
            queue.append(neighbour);
        }
    }

    // ---- 按种子组统计：只有成规模的平整底色才算背景 ----
    // 贴边的小色块（比如图片底部一条标签）不该被吞掉；被主体切开的同一底色每块都不大，
    // 但与最大那块颜色一致，仍按背景处理。
    QHash<int, int> rootToSlot;
    QVector<int> areas;
    QVector<qint64> sumR;
    QVector<qint64> sumG;
    QVector<qint64> sumB;
    for (int index = 0; index < total; ++index) {
        if (label.at(index) < 0) {
            continue;
        }
        const int root = findRoot(label.at(index));
        int slot = rootToSlot.value(root, -1);
        if (slot < 0) {
            slot = areas.size();
            rootToSlot.insert(root, slot);
            areas.append(0);
            sumR.append(0);
            sumG.append(0);
            sumB.append(0);
        }
        const int x = index % width;
        const int y = index / width;
        const QRgb colour = reinterpret_cast<const QRgb*>(rgb.constScanLine(y))[x];
        areas[slot] += 1;
        sumR[slot] += qRed(colour);
        sumG[slot] += qGreen(colour);
        sumB[slot] += qBlue(colour);
    }

    QVector<quint8> mask(total, 0);
    if (areas.isEmpty()) {
        return mask;
    }
    int largest = 0;
    for (int slot = 1; slot < areas.size(); ++slot) {
        if (areas.at(slot) > areas.at(largest)) {
            largest = slot;
        }
    }
    const qint64 largestCount = qMax<qint64>(1, areas.at(largest));
    const QRgb reference =
        qRgb(static_cast<int>(sumR.at(largest) / largestCount), static_cast<int>(sumG.at(largest) / largestCount),
             static_cast<int>(sumB.at(largest) / largestCount));
    const int minArea = qMax(64, total * 8 / 100);
    const qreal sameColorLimit = qMax<qreal>(1.0, options.paletteMergeDistance);

    QVector<quint8> keepSlot(areas.size(), 0);
    for (int slot = 0; slot < areas.size(); ++slot) {
        const qint64 count = qMax<qint64>(1, areas.at(slot));
        const QRgb mean = qRgb(static_cast<int>(sumR.at(slot) / count), static_cast<int>(sumG.at(slot) / count),
                               static_cast<int>(sumB.at(slot) / count));
        if (areas.at(slot) >= minArea || ColorDistance(mean, reference) <= sameColorLimit) {
            keepSlot[slot] = 1;
        }
    }
    for (int index = 0; index < total; ++index) {
        if (label.at(index) < 0) {
            continue;
        }
        const int slot = rootToSlot.value(findRoot(label.at(index)), -1);
        if (slot >= 0 && keepSlot.at(slot)) {
            mask[index] = 1;
        }
    }
    return mask;
}
