#include "io/PageStyle.h"

#include <QFont>
#include <QFontMetrics>
#include <QPainter>
#include <QRectF>
#include <QtMath>

namespace {

const QColor TEXT_COLOR(58, 63, 71);

QFont DecorationFont(int pixelSize, bool bold)
{
    QFont font;
    font.setPixelSize(qMax(6, pixelSize));
    font.setBold(bold);
    return font;
}

} // namespace

int PageDecoration::FontPixelFor(const QSize& content)
{
    if (!content.isValid() || content.isEmpty()) {
        return 12;
    }
    return qBound(10, qRound(qMax(content.width(), content.height()) / 40.0), 36);
}

int PageDecoration::BandHeightFor(const QSize& content)
{
    return FontPixelFor(content) * 2;
}

QSize PageDecoration::DecoratedSize(const QSize& content, const PageStyle& style)
{
    if (content.isEmpty() || !style.Active()) {
        return content;
    }
    const int band = BandHeightFor(content);
    return QSize(content.width(), content.height() + band * 2);
}

void PageDecoration::Paint(QPainter* painter, const QRectF& page, const QRectF& content, const PageStyle& style,
                           int index, int total)
{
    if (!painter || !style.Active() || page.isEmpty() || content.isEmpty()) {
        return;
    }
    const int fontPixel = FontPixelFor(content.size().toSize());
    const QRectF topBand(page.left(), page.top(), page.width(), content.top() - page.top());
    const QRectF bottomBand(page.left(), content.bottom(), page.width(), page.bottom() - content.bottom());
    painter->save();
    painter->setPen(TEXT_COLOR);

    const QString header = style.header.trimmed();
    if (!header.isEmpty() && topBand.height() > 0.0) {
        const QFont font = DecorationFont(fontPixel, true);
        painter->setFont(font);
        const QString text = QFontMetricsF(font).elidedText(header, Qt::ElideRight, content.width());
        painter->drawText(QRectF(topBand.left(), topBand.top(), topBand.width(), topBand.height()),
                          Qt::AlignHCenter | Qt::AlignVCenter, text);
    }

    const QString footer = style.footer.trimmed();
    const QFont footerFont = DecorationFont(fontPixel, false);
    painter->setFont(footerFont);
    if (!footer.isEmpty() && bottomBand.height() > 0.0) {
        const QString text = QFontMetricsF(footerFont).elidedText(footer, Qt::ElideRight, content.width());
        painter->drawText(QRectF(bottomBand.left(), bottomBand.top(), bottomBand.width(), bottomBand.height()),
                          Qt::AlignLeft | Qt::AlignVCenter, text);
    }

    if (style.pageNumbers) {
        const QString numberText = QStringLiteral("%1 / %2").arg(qMax(1, index)).arg(qMax(1, total));
        // 页脚有字时页码靠右，页脚为空时居中，避免孤零零的数字贴在角落。
        const Qt::Alignment alignment = footer.isEmpty() ? Qt::AlignHCenter : Qt::AlignRight;
        painter->drawText(QRectF(bottomBand.left(), bottomBand.top(), bottomBand.width(), bottomBand.height()),
                          alignment | Qt::AlignVCenter, numberText);
    }
    painter->restore();
}

QImage PageDecoration::Decorate(const QImage& content, const PageStyle& style, int index, int total)
{
    if (content.isNull() || !style.Active()) {
        return content;
    }
    const int band = BandHeightFor(content.size());
    QImage page(content.width(), content.height() + band * 2, QImage::Format_ARGB32_Premultiplied);
    // 页眉页脚属于「纸张」，一律铺白底；内容自带的透明区域也会因为有了纸面而看得清。
    page.fill(Qt::white);
    {
        QPainter painter(&page);
        painter.drawImage(QPointF(0.0, band), content);
    }
    {
        QPainter painter(&page);
        const QRectF pageRect(QPointF(0.0, 0.0), QSizeF(page.size()));
        const QRectF contentRect(QPointF(0.0, band), QSizeF(content.size()));
        Paint(&painter, pageRect, contentRect, style, index, total);
    }
    return page;
}
