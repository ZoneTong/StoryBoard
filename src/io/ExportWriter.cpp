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
#include <QSvgGenerator>
#include <QtMath>

namespace {

// PDF 按 96 DPI 落页：位图 1px 对应 0.75pt，页尺寸换算与既有单页导出一致。
constexpr int PDF_RESOLUTION = 96;
constexpr qreal POINTS_PER_INCH = 72.0;

// 导出画布的像素口径：范围 × 比例，超过长边上限时等比缩小，与位图渲染同一套限制。
QSize PixelSizeFor(const QRectF& area, qreal scale)
{
    if (area.isEmpty() || scale <= 0.0) {
        return QSize();
    }
    QSizeF pixelSize(area.width() * scale, area.height() * scale);
    constexpr qreal MAX_SIDE = 12000.0;
    if (pixelSize.width() > MAX_SIDE || pixelSize.height() > MAX_SIDE) {
        const qreal factor = qMin(MAX_SIDE / pixelSize.width(), MAX_SIDE / pixelSize.height());
        pixelSize *= factor;
    }
    return QSize(qMax(1, qCeil(pixelSize.width())), qMax(1, qCeil(pixelSize.height())));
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

bool ExportWriter::WriteVectorPdf(const QString& path, const QList<VectorPage>& pages, const QString& title,
                                  QString* errorOut)
{
    QSize pageSize;
    for (const VectorPage& page : pages) {
        const QSize pixelSize = PixelSizeFor(page.area, page.scale);
        pageSize.setWidth(qMax(pageSize.width(), pixelSize.width()));
        pageSize.setHeight(qMax(pageSize.height(), pixelSize.height()));
    }
    if (pages.isEmpty() || pageSize.isEmpty()) {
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
            // 页尺寸统一取最大的那页，其余页等比居中；每页直接画路径与文字，不经过位图。
            for (int i = 0; i < pages.size(); ++i) {
                if (i > 0) {
                    writer.newPage();
                }
                const VectorPage& page = pages.at(i);
                const QSizeF target(QSizeF(writer.width(), writer.height()));
                const QSizeF pagePixels = QSizeF(page.area.size()) * page.scale;
                const QRectF rect = FitRectCentered(target, pagePixels);
                page.scene->RenderVector(&painter, page.area, rect, page.layerId);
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

bool ExportWriter::WriteSvg(const QString& path, CanvasScene* scene, const QRectF& area, qreal scale, int layerId,
                            QString* errorOut)
{
    const QSize pixelSize = PixelSizeFor(area, scale);
    if (!scene || pixelSize.isEmpty()) {
        if (errorOut) {
            *errorOut = QCoreApplication::translate("ExportWriter", "Nothing to export.");
        }
        return false;
    }

    QSvgGenerator generator;
    generator.setFileName(path);
    generator.setSize(pixelSize);
    generator.setViewBox(QRect(QPoint(0, 0), pixelSize));
    generator.setResolution(PDF_RESOLUTION);
    generator.setTitle(QStringLiteral("StoryBoard Canvas"));
    generator.setDescription(QStringLiteral("StoryBoard"));

    QPainter painter(&generator);
    if (!painter.isActive()) {
        if (errorOut) {
            *errorOut = QCoreApplication::translate("ExportWriter", "Could not create the SVG output.");
        }
        return false;
    }
    scene->RenderVector(&painter, area, QRectF(QPointF(0.0, 0.0), QSizeF(pixelSize)), layerId);
    painter.end();

    if (QFileInfo(path).size() <= 0) {
        if (errorOut) {
            *errorOut = QCoreApplication::translate("ExportWriter", "Failed to write the SVG file.");
        }
        return false;
    }
    return true;
}
