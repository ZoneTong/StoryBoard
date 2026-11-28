#pragma once

#include <QImage>
#include <QList>
#include <QRectF>
#include <QString>

class CanvasScene;

// 导出落盘：把画布渲染成位图，再按格式写成 PNG / JPEG 单文件或 PDF 多页文档。
// 只负责渲染与写盘，路径策略、设置回写与状态栏提示仍归 ImportExportController。
class ExportWriter {
  public:
    // 渲染一页；layerId 为负时合并全部可见图层。失败（场景为空或区域无效）返回空图。
    static QImage RenderPage(CanvasScene* scene, const QRectF& area, qreal scale, int layerId = -1);
    // JPEG / PDF 不保留透明通道：导出前把透明区域合成到白底上，避免透出黑色。
    static QImage OnWhite(const QImage& source);
    static bool WriteImage(const QString& path, const QImage& image, const QString& format, QString* errorOut);
    // 多页 PDF：页尺寸取各页位图的最大宽高，每页图等比缩放后居中，不裁剪也不拉伸。
    static bool WritePdf(const QString& path, const QList<QImage>& pages, const QString& title, QString* errorOut);
};
