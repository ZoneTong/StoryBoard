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

} // namespace

QRectF ExportWriter::VectorPageContentRect(const QSizeF& innerSize, const QSizeF& pagePixels)
{
    if (innerSize.isEmpty() || pagePixels.isEmpty()) {
        return QRectF();
    }
    // 多页共用最大的页尺寸，但每页内容必须按自身范围原始像素居中，不能放大去填满
    // 最大的那一页；否则同一份 PDF 里，较小内容页上的同尺寸图元会被放大。
    QRectF target(QPointF(0.0, 0.0), pagePixels);
    target.moveCenter(QRectF(QPointF(0.0, 0.0), innerSize).center());
    return target;
}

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

bool ExportWriter::WriteImage(const QString& path, const QImage& image, const QString& format, QString* errorOut,
                              const PageStyle& style, int index, int total)
{
    // 页眉页脚属于纸张：加页边后一律白底，PNG 也不再保留透明边。
    const QImage output = PageDecoration::Decorate(image, style, index, total);
    if (output.isNull()) {
        if (errorOut) {
            *errorOut = QCoreApplication::translate("ExportWriter", "Nothing to export.");
        }
        return false;
    }
    QImageWriter writer(path, format == QStringLiteral("JPEG") ? "JPEG" : "PNG");
    if (format == QStringLiteral("JPEG")) {
        writer.setQuality(92);
    }
    if (writer.write(output)) {
        return true;
    }
    if (errorOut) {
        *errorOut = writer.errorString();
    }
    return false;
}

bool ExportWriter::WriteVectorPdf(const QString& path, const QList<VectorPage>& pages, const QString& title,
                                  QString* errorOut, const PageStyle& style)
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

    // 装饰按最大那页的字号算，所有页共用同一条页边高度，整本看起来才整齐。
    const int band = style.Active() ? PageDecoration::BandHeightFor(pageSize) : 0;
    const QSize pageSizeWithBand(pageSize.width(), pageSize.height() + band * 2);

    bool success = false;
    {
        QPdfWriter writer(path);
        writer.setResolution(PDF_RESOLUTION);
        writer.setTitle(title);
        writer.setCreator(QStringLiteral("StoryBoard"));
        writer.setPageMargins(QMarginsF(0.0, 0.0, 0.0, 0.0), QPageLayout::Point);
        const qreal widthPoints = pageSizeWithBand.width() * POINTS_PER_INCH / PDF_RESOLUTION;
        const qreal heightPoints = pageSizeWithBand.height() * POINTS_PER_INCH / PDF_RESOLUTION;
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
                const QSizeF inner(target.width() - band * 2, target.height() - band * 2);
                const QSizeF pagePixels = QSizeF(PixelSizeFor(page.area, page.scale));
                if (pagePixels.isEmpty()) {
                    continue;
                }
                QRectF rect = VectorPageContentRect(inner, pagePixels);
                rect.translate(band, band);
                page.scene->RenderVector(&painter, page.area, rect, page.layerId);
                PageDecoration::Paint(&painter, QRectF(QPointF(0.0, 0.0), target), rect, style, i + 1, pages.size());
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
                            QString* errorOut, const PageStyle& style, int index, int total)
{
    const QSize contentSize = PixelSizeFor(area, scale);
    const QSize pixelSize = PageDecoration::DecoratedSize(contentSize, style);
    if (!scene || contentSize.isEmpty()) {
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
    const int band = style.Active() ? PageDecoration::BandHeightFor(contentSize) : 0;
    const QRectF contentRect(QPointF(0.0, band), QSizeF(contentSize));
    scene->RenderVector(&painter, area, contentRect, layerId);
    PageDecoration::Paint(&painter, QRectF(QPointF(0.0, 0.0), QSizeF(pixelSize)), contentRect, style, index, total);
    painter.end();

    if (QFileInfo(path).size() <= 0) {
        if (errorOut) {
            *errorOut = QCoreApplication::translate("ExportWriter", "Failed to write the SVG file.");
        }
        return false;
    }
    return true;
}
