#include "io/ImageCompression.h"
#include "io/ImageStore.h"
#include "items/CanvasTypes.h"
#include "items/properties/ImageFill.h"
#include "items/shapes/ShapeAbstractItem.h"
#include "items/shapes/ShapeFactory.h"
#include "scene/CanvasScene.h"
#include "selftest/core/SelfTestContext.h"
#include "selftest/core/SelftestEntries.h"

#include <QByteArray>
#include <QColor>
#include <QImage>
#include <QJsonArray>
#include <QJsonObject>
#include <QPainter>
#include <QPixmap>
#include <QSizeF>

namespace {

// 带纹理的图：纯色 PNG 压缩率极高，测体积差异时看不出效果。
QPixmap NoisyImage(int width, int height)
{
    QImage image(width, height, QImage::Format_RGB32);
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width; ++x) {
            image.setPixel(x, y, qRgb((x * 37 + y * 11) % 256, (x * 91) % 256, (y * 57) % 256));
        }
    }
    return QPixmap::fromImage(image);
}

QJsonObject SingleItemJson(const QPixmap& image, QSizeF displaySize, ImageFill::Mode mode)
{
    CanvasScene scene;
    scene.SetMode(ToolMode::EDIT);
    scene.SetShowGrid(false);
    scene.ApplyCanvasSize(QSizeF(1200, 800));
    auto* shape = ShapeFactory::Create(ShapeType::RECTANGLE);
    shape->SetContentSize(displaySize);
    shape->SetFillImage(image, mode);
    scene.AttachItem(shape);
    const QJsonObject root = scene.ToJson();
    delete shape;
    return root;
}

} // namespace

void selftest::RunImageCompressionTests(Context& ctx)
{
    // 1) 大照片按显示尺寸 2 倍收，比例不变。
    {
        const QSize target = ImageCompression::TargetSize(QSize(4000, 3000), QSizeF(200, 150));
        ctx.Check(target == QSize(400, 300),
                  QStringLiteral("A 4000×3000 photo keeps 400×300 pixels for a 200×150 item"),
                  QStringLiteral("target=%1×%2").arg(target.width()).arg(target.height()));
    }

    // 2) 源图比目标还小：不放大。
    {
        const QSize target = ImageCompression::TargetSize(QSize(300, 200), QSizeF(400, 300));
        ctx.Check(target == QSize(300, 200), QStringLiteral("Small images are never upscaled"),
                  QStringLiteral("target=%1×%2").arg(target.width()).arg(target.height()));
    }

    // 3) 没有显示尺寸时只剩单边上限，长边先触线。
    {
        const QSize target = ImageCompression::TargetSize(QSize(5000, 100), QSizeF());
        ctx.Check(target.width() == ImageCompression::MAX_STORED_SIDE && target.height() == 82,
                  QStringLiteral("Without a display size it caps at 4096 per side, ratio kept"),
                  QStringLiteral("target=%1×%2").arg(target.width()).arg(target.height()));
    }

    // 4) 存盘口径：文件里的图片换成压缩后的像素，图元仍只记 id。
    {
        const QJsonObject root = SingleItemJson(NoisyImage(1000, 750), QSizeF(200, 150), ImageFill::Mode::STRETCH);
        const QJsonObject images = root.value(QStringLiteral("images")).toObject();
        const QJsonObject entry = images.constBegin().value().toObject();
        const QPixmap stored = ImageStore::PixmapFromEntry(entry);
        const bool noInline =
            !root.value(QStringLiteral("items")).toArray().at(0).toObject().contains(QStringLiteral("fillImage"));
        ctx.Check(stored.size() == QSize(400, 300) && noInline,
                  QStringLiteral("Stored images compress at 2x the display size, items hold an id"),
                  QStringLiteral("stored=%1×%2 inline=%3")
                      .arg(stored.width())
                      .arg(stored.height())
                      .arg(noInline ? QStringLiteral("no") : QStringLiteral("yes")));
    }

    // 5) 平铺按原尺寸重复铺，不缩像素。
    {
        const QJsonObject root = SingleItemJson(NoisyImage(600, 400), QSizeF(200, 150), ImageFill::Mode::TILE);
        const QJsonObject entry = root.value(QStringLiteral("images")).toObject().constBegin().value().toObject();
        ctx.Check(entry.value(QStringLiteral("w")).toInt() == 600 && entry.value(QStringLiteral("h")).toInt() == 400,
                  QStringLiteral("Tile fill keeps the full resolution"),
                  QStringLiteral("w=%1 h=%2")
                      .arg(entry.value(QStringLiteral("w")).toInt())
                      .arg(entry.value(QStringLiteral("h")).toInt()));
    }

    // 6) 体积对比：同一张纹理图，压缩后落盘的 JSON 明显小于原样落盘。
    {
        const QPixmap noisy = NoisyImage(1000, 750);
        const QJsonObject rawRoot = SingleItemJson(noisy, QSizeF(1000, 750), ImageFill::Mode::STRETCH);
        const QJsonObject compressedRoot = SingleItemJson(noisy, QSizeF(200, 150), ImageFill::Mode::STRETCH);
        const int rawSize = rawRoot.value(QStringLiteral("images"))
                                .toObject()
                                .constBegin()
                                .value()
                                .toObject()
                                .value(QStringLiteral("data"))
                                .toString()
                                .size();
        const int compressedSize = compressedRoot.value(QStringLiteral("images"))
                                       .toObject()
                                       .constBegin()
                                       .value()
                                       .toObject()
                                       .value(QStringLiteral("data"))
                                       .toString()
                                       .size();
        ctx.Check(compressedSize * 2 < rawSize, QStringLiteral("That compression halves the stored bytes"),
                  QStringLiteral("raw=%1 compressed=%2").arg(rawSize).arg(compressedSize));
    }

    // 7) 画布背景同样按画布尺寸 2 倍存。
    {
        CanvasScene scene;
        scene.SetMode(ToolMode::EDIT);
        scene.SetShowGrid(false);
        scene.ApplyCanvasSize(QSizeF(800, 500));
        CanvasBackground background;
        background.type = BackgroundType::IMAGE;
        background.image = NoisyImage(2000, 1000);
        background.mode = BackgroundMode::STRETCH;
        scene.ReplaceCanvasBackground(background, QString());
        const QJsonObject root = scene.ToJson();
        const QString data =
            root.value(QStringLiteral("background")).toObject().value(QStringLiteral("image")).toString();
        const QPixmap stored = QPixmap::fromImage(QImage::fromData(QByteArray::fromBase64(data.toLatin1())));
        ctx.Check(stored.size() == QSize(1600, 800), QStringLiteral("The background stores at 2x the canvas size"),
                  QStringLiteral("stored=%1×%2").arg(stored.width()).arg(stored.height()));
    }
}
