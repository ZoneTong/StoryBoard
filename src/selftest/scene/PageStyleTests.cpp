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
    ctx.Check(fontPixel == 20 && band == 40, QStringLiteral("页眉字号与页边按内容长边比例换算"),
              QStringLiteral("font=%1 band=%2").arg(fontPixel).arg(band));
    ctx.Check(PageDecoration::FontPixelFor(QSize(200, 100)) == 10 &&
                  PageDecoration::FontPixelFor(QSize(4000, 3000)) == 36,
              QStringLiteral("字号在极小图与巨幅图上都被夹住上下限"));

    PageStyle style;
    style.header = QStringLiteral("StoryBoard");
    style.pageNumbers = true;
    ctx.Check(style.Active(), QStringLiteral("只填页眉也算启用装饰"));
    ctx.Check(PageDecoration::DecoratedSize(content, style) == QSize(800, 680),
              QStringLiteral("装饰后高度 = 内容 + 上下两条页边"));
    ctx.Check(!PageStyle().Active() && PageDecoration::DecoratedSize(content, PageStyle()) == content,
              QStringLiteral("空样式不改变出图尺寸"));

    // 位图出口：白底纸张 + 页眉在顶部、页码在底部右侧。
    QImage source(800, 600, QImage::Format_ARGB32_Premultiplied);
    source.fill(Qt::transparent);
    const QImage decorated = PageDecoration::Decorate(source, style, 1, 3);
    ctx.Check(decorated.size() == QSize(800, 680), QStringLiteral("位图装饰后加出上下页边"),
              QStringLiteral("%1x%2").arg(decorated.width()).arg(decorated.height()));
    ctx.Check(decorated.pixelColor(5, 5) == QColor(Qt::white), QStringLiteral("页眉页脚把透明内容铺成白底纸张"));
    ctx.Check(DarkPixels(decorated, QRect(0, 0, 800, 40)) > 0, QStringLiteral("页眉字画在顶部页边带内"));
    // 页脚为空时页码居中，不贴在角上。
    ctx.Check(DarkPixels(decorated, QRect(300, 640, 200, 40)) > 0, QStringLiteral("页脚为空时页码居中写在页边带"));
    ctx.Check(DarkPixels(decorated, QRect(0, 640, 250, 40)) == 0, QStringLiteral("页码居中时左侧页边保持干净"));

    // 页脚有字时页码靠右，页脚文字靠左，两条互不压字。
    PageStyle filled = style;
    filled.footer = QStringLiteral("StoryBoard 2026 会议纪要");
    const QImage decoratedFooter = PageDecoration::Decorate(source, filled, 2, 3);
    ctx.Check(DarkPixels(decoratedFooter, QRect(0, 640, 400, 40)) > 0, QStringLiteral("页脚文字画在底部页边带左侧"));
    ctx.Check(DarkPixels(decoratedFooter, QRect(600, 640, 200, 40)) > 0,
              QStringLiteral("页脚有字时页码靠右画在页边带"));
    ctx.Check(PageDecoration::Decorate(source, PageStyle(), 1, 1).size() == source.size(),
              QStringLiteral("样式关闭时不加页边"));

    // 落盘：PNG 与 SVG 都按装饰后的整页尺寸输出；不给样式时维持原尺寸。
    const QString dir = QDir(ctx.workDirectory).filePath(QStringLiteral("page-style"));
    QDir().mkpath(dir);
    QString error;
    const QString pngPath = QDir(dir).filePath(QStringLiteral("decorated.png"));
    ctx.Check(ExportWriter::WriteImage(pngPath, source, QStringLiteral("PNG"), &error, style),
              QStringLiteral("带页眉页脚写出 PNG"), error);
    QImage reloaded(pngPath);
    ctx.Check(reloaded.size() == QSize(800, 680), QStringLiteral("PNG 页面高度包含页边"),
              QStringLiteral("%1x%2  err=%3").arg(reloaded.width()).arg(reloaded.height()).arg(error));

    CanvasScene scene;
    scene.ApplyCanvasSize(QSizeF(384.0, 256.0));
    const QString plainSvg = QDir(dir).filePath(QStringLiteral("plain.svg"));
    const QString styledSvg = QDir(dir).filePath(QStringLiteral("styled.svg"));
    const QRectF area(0.0, 0.0, 384.0, 256.0);
    ctx.Check(ExportWriter::WriteSvg(plainSvg, &scene, area, 1.0, -1, &error) &&
                  ExportWriter::WriteSvg(styledSvg, &scene, area, 1.0, -1, &error, style),
              QStringLiteral("SVG 单页分别按开 / 关装饰写出"), error);
    QFile styledFile(styledSvg);
    if (styledFile.open(QIODevice::ReadOnly | QIODevice::Text)) {
        const QString xml = QString::fromUtf8(styledFile.readAll());
        // 装饰后高度 = 256 + 2 × (384 / 40 × 2) = 256 + 2 × 20 = 296；宽高按 96 DPI 落成毫米，
        // 因此以 viewBox 的像素口径做断言。
        ctx.Check(xml.contains(QStringLiteral("viewBox=\"0 0 384 296\"")),
                  QStringLiteral("SVG 的 viewBox 同步扩出页边"), xml.left(400));
    } else {
        ctx.Check(false, QStringLiteral("SVG 文件可读取"), styledSvg);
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
              QStringLiteral("带内容的页面按 1 / 3 写出"), error);
    const QImage contentPage(contentPng);
    ctx.Check(contentPage.size() == QSize(384, 296) &&
                  contentPage.pixelColor(60, 20 + 40) == QColor(QStringLiteral("#DC2626")),
              QStringLiteral("内容整体下移一个页边，页眉不压图形"));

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
              QStringLiteral("不装饰的矢量 PDF 仍可写出"), error);
    ctx.Check(ExportWriter::WriteVectorPdf(pdfStyled, {firstPage, secondPage}, QStringLiteral("Styled"), &error, style),
              QStringLiteral("带页眉页码的矢量 PDF 可写出"), error);
    ctx.Check(QFileInfo(pdfStyled).size() > QFileInfo(pdfPlain).size(),
              QStringLiteral("装饰后的 PDF 体积不小于原稿（多了页边与文字）"),
              QStringLiteral("%1 vs %2").arg(QFileInfo(pdfStyled).size()).arg(QFileInfo(pdfPlain).size()));

    // 弹窗：开关默认跟随传入偏好，关掉时三个输入项置灰且不参与 Options。
    ExportDialog dialog(&scene, dir, nullptr, nullptr, false, style, true);
    auto* check = dialog.findChild<QCheckBox*>(QStringLiteral("ExportDecorationCheck"));
    auto* headerEdit = dialog.findChild<QLineEdit*>(QStringLiteral("ExportHeaderEdit"));
    auto* footerEdit = dialog.findChild<QLineEdit*>(QStringLiteral("ExportFooterEdit"));
    auto* pageNumberCheck = dialog.findChild<QCheckBox*>(QStringLiteral("ExportPageNumberCheck"));
    ctx.Check(check && check->isChecked() && headerEdit && headerEdit->text() == QStringLiteral("StoryBoard"),
              QStringLiteral("弹窗带回上次的页眉内容与开关状态"));
    ctx.Check(pageNumberCheck && pageNumberCheck->isChecked() && headerEdit->isEnabled() && footerEdit->isEnabled(),
              QStringLiteral("开关打开时页眉页脚输入项可用"));
    ctx.Check(dialog.options().style.header == QStringLiteral("StoryBoard") && dialog.options().style.pageNumbers,
              QStringLiteral("弹窗把页眉与页码带进导出参数"));

    // 页码勾选与页面装饰开关并排一行：同一水平中线，且在开关右侧。
    dialog.show();
    QApplication::processEvents();
    if (check && pageNumberCheck) {
        const int decorationCenterY = check->mapTo(&dialog, QPoint(0, check->height() / 2)).y();
        const int pageNumberCenterY = pageNumberCheck->mapTo(&dialog, QPoint(0, pageNumberCheck->height() / 2)).y();
        const int decorationLeft = check->mapTo(&dialog, QPoint(0, 0)).x();
        const int pageNumberLeft = pageNumberCheck->mapTo(&dialog, QPoint(0, 0)).x();
        ctx.Check(qAbs(decorationCenterY - pageNumberCenterY) <= 3 && pageNumberLeft > decorationLeft,
                  QStringLiteral("页码勾选框与页面装饰开关并排在同一行"),
                  QStringLiteral("y=%1/%2 x=%3/%4")
                      .arg(decorationCenterY)
                      .arg(pageNumberCenterY)
                      .arg(decorationLeft)
                      .arg(pageNumberLeft));
    }

    if (check && headerEdit) {
        headerEdit->setText(QStringLiteral("封面"));
        footerEdit->setText(QStringLiteral("StoryBoard 2026"));
        check->setChecked(false);
        ctx.Check(!headerEdit->isEnabled() && !dialog.options().style.Active(),
                  QStringLiteral("关掉装饰后输入项置灰且不写页眉页脚"));
        check->setChecked(true);
        const PageStyle current = dialog.options().style;
        ctx.Check(current.Active() && current.header == QStringLiteral("封面") &&
                      current.footer == QStringLiteral("StoryBoard 2026"),
                  QStringLiteral("重新打开后沿用已填文字，页码保持勾选"));

        // 逐图层导出的是单张插图，不是页：整块装饰停用。
        auto* layerMode = dialog.findChild<QComboBox*>(QStringLiteral("ExportLayerModeCombo"));
        if (layerMode) {
            layerMode->setCurrentIndex(1);
        }
        ctx.Check(layerMode && !check->isEnabled() && !headerEdit->isEnabled(),
                  QStringLiteral("切到逐图层导出后页眉页脚整块置灰"));
        if (layerMode) {
            layerMode->setCurrentIndex(0);
        }
        ctx.Check(check->isEnabled() && headerEdit->isEnabled(), QStringLiteral("切回合并模式后页眉页脚恢复可用"));
    }
}
