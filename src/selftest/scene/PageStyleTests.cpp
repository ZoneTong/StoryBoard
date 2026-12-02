#include "io/ExportWriter.h"
#include "io/PageStyle.h"
#include "items/shapes/ShapeAbstractItem.h"
#include "items/shapes/ShapeFactory.h"
#include "scene/CanvasScene.h"
#include "selftest/core/SelfTestContext.h"
#include "selftest/core/SelftestEntries.h"
#include "ui/dialogs/ExportDialog.h"

#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImage>
#include <QLineEdit>
#include <QRectF>
#include <QStringList>

namespace {

// 一条带内的暗像素数量：页眉页脚是深灰字，白底上出现暗像素即说明字确实画上去了。
int DarkPixels(const QImage& image, const QRect& band)
{
    int count = 0;
    const QRect area = band.intersected(image.rect());
    for (int y = area.top(); y <= area.bottom(); ++y) {
        for (int x = area.left(); x <= area.right(); ++x) {
            if (qGray(image.pixel(x, y)) < 160) {
                ++count;
            }
        }
    }
    return count;
}

} // namespace

void selftest::RunPageStyleTests(Context& ctx)
{
    // 字号与页边随内容尺寸走：长边 800 → 20px 字、40px 上下一对页边。
    const QSize content(800, 600);
    const int fontPixel = PageDecoration::FontPixelFor(content);
    const int band = PageDecoration::BandHeightFor(content);
    ctx.Check(fontPixel == 20 && band == 40, QStringLiteral("Header size and margin scale with the content long side"),
              QStringLiteral("font=%1 band=%2").arg(fontPixel).arg(band));
    ctx.Check(PageDecoration::FontPixelFor(QSize(200, 100)) == 10 &&
                  PageDecoration::FontPixelFor(QSize(4000, 3000)) == 36,
              QStringLiteral("The font size is clamped on tiny and huge canvases"));

    PageStyle style;
    style.header = QStringLiteral("StoryBoard");
    style.pageNumbers = true;
    ctx.Check(style.Active(), QStringLiteral("A header alone enables decoration"));
    ctx.Check(PageDecoration::DecoratedSize(content, style) == QSize(800, 680),
              QStringLiteral("Decorated height = content + both margins"));
    ctx.Check(!PageStyle().Active() && PageDecoration::DecoratedSize(content, PageStyle()) == content,
              QStringLiteral("An empty style leaves the output size"));

    // 位图出口：白底纸张 + 页眉在顶部、页码在底部右侧。
    QImage source(800, 600, QImage::Format_ARGB32_Premultiplied);
    source.fill(Qt::transparent);
    const QImage decorated = PageDecoration::Decorate(source, style, 1, 3);
    ctx.Check(decorated.size() == QSize(800, 680), QStringLiteral("The bitmap gains the vertical margins"),
              QStringLiteral("%1x%2").arg(decorated.width()).arg(decorated.height()));
    ctx.Check(decorated.pixelColor(5, 5) == QColor(Qt::white),
              QStringLiteral("Header/footer turn transparent content into white paper"));
    ctx.Check(DarkPixels(decorated, QRect(0, 0, 800, 40)) > 0,
              QStringLiteral("The header paints inside the top margin band"));
    // 页脚为空时页码居中，不贴在角上。
    ctx.Check(DarkPixels(decorated, QRect(300, 640, 200, 40)) > 0,
              QStringLiteral("With no footer the page number centres in the band"));
    ctx.Check(DarkPixels(decorated, QRect(0, 640, 250, 40)) == 0,
              QStringLiteral("Centring leaves the left margin clean"));

    // 页脚有字时页码靠右，页脚文字靠左，两条互不压字。
    PageStyle filled = style;
    filled.footer = QStringLiteral("StoryBoard 2026 minutes");
    const QImage decoratedFooter = PageDecoration::Decorate(source, filled, 2, 3);
    ctx.Check(DarkPixels(decoratedFooter, QRect(0, 640, 400, 40)) > 0,
              QStringLiteral("The footer paints on the left of the bottom band"));
    ctx.Check(DarkPixels(decoratedFooter, QRect(600, 640, 200, 40)) > 0,
              QStringLiteral("With a footer the page number goes right"));
    ctx.Check(PageDecoration::Decorate(source, PageStyle(), 1, 1).size() == source.size(),
              QStringLiteral("No style, no margins"));

    // 落盘：PNG 与 SVG 都按装饰后的整页尺寸输出；不给样式时维持原尺寸。
    const QString dir = QDir(ctx.workDirectory).filePath(QStringLiteral("page-style"));
    QDir().mkpath(dir);
    QString error;
    const QString pngPath = QDir(dir).filePath(QStringLiteral("decorated.png"));
    ctx.Check(ExportWriter::WriteImage(pngPath, source, QStringLiteral("PNG"), &error, style),
              QStringLiteral("write a PNG with header and footer"), error);
    QImage reloaded(pngPath);
    ctx.Check(reloaded.size() == QSize(800, 680), QStringLiteral("The PNG height includes the margins"),
              QStringLiteral("%1x%2  err=%3").arg(reloaded.width()).arg(reloaded.height()).arg(error));

    CanvasScene scene;
    scene.ApplyCanvasSize(QSizeF(384.0, 256.0));
    const QString plainSvg = QDir(dir).filePath(QStringLiteral("plain.svg"));
    const QString styledSvg = QDir(dir).filePath(QStringLiteral("styled.svg"));
    const QRectF area(0.0, 0.0, 384.0, 256.0);
    ctx.Check(ExportWriter::WriteSvg(plainSvg, &scene, area, 1.0, -1, &error) &&
                  ExportWriter::WriteSvg(styledSvg, &scene, area, 1.0, -1, &error, style),
              QStringLiteral("Write the SVG with decoration on and off"), error);
    QFile styledFile(styledSvg);
    if (styledFile.open(QIODevice::ReadOnly | QIODevice::Text)) {
        const QString xml = QString::fromUtf8(styledFile.readAll());
        // 装饰后高度 = 256 + 2 × (384 / 40 × 2) = 256 + 2 × 20 = 296；宽高按 96 DPI 落成毫米，
        // 因此以 viewBox 的像素口径做断言。
        ctx.Check(xml.contains(QStringLiteral("viewBox=\"0 0 384 296\"")),
                  QStringLiteral("The SVG viewBox grows by the margins"), xml.left(400));
    } else {
        ctx.Check(false, QStringLiteral("The SVG file reads back"), styledSvg);
    }
    // SVG 也要接收页序：批量导出第 2 / 3 页时页脚写的是真页码，不是固定的 1 / 1。
    const QString numberedSvg = QDir(dir).filePath(QStringLiteral("numbered.svg"));
    ctx.Check(ExportWriter::WriteSvg(numberedSvg, &scene, area, 1.0, -1, &error, style, 2, 3),
              QStringLiteral("Write the SVG with a page number"), error);
    QFile numberedFile(numberedSvg);
    if (numberedFile.open(QIODevice::ReadOnly | QIODevice::Text)) {
        const QString xml = QString::fromUtf8(numberedFile.readAll());
        ctx.Check(xml.contains(QStringLiteral("2 / 3")), QStringLiteral("The SVG footer carries the real page number"),
                  xml.right(600));
    } else {
        ctx.Check(false, QStringLiteral("The numbered SVG reads back"), numberedSvg);
    }

    // 有内容的单页：内容整体下移一个页边，页眉页脚不压图。
    CanvasScene contentScene;
    contentScene.ApplyCanvasSize(QSizeF(384.0, 256.0));
    auto* rect = ShapeFactory::Create(ShapeType::RECTANGLE);
    rect->SetStyle(QColor(QStringLiteral("#DC2626")), QColor(QStringLiteral("#DC2626")), 4.0);
    rect->setPos(QPointF(32.0, 32.0));
    rect->SetContentSize(QSizeF(96.0, 64.0));
    contentScene.AttachItem(rect);
    const QImage contentImage = ExportWriter::RenderPage(&contentScene, area, 1.0);
    const QString contentPng = QDir(dir).filePath(QStringLiteral("content-decorated.png"));
    ctx.Check(ExportWriter::WriteImage(contentPng, contentImage, QStringLiteral("PNG"), &error, style, 1, 3),
              QStringLiteral("The content page writes at 1 / 3"), error);
    const QImage contentPage(contentPng);
    ctx.Check(contentPage.size() == QSize(384, 296) &&
                  contentPage.pixelColor(60, 20 + 40) == QColor(QStringLiteral("#DC2626")),
              QStringLiteral("Content shifts down one margin so the header never overlaps"));

    // 矢量 PDF：两页共用一套页边，页码自动编号，页尺寸随装饰一起变大。
    CanvasScene second;
    second.ApplyCanvasSize(QSizeF(384.0, 256.0));
    ExportWriter::VectorPage firstPage;
    firstPage.scene = &scene;
    firstPage.area = area;
    ExportWriter::VectorPage secondPage;
    secondPage.scene = &second;
    secondPage.area = area;
    const QString pdfPlain = QDir(dir).filePath(QStringLiteral("plain.pdf"));
    const QString pdfStyled = QDir(dir).filePath(QStringLiteral("styled.pdf"));
    ctx.Check(ExportWriter::WriteVectorPdf(pdfPlain, {firstPage, secondPage}, QStringLiteral("Plain"), &error),
              QStringLiteral("A plain vector PDF still writes"), error);
    ctx.Check(ExportWriter::WriteVectorPdf(pdfStyled, {firstPage, secondPage}, QStringLiteral("Styled"), &error, style),
              QStringLiteral("A vector PDF with header and page number writes"), error);
    ctx.Check(QFileInfo(pdfStyled).size() > QFileInfo(pdfPlain).size(),
              QStringLiteral("The decorated PDF is never smaller than the original"),
              QStringLiteral("%1 vs %2").arg(QFileInfo(pdfStyled).size()).arg(QFileInfo(pdfPlain).size()));

    // 弹窗：开关默认跟随传入偏好，关掉时三个输入项置灰且不参与 Options。
    ExportDialog dialog(&scene, dir, nullptr, nullptr, false, style, true);
    auto* check = dialog.findChild<QCheckBox*>(QStringLiteral("ExportDecorationCheck"));
    auto* headerEdit = dialog.findChild<QLineEdit*>(QStringLiteral("ExportHeaderEdit"));
    auto* footerEdit = dialog.findChild<QLineEdit*>(QStringLiteral("ExportFooterEdit"));
    auto* pageNumberCheck = dialog.findChild<QCheckBox*>(QStringLiteral("ExportPageNumberCheck"));
    ctx.Check(check && check->isChecked() && headerEdit && headerEdit->text() == QStringLiteral("StoryBoard"),
              QStringLiteral("The dialog brings back the header text and toggle"));
    ctx.Check(pageNumberCheck && pageNumberCheck->isChecked() && headerEdit->isEnabled() && footerEdit->isEnabled(),
              QStringLiteral("The header/footer fields work once the toggle is on"));
    ctx.Check(dialog.options().style.header == QStringLiteral("StoryBoard") && dialog.options().style.pageNumbers,
              QStringLiteral("The dialog feeds header and page number into the options"));

    // 页码勾选与页面装饰开关并排一行：同一水平中线，且在开关右侧。
    dialog.show();
    QApplication::processEvents();
    if (check && pageNumberCheck) {
        const int decorationCenterY = check->mapTo(&dialog, QPoint(0, check->height() / 2)).y();
        const int pageNumberCenterY = pageNumberCheck->mapTo(&dialog, QPoint(0, pageNumberCheck->height() / 2)).y();
        const int decorationLeft = check->mapTo(&dialog, QPoint(0, 0)).x();
        const int pageNumberLeft = pageNumberCheck->mapTo(&dialog, QPoint(0, 0)).x();
        ctx.Check(qAbs(decorationCenterY - pageNumberCenterY) <= 3 && pageNumberLeft > decorationLeft,
                  QStringLiteral("The page number box sits beside the decoration toggle"),
                  QStringLiteral("y=%1/%2 x=%3/%4")
                      .arg(decorationCenterY)
                      .arg(pageNumberCenterY)
                      .arg(decorationLeft)
                      .arg(pageNumberLeft));
    }

    if (check && headerEdit) {
        headerEdit->setText(QStringLiteral("Cover"));
        footerEdit->setText(QStringLiteral("StoryBoard 2026"));
        check->setChecked(false);
        ctx.Check(!headerEdit->isEnabled() && !dialog.options().style.Active(),
                  QStringLiteral("With decoration off the fields grey out and nothing is written"));
        check->setChecked(true);
        const PageStyle current = dialog.options().style;
        ctx.Check(current.Active() && current.header == QStringLiteral("Cover") &&
                      current.footer == QStringLiteral("StoryBoard 2026"),
                  QStringLiteral("Reopening keeps the text and the tick"));

        // 逐图层导出的是单张插图，不是页：整块装饰停用。
        auto* layerMode = dialog.findChild<QComboBox*>(QStringLiteral("ExportLayerModeCombo"));
        if (layerMode) {
            layerMode->setCurrentIndex(1);
        }
        ctx.Check(layerMode && !check->isEnabled() && !headerEdit->isEnabled(),
                  QStringLiteral("Per-layer export greys out the whole header block"));
        if (layerMode) {
            layerMode->setCurrentIndex(0);
        }
        ctx.Check(check->isEnabled() && headerEdit->isEnabled(), QStringLiteral("Merging again re-enables it"));
    }
}
