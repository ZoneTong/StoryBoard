#include "io/ExportWriter.h"

#include "scene/CanvasScene.h"

#include <QCoreApplication>
#include <QFileInfo>
#include <QImageWriter>
#include <QMarginsF>
#include <QPageLayout>
#include <QPageSize>
#include <QPainter>
#include <QPdfWriter>

namespace {

// PDF 按 96 DPI 落页：位图 1px 对应 0.75pt，页尺寸换算与既有单页导出一致。
constexpr int PDF_RESOLUTION = 96;
constexpr qreal POINTS_PER_INCH = 72.0;

QSize PdfPageSize(const QList<QImage>& pages)
{
    QSize size;
    for (const QImage& page : pages) {
        size.setWidth(qMax(size.width(), page.width()));
        size.setHeight(qMax(size.height(), page.height()));
    }
    return size;
}

QRectF FitRectCentered(const QSizeF& pageSize, const QSizeF& imageSize)
{
    if (pageSize.isEmpty() || imageSize.isEmpty()) {
        return QRectF();
    }
    const qreal factor = qMin(pageSize.width() / imageSize.width(), pageSize.height() / imageSize.height());
    QRectF target(QPointF(0.0, 0.0), imageSize * factor);
    target.moveCenter(QRectF(QPointF(0.0, 0.0), pageSize).center());
    return target;
}

} // namespace

QImage ExportWriter::RenderPage(CanvasScene* scene, const QRectF& area, qreal scale, int layerId)
{
    if (!scene || area.isEmpty()) {
        return QImage();
    }
    return layerId >= 0 ? scene->RenderLayerImage(area, scale, layerId) : scene->RenderImage(area, scale);
}

QImage ExportWriter::OnWhite(const QImage& source)
{
    if (source.isNull()) {
        return source;
    }
    QImage result(source.size(), QImage::Format_ARGB32_Premultiplied);
    result.fill(Qt::white);
    QPainter painter(&result);
    painter.drawImage(QPointF(0.0, 0.0), source);
    painter.end();
    return result;
}

bool ExportWriter::WriteImage(const QString& path, const QImage& image, const QString& format, QString* errorOut)
{
    if (image.isNull()) {
        if (errorOut) {
            *errorOut = QCoreApplication::translate("ExportWriter", "Nothing to export.");
        }
        return false;
    }
    QImageWriter writer(path, format == QStringLiteral("JPEG") ? "JPEG" : "PNG");
    if (format == QStringLiteral("JPEG")) {
        writer.setQuality(92);
    }
    if (writer.write(image)) {
        return true;
    }
    if (errorOut) {
        *errorOut = writer.errorString();
    }
    return false;
}

bool ExportWriter::WritePdf(const QString& path, const QList<QImage>& pages, const QString& title, QString* errorOut)
{
    if (pages.isEmpty()) {
        if (errorOut) {
            *errorOut = QCoreApplication::translate("ExportWriter", "Nothing to export.");
        }
        return false;
    }

    const QSize pageSize = PdfPageSize(pages);
    if (pageSize.isEmpty()) {
        if (errorOut) {
            *errorOut = QCoreApplication::translate("ExportWriter", "Nothing to export.");
        }
        return false;
    }

    bool success = false;
    {
        QPdfWriter writer(path);
        writer.setResolution(PDF_RESOLUTION);
        writer.setTitle(title);
        writer.setCreator(QStringLiteral("StoryBoard"));
        writer.setPageMargins(QMarginsF(0.0, 0.0, 0.0, 0.0), QPageLayout::Point);
        const qreal widthPoints = pageSize.width() * POINTS_PER_INCH / PDF_RESOLUTION;
        const qreal heightPoints = pageSize.height() * POINTS_PER_INCH / PDF_RESOLUTION;
        writer.setPageSize(QPageSize(QSizeF(widthPoints, heightPoints), QPageSize::Point, QStringLiteral("StoryBoard"),
                                     QPageSize::ExactMatch));

        QPainter painter(&writer);
        if (painter.isActive()) {
            painter.setRenderHint(QPainter::SmoothPixmapTransform, true);
            // 页尺寸统一取最大的那页，其余页等比居中，不裁剪也不拉伸；后加页沿用同一页尺寸。
            for (int i = 0; i < pages.size(); ++i) {
                if (i > 0) {
                    writer.newPage();
                }
                const QSizeF target(QSizeF(writer.width(), writer.height()));
                const QRectF rect = FitRectCentered(target, QSizeF(pages.at(i).size()));
                painter.drawImage(rect, pages.at(i), QRectF(pages.at(i).rect()));
            }
            painter.end();
            success = true;
        } else if (errorOut) {
            *errorOut = QCoreApplication::translate("ExportWriter", "Could not create the PDF output.");
        }
    }

    if (success && QFileInfo(path).size() <= 0) {
        success = false;
        if (errorOut) {
            *errorOut = QCoreApplication::translate("ExportWriter", "Failed to write the PDF file.");
        }
    }
    return success;
}
