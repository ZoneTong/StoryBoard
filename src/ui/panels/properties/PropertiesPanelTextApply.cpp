// 属性面板的文字与填充图片应用方法：文字正文 / 字体 / 颜色的 Memento 写回，
// 以及背景图片的选择、清除与摆放方式。与填充 / 描线基类批量修改同属 PropertiesPanel，
// 按职责拆到本翻译单元，控制单文件行数。
#include "io/ImageCompression.h"
#include "items/CanvasItem.h"
#include "items/geometry/ShapeMeta.h"
#include "items/properties/FillAttributes.h"
#include "items/shapes/ShapeAbstractItem.h"
#include "items/text/TextItem.h"
#include "scene/CanvasScene.h"
#include "scene/Commands.h"
#include "ui/dialogs/CropImageDialog.h"
#include "ui/dialogs/ImagePickerDialog.h"
#include "ui/panels/properties/PropertiesPanel.h"

#include <QFont>
#include <QImage>
#include <QPixmap>
#include <QUndoStack>

void PropertiesPanel::ChangeSelectedTexts(const QString& text, const std::function<void(TextItemState&)>& mutate,
                                          const std::function<bool(TextItem*)>& filter)
{
    const QList<TextItem*> texts = WritableTexts();
    if (texts.isEmpty() || !m_scene || !m_scene->UndoStack()) {
        return;
    }

    QList<TextItem*> targets;
    for (TextItem* item : texts) {
        if (!filter || filter(item)) {
            targets.append(item);
        }
    }
    if (targets.isEmpty()) {
        return;
    }

    QList<TextItemState> beforeStates;
    QList<TextItemState> afterStates;
    bool changed = false;
    for (TextItem* item : targets) {
        const TextItemState before = item->State();
        TextItemState after = before;
        mutate(after);
        beforeStates.append(before);
        afterStates.append(after);
        changed = changed || after != before;
    }
    if (!changed) {
        return;
    }

    QUndoStack* undo = m_scene->UndoStack();
    undo->beginMacro(text);
    for (int i = 0; i < targets.size(); ++i) {
        undo->push(new TextItemCommand(m_scene, targets.at(i), beforeStates.at(i), afterStates.at(i), text));
    }
    undo->endMacro();
    Refresh();
}

void PropertiesPanel::ApplyTextContent(const QString& text)
{
    if (!text.trimmed().isEmpty()) {
        ChangeSelectedTexts(tr("Change text content"), [&text](TextItemState& state) {
            if (state.text == text) {
                return;
            }
            state.text = text;
            state.baseSize = TextItem::Measure(state.text, state.font);
            state.size = state.baseSize;
        });
        return;
    }
    // 没有正文的文字图元不该存在：把正文清空等同于删除图元，撤销一次全部带回。
    // 正文行在 editingFinished 才提交，删除不会在逐字输入过程中触发。
    QList<CanvasItem*> targets;
    for (TextItem* item : SelectedTexts()) {
        targets.append(item);
    }
    if (targets.isEmpty() || !m_scene) {
        return;
    }
    m_scene->RemoveItemsWithUndo(targets);
    Refresh();
}

void PropertiesPanel::ApplyTextFont(const QFont& font)
{
    ChangeSelectedTexts(tr("Change text font"), [&font](TextItemState& state) {
        if (state.font == font) {
            return;
        }
        const QSizeF oldBase = state.baseSize;
        const QSizeF oldSize = state.size;
        state.font = font;
        state.baseSize = TextItem::Measure(state.text, state.font, state.vertical);
        // 手动缩放过的文字按旧比例还原，改字体不会把它打回自然尺寸。
        const bool canKeepScale = !oldBase.isEmpty() && !oldSize.isEmpty();
        state.size = canKeepScale ? QSizeF(state.baseSize.width() * oldSize.width() / oldBase.width(),
                                           state.baseSize.height() * oldSize.height() / oldBase.height())
                                  : state.baseSize;
    });
}

void PropertiesPanel::ApplyTextAlign(int align)
{
    if (align < static_cast<int>(TextAlign::LEFT) || align > static_cast<int>(TextAlign::RIGHT)) {
        return;
    }
    const TextAlign mode = static_cast<TextAlign>(align);
    ChangeSelectedTexts(tr("Align text"), [mode](TextItemState& state) {
        if (state.align == mode && state.alignExplicit) {
            return;
        }
        state.align = mode;
        // 面板点选即"用户显式选过"：这个标记要跟着状态进撤销栈和画布 JSON，
        // 否则容器文字下次刷新排版又会把对齐拉回居中。
        state.alignExplicit = true;
    });
}

