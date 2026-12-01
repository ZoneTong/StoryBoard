#include "items/properties/FillAttributes.h"
#include "items/properties/ImageFill.h"
#include "items/shapes/ShapeAbstractItem.h"
#include "items/shapes/ShapeFactory.h"
#include "scene/CanvasScene.h"
#include "scene/Commands.h"
#include "selftest/core/SelfTestContext.h"
#include "selftest/core/SelftestEntries.h"
#include "ui/dialogs/CropImageDialog.h"
#include "ui/widgets/rows/FillStrokeRows.h"

#include <QImage>
#include <QMap>
#include <QPixmap>
#include <QPushButton>
#include <QToolButton>
#include <QUndoStack>

namespace {

// 左半红右半蓝的图：裁剪后看颜色就能确认取的是哪一块。
QImage SplitImage(int width, int height)
{
    QImage image(width, height, QImage::Format_ARGB32);
    image.fill(QColor(QStringLiteral("#2563EB")));
    for (int y = 0; y < height; ++y) {
        for (int x = 0; x < width / 2; ++x) {
            image.setPixelColor(x, y, QColor(QStringLiteral("#DC2626")));
        }
    }
    return image;
}

} // namespace

void selftest::RunCropImageTests(Context& ctx)
{
    const QImage source = SplitImage(200, 100);

    // 1) 打开即整张：不裁时原样返回，用户点「裁剪」也不会白白重编码一次。
    CropImageDialog dialog(source);
    ctx.Check(dialog.CropRect() == QRect(0, 0, 200, 100) && dialog.CroppedImage() == source,
              QStringLiteral("The crop dialog starts with the whole image"));

    // 2) 框选左半边：尺寸与像素都跟着框走。
    dialog.SetCropRect(QRect(0, 0, 100, 100));
    const QImage leftHalf = dialog.CroppedImage();
    ctx.Check(leftHalf.size() == QSize(100, 100) && leftHalf.pixelColor(10, 10) == QColor(QStringLiteral("#DC2626")),
              QStringLiteral("Only the pixels inside the box survive"),
              QStringLiteral("%1x%2").arg(leftHalf.width()).arg(leftHalf.height()));

    // 3) 越界与过小的框都被夹回合法范围，不会产出空图。
    dialog.SetCropRect(QRect(180, 90, 100, 100));
    const QRect clamped = dialog.CropRect();
    ctx.Check(clamped.right() < 200 && clamped.bottom() < 100 && clamped.width() >= 8 && clamped.height() >= 8,
              QStringLiteral("An out-of-range box clamps back inside"),
              QStringLiteral("%1,%2 %3x%4")
                  .arg(clamped.left())
                  .arg(clamped.top())
                  .arg(clamped.width())
                  .arg(clamped.height()));
    dialog.SetCropRect(QRect(50, 40, 1, 1));
    ctx.Check(dialog.CropRect().width() == 8 && dialog.CropRect().height() == 8,
              QStringLiteral("The box keeps at least 8px so a misclick never empties it"));
    ctx.Check(dialog.CroppedImage().size() == QSize(8, 8), QStringLiteral("A tiny box yields a valid small image"));

    // 4) 重置回到整张。
    dialog.SetCropRect(QRect(0, 0, 60, 40));
    auto* resetButton = dialog.findChild<QPushButton*>(QStringLiteral("CropImageResetButton"));
    ctx.Check(resetButton != nullptr, QStringLiteral("The dialog offers reset"));
    if (resetButton) {
        resetButton->click();
    }
    ctx.Check(dialog.CropRect() == QRect(QPoint(0, 0), source.size()) && dialog.CroppedImage().size() == source.size(),
              QStringLiteral("Reset restores the whole image"));

    // 5) 烘焙像素接进撤销：替换填充图片一条命令，撤销后回到原图尺寸。
    {
        CanvasScene scene;
        scene.SetMode(ToolMode::EDIT);
        QUndoStack undo;
        scene.SetUndoStack(&undo);
        auto* shape = ShapeFactory::Create(ShapeType::RECTANGLE);
        shape->setPos(QPointF(10.0, 10.0));
        shape->SetContentSize(QSizeF(120.0, 80.0));
        shape->SetFillImage(QPixmap::fromImage(source), ImageFill::Mode::STRETCH);
        scene.AttachItem(shape);

        QMap<PropertyKey, QVariant> before;
        for (ItemProperty property : shape->Properties().Values()) {
            before.insert(property, shape->PropertyValue(property));
        }
        QMap<PropertyKey, QVariant> after = before;
        after.insert(ItemProperty::FILL_IMAGE, QVariant::fromValue(QPixmap::fromImage(leftHalf)));
        undo.push(new ItemPropertyCommand(&scene, {shape}, {before}, {after}, QStringLiteral("Crop fill image")));
        ctx.Check(shape->FillImage().size() == QSize(100, 100),
                  QStringLiteral("The cropped pixels become the new fill image"),
                  QStringLiteral("%1x%2").arg(shape->FillImage().width()).arg(shape->FillImage().height()));
        ctx.Check(shape->ContentSize() == QSizeF(120.0, 80.0),
                  QStringLiteral("Cropping swaps pixels but keeps the item size"));
        undo.undo();
        ctx.Check(shape->FillImage().size() == QSize(200, 100), QStringLiteral("Undo restores the original"));
        undo.redo();
        ctx.Check(shape->FillImage().size() == QSize(100, 100), QStringLiteral("Redo returns the cropped pixels"));
        delete shape;
    }

    // 6) 面板按钮的开放条件：只有唯一一张填充图时才能裁剪。
    {
        auto* first = ShapeFactory::Create(ShapeType::RECTANGLE);
        auto* second = ShapeFactory::Create(ShapeType::RECTANGLE);
        first->SetFillImage(QPixmap::fromImage(source), ImageFill::Mode::STRETCH);
        second->SetFillImage(QPixmap::fromImage(source), ImageFill::Mode::STRETCH);

        FillImageRow row;
        auto* cropButton = row.findChild<QToolButton*>(QStringLiteral("ItemCropFillImageButton"));
        ctx.Check(cropButton != nullptr, QStringLiteral("The fill row offers a crop button"));
        row.SetTargets({first});
        ctx.Check(cropButton && cropButton->isEnabled(), QStringLiteral("It works with a single image item"));
        row.SetTargets({first, second});
        ctx.Check(cropButton && !cropButton->isEnabled(), QStringLiteral("It greys out for a multi-selection"));
        row.SetTargets({});
        ctx.Check(cropButton && !cropButton->isEnabled(), QStringLiteral("It greys out with no fill target"));

        FillAttributes* plain = ShapeFactory::Create(ShapeType::RECTANGLE);
        row.SetTargets({plain});
        ctx.Check(cropButton && !cropButton->isEnabled(), QStringLiteral("It greys out with no fill image"));
        delete plain;
        delete first;
        delete second;
    }
}
