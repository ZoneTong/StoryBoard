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
              QStringLiteral("打开裁剪对话框时默认选中整张图"));

    // 2) 框选左半边：尺寸与像素都跟着框走。
    dialog.SetCropRect(QRect(0, 0, 100, 100));
    const QImage leftHalf = dialog.CroppedImage();
    ctx.Check(leftHalf.size() == QSize(100, 100) && leftHalf.pixelColor(10, 10) == QColor(QStringLiteral("#DC2626")),
              QStringLiteral("裁剪取到框内的像素，框外内容不保留"),
              QStringLiteral("%1x%2").arg(leftHalf.width()).arg(leftHalf.height()));

    // 3) 越界与过小的框都被夹回合法范围，不会产出空图。
    dialog.SetCropRect(QRect(180, 90, 100, 100));
    const QRect clamped = dialog.CropRect();
    ctx.Check(clamped.right() < 200 && clamped.bottom() < 100 && clamped.width() >= 8 && clamped.height() >= 8,
              QStringLiteral("越界裁剪框被夹回图片范围内"),
              QStringLiteral("%1,%2 %3x%4")
                  .arg(clamped.left())
                  .arg(clamped.top())
                  .arg(clamped.width())
                  .arg(clamped.height()));
    dialog.SetCropRect(QRect(50, 40, 1, 1));
    ctx.Check(dialog.CropRect().width() == 8 && dialog.CropRect().height() == 8,
              QStringLiteral("裁剪框最小保留 8 像素，避免误点裁没"));
    ctx.Check(dialog.CroppedImage().size() == QSize(8, 8), QStringLiteral("过小的框仍能裁出一张合法小图"));

    // 4) 重置回到整张。
    dialog.SetCropRect(QRect(0, 0, 60, 40));
    auto* resetButton = dialog.findChild<QPushButton*>(QStringLiteral("CropImageResetButton"));
    ctx.Check(resetButton != nullptr, QStringLiteral("裁剪对话框带「重置」按钮"));
    if (resetButton) {
        resetButton->click();
    }
    ctx.Check(dialog.CropRect() == QRect(QPoint(0, 0), source.size()) && dialog.CroppedImage().size() == source.size(),
              QStringLiteral("重置后回到整张图"));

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
        ctx.Check(shape->FillImage().size() == QSize(100, 100), QStringLiteral("裁剪后的像素成为新的填充图"),
                  QStringLiteral("%1x%2").arg(shape->FillImage().width()).arg(shape->FillImage().height()));
        ctx.Check(shape->ContentSize() == QSizeF(120.0, 80.0), QStringLiteral("裁剪只换像素，图元摆放尺寸不变"));
        undo.undo();
        ctx.Check(shape->FillImage().size() == QSize(200, 100), QStringLiteral("撤销裁剪恢复原图"));
        undo.redo();
        ctx.Check(shape->FillImage().size() == QSize(100, 100), QStringLiteral("重做裁剪回到裁后像素"));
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
        ctx.Check(cropButton != nullptr, QStringLiteral("填充行出现「裁剪」按钮"));
        row.SetTargets({first});
        ctx.Check(cropButton && cropButton->isEnabled(), QStringLiteral("单选有图时裁剪按钮可用"));
        row.SetTargets({first, second});
        ctx.Check(cropButton && !cropButton->isEnabled(), QStringLiteral("多选时裁剪按钮置灰"));
        row.SetTargets({});
        ctx.Check(cropButton && !cropButton->isEnabled(), QStringLiteral("没有填充目标时裁剪按钮置灰"));

        FillAttributes* plain = ShapeFactory::Create(ShapeType::RECTANGLE);
        row.SetTargets({plain});
        ctx.Check(cropButton && !cropButton->isEnabled(), QStringLiteral("没有填充图时裁剪按钮置灰"));
        delete plain;
        delete first;
        delete second;
    }
}
