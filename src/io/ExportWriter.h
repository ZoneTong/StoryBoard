#pragma once

#include <QImage>
#include <QList>
#include <QRectF>
#include <QString>

class CanvasScene;

// 导出落盘：把画布渲染成位图，再按格式写成 PNG / JPEG 单文件、PDF 多页文档或 SVG 矢量图。
// 只负责渲染与写盘，路径策略、设置回写与状态栏提示仍归 ImportExportController。
class ExportWriter {
  public:
    // 矢量 PDF 的一页：场景 + 导出范围 + 比例 + 图层（-1 表示合并可见图层）。
    struct VectorPage {
        CanvasScene* scene = nullptr;
        QRectF area;
        qreal scale = 1.0;
        int layerId = -1;
    };

    // 渲染一页；layerId 为负时合并全部可见图层。失败（场景为空或区域无效）返回空图。
    static QImage RenderPage(CanvasScene* scene, const QRectF& area, qreal scale, int layerId = -1);
    // JPEG / PDF 不保留透明通道：导出前把透明区域合成到白底上，避免透出黑色。
    static QImage OnWhite(const QImage& source);
    static bool WriteImage(const QString& path, const QImage& image, const QString& format, QString* errorOut);
    // 矢量 PDF：同样的多页口径，但每页直接画图元路径与文字，放大不糊。
    static bool WriteVectorPdf(const QString& path, const QList<VectorPage>& pages, const QString& title,
                               QString* errorOut);
    // SVG 矢量图：单页，坐标按 96 DPI 的像素口径写出，便于再编辑或贴进文档。
    static bool WriteSvg(const QString& path, CanvasScene* scene, const QRectF& area, qreal scale, int layerId,
                         QString* errorOut);
};