void PropertiesPanel::ApplyTextVertical(bool vertical)
{
    // 容器文字的排版由容器决定，只对独立文字生效。
    ChangeSelectedTexts(
        tr("Change text direction"),
        [vertical](TextItemState& state) {
            if (state.vertical == vertical) {
                return;
            }
            state.vertical = vertical;
            state.baseSize = TextItem::Measure(state.text, state.font, vertical);
            state.size = state.baseSize;
        },
        [](TextItem* item) { return item->ContainerUid().isEmpty(); });
}

void PropertiesPanel::ApplyTextColor(const QColor& color)
{
    if (!color.isValid()) {
        return;
    }
    ChangeSelectedTexts(tr("Change text color"), [&color](TextItemState& state) { state.color = color; });
}

void PropertiesPanel::ChooseFillImage()
{
    // 需求 13：选中多个可填充图元时一次替换；图片从资源面板里选（也可以现场从本地加一张）。
    bool hasTarget = false;
    for (CanvasItem* item : SelectedItems()) {
        auto* fill = dynamic_cast<FillAttributes*>(item);
        auto* shape = dynamic_cast<ShapeAbstractItem*>(item);
        if (fill && shape && !shape->IsCustomShape() && ShapeMeta::IsFilled(shape->shapeType())) {
            hasTarget = true;
            break;
        }
    }
    if (!hasTarget || !m_scene || !m_scene->UndoStack()) {
        return;
    }
    const QPixmap pixmap = ImagePickerDialog::Pick(this, CollectCanvasImages(m_scene), tr("Fill image"));
    if (pixmap.isNull()) {
        return;
    }
    ApplyFillMutation(tr("Replace fill image"), [pixmap](FillAttributes* fill) {
        if (auto* shape = dynamic_cast<ShapeAbstractItem*>(fill); shape && shape->IsCustomShape()) {
            return;
        }
        // 替换图片同时重置为拉伸模式，与原整份状态命令语义一致。
        // 需求 16：换图后按该图元显示尺寸压一次像素，避免把原图分辨率整份带进画布。
        auto* shapeItem = dynamic_cast<ShapeAbstractItem*>(fill);
        const QSizeF displaySize = shapeItem ? shapeItem->ContentSize() : QSizeF();
        fill->SetFillImage(ImageCompression::FitForDisplay(pixmap, displaySize), ImageFill::Mode::STRETCH);
    });
}

void PropertiesPanel::CropFillImage()
{
    // 多选时每个图元各有一张图，裁剪框只对其中一张有意义，因此先限单选。
    const QList<CanvasItem*> selected = SelectedItems();
    if (selected.size() != 1 || !m_scene || !m_scene->UndoStack()) {
        return;
    }
    auto* shape = dynamic_cast<ShapeAbstractItem*>(selected.first());
    auto* fill = dynamic_cast<FillAttributes*>(selected.first());
    if (!shape || !fill || shape->IsCustomShape() || !fill->HasFillImage()) {
        return;
    }
    const QImage source = fill->FillImage().toImage();
    if (source.isNull()) {
        return;
    }

    CropImageDialog dialog(source, this);
    if (dialog.exec() != QDialog::Accepted) {
        return;
    }
    const QImage cropped = dialog.CroppedImage();
    if (cropped.size() == source.size()) {
        // 整张都保留就等于没裁：不占撤销记录，避免无意义的历史。
        return;
    }
    // 与插图同一套压缩口径：裁完仍只留显示尺寸 2 倍的像素，粘贴 / 保存都不会变回原图。
    const QPixmap pixmap = ImageCompression::FitForDisplay(QPixmap::fromImage(cropped), shape->ContentSize());
    const ImageFill::Mode mode = fill->FillImageMode();
    ApplyFillMutation(tr("Crop fill image"),
                      [pixmap, mode](FillAttributes* target) { target->SetFillImage(pixmap, mode); });
}

void PropertiesPanel::ClearFillImage()
{
    ApplyFillMutation(tr("Clear fill image"), [](FillAttributes* fill) { fill->ClearFillImage(); });
}

void PropertiesPanel::ApplyFillImageMode(int mode)
{
    // 与属性窗同一套摆放方式；无图时组合框已禁用，这里再兜一次底。
    ApplyFillMutation(tr("Change fill image mode"), [mode](FillAttributes* fill) {
        if (!fill->HasFillImage()) {
            return;
        }
        fill->SetFillImage(fill->FillImage(), static_cast<ImageFill::Mode>(mode));
    });
}
