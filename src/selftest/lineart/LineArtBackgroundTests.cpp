#include "lineart/LineArtBackground.h"
#include "lineart/LineArtConverter.h"
#include "selftest/core/SelfTestContext.h"
#include "selftest/core/SelftestEntries.h"

#include <QColor>
#include <QImage>
#include <QLinearGradient>
#include <QPainter>
#include <QRadialGradient>
#include <QRectF>

namespace {

// 径向渐变底 + 白色圆 + 橙色圆角块：旧实现会沿着每圈色阶描出一轮轮同心环。
QImage GradientBackdrop()
{
    QImage image(400, 300, QImage::Format_RGB32);
    {
        QPainter painter(&image);
        QRadialGradient back(200.0, 150.0, 250.0);
        back.setColorAt(0.0, QColor(QStringLiteral("#1E293B")));
        back.setColorAt(1.0, QColor(QStringLiteral("#64748B")));
        painter.fillRect(image.rect(), back);
        painter.setPen(Qt::NoPen);
        painter.setBrush(QColor(Qt::white));
        painter.drawEllipse(QPointF(140.0, 140.0), 60.0, 60.0);
        painter.setBrush(QColor(QStringLiteral("#F59E0B")));
        painter.drawRoundedRect(QRectF(230.0, 90.0, 120.0, 90.0), 12.0, 12.0);
    }
    return image;
}

// 上浅下白的柔和渐变底：从画框算起的累计色差约 170，考验漂移上限够不够吃掉整片。
QImage SoftGradientBackdrop()
{
    QImage image(400, 300, QImage::Format_RGB32);
    image.fill(Qt::white);
    {
        QPainter painter(&image);
        QLinearGradient back(0.0, 0.0, 0.0, 150.0);
        back.setColorAt(0.0, QColor(Qt::white));
        back.setColorAt(1.0, QColor(QStringLiteral("#7FA7D0")));
        painter.fillRect(QRectF(0.0, 0.0, 400.0, 150.0), back);
        painter.setPen(Qt::NoPen);
        // 主体用实色：白底上的白圆和底色同色，扣背景时会一起被吃掉，测不出边界。
        painter.setBrush(QColor(QStringLiteral("#DC2626")));
        painter.drawEllipse(QPointF(150.0, 150.0), 60.0, 60.0);
        painter.setBrush(QColor(QStringLiteral("#F59E0B")));
        painter.drawRoundedRect(QRectF(240.0, 95.0, 120.0, 90.0), 12.0, 12.0);
    }
    return image;
}

QImage FlatBackdropWithShape()
{
    QImage image(400, 300, QImage::Format_RGB32);
    image.fill(Qt::white);
    QPainter painter(&image);
    painter.setPen(Qt::NoPen);
    painter.setBrush(QColor(QStringLiteral("#DC2626")));
    painter.drawRect(QRectF(60.0, 70.0, 160.0, 120.0));
    return image;
}

} // namespace

void selftest::RunLineArtBackgroundTests(Context& ctx)
{
    // 1) 纯色底：底色整片扣掉，只剩主体一条轮廓。
    {
        const LineArtConverter::Result result = LineArtConverter::Extract(FlatBackdropWithShape());
        const int total = result.imageSize.width() * result.imageSize.height();
        ctx.Check(result.ok && result.outlines.size() == 1,
                  QStringLiteral("A solid background traces only the subject"),
                  QStringLiteral("outlines=%1 background=%2/%3")
                      .arg(result.outlines.size())
                      .arg(result.backgroundPixels)
                      .arg(total));
        ctx.Check(result.backgroundPixels > total * 3 / 4,
                  QStringLiteral("The solid background is taken as background"),
                  QStringLiteral("background=%1 total=%2").arg(result.backgroundPixels).arg(total));
    }

    // 2) 渐变底：靠相邻色差的连续性走完整片，横带不再被逐条描出。
    {
        const LineArtConverter::Result result = LineArtConverter::Extract(GradientBackdrop());
        const int total = result.imageSize.width() * result.imageSize.height();
        ctx.Check(result.ok && result.outlines.size() <= 4,
                  QStringLiteral("A gradient no longer traces rings along its levels"),
                  QStringLiteral("outlines=%1 background=%2/%3")
                      .arg(result.outlines.size())
                      .arg(result.backgroundPixels)
                      .arg(total));
        ctx.Check(result.backgroundPixels > total / 2, QStringLiteral("Most of a gradient becomes background"),
                  QStringLiteral("background=%1 total=%2").arg(result.backgroundPixels).arg(total));
    }

    // 3) 关掉背景抑制就回到旧行为：渐变会多描出旧口径没盖住的轮廓。
    {
        LineArtConverter::Options options;
        options.suppressBackground = false;
        const LineArtConverter::Result result = LineArtConverter::Extract(GradientBackdrop(), options);
        ctx.Check(result.ok && result.backgroundPixels == 0,
                  QStringLiteral("Suppression off yields no background mask"),
                  QStringLiteral("background=%1").arg(result.backgroundPixels));
        ctx.Check(result.outlines.size() > LineArtConverter::Extract(GradientBackdrop()).outlines.size(),
                  QStringLiteral("Off, the gradient traces extra outlines"),
                  QStringLiteral("outlines=%1").arg(result.outlines.size()));
    }

    // 3b) 柔和渐变底：累计色差约 170 也要整片吃掉，不能只在深处留一条残带。
    {
        const LineArtConverter::Result result = LineArtConverter::Extract(SoftGradientBackdrop());
        ctx.Check(result.ok && result.outlines.size() == 2,
                  QStringLiteral("A soft gradient is removed whole, two subjects remain"),
                  QStringLiteral("outlines=%1 background=%2").arg(result.outlines.size()).arg(result.backgroundPixels));
    }

    // 4) 整张图就是一片底色：明确报“只剩背景”，而不是给一张空线稿。
    {
        QImage flat(200, 200, QImage::Format_RGB32);
        flat.fill(QColor(QStringLiteral("#F3F4F6")));
        const LineArtConverter::Result result = LineArtConverter::Extract(flat);
        ctx.Check(!result.ok && result.error.contains(QStringLiteral("flat background")),
                  QStringLiteral("A full background reports nothing to trace"), result.error);
    }

    // 5) 贴着画框的细小主体（底部标签条）不会被当成背景一起扣掉。
    {
        QImage image(400, 300, QImage::Format_RGB32);
        image.fill(Qt::white);
        {
            QPainter painter(&image);
            painter.setPen(Qt::NoPen);
            painter.setBrush(QColor(QStringLiteral("#2563EB")));
            painter.drawRect(QRectF(0.0, 288.0, 400.0, 12.0));
        }
        const LineArtConverter::Result result = LineArtConverter::Extract(image);
        ctx.Check(result.ok && result.outlines.size() == 1,
                  QStringLiteral("A small subject hugging the edge is not swallowed"),
                  QStringLiteral("outlines=%1 background=%2").arg(result.outlines.size()).arg(result.backgroundPixels));
    }
}
