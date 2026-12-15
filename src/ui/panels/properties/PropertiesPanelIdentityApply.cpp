// 属性面板的身份与叠放应用方法：重命名、目标图层、层内高度、同层同高互换，
// 以及图层 / 高度的相邻步进。与几何位置尺寸写入同属 PropertiesPanel，
// 按职责拆到本翻译单元，控制单文件行数。
#include "items/CanvasItem.h"
#include "items/ItemStack.h"
#include "items/text/TextItem.h"
#include "scene/CanvasScene.h"
#include "scene/Commands.h"
#include "scene/ItemTypeConversion.h"
#include "ui/panels/properties/PropertiesPanel.h"
#include "ui/panels/properties/PropertiesPanelIdentityCard.h"


void PropertiesPanel::ApplyItemType(const QString& kind)
{
    const QList<CanvasItem*> items = SelectedItems();
    if (items.size() != 1 || !m_scene) {
        return;
    }
    CanvasItem* item = items.first();
    if (ItemTypeConversion::TypeOf(item) == kind) {
        return;
    }
    // 类型换算走 ConvertItemType：几何、起止角、描线样式原样搬过去，
    // 新图元挂在原叠放位置并接管选中，撤销时换回旧图元。
    if (!m_scene->ConvertItemType(item, kind)) {
        Refresh();
        return;
    }
    Refresh();
}

void PropertiesPanel::ApplyTextContainerUnbind()
{
    const QList<TextItem*> texts = SelectedTexts();
    if (texts.size() != 1 || !m_scene) {
        return;
    }
    // 解绑只改归属：文字留在当前位置与尺寸，撤销回到容器内的排版。
    if (m_scene->SetTextContainer(texts.first(), QString(), tr("Unbind text"))) {
        Refresh();
    }
}

void PropertiesPanel::ApplyTextContainerPlacement(int placement)
{
    const QList<TextItem*> texts = SelectedTexts();
    if (texts.size() != 1 || !m_scene || placement < 0) {
        return;
    }
    TextItem* text = texts.first();
    CanvasItem* container = m_scene->ItemByUid(text->ContainerUid());
    if (!container || container->Category() != ItemCategory::SHAPE) {
        return;
    }
    using Placement = ContainerTextPlacement;
    const QRectF rect = container->mapRectToScene(container->ContentRect());
    // 左 / 右档是侧标签：先按文字自然宽重排，尺寸参与落点；其余档按容器宽折行。
    const bool beside =
        placement == static_cast<int>(Placement::Left) || placement == static_cast<int>(Placement::Right);
    const QSizeF size = text->ContainerLayoutSize(beside ? text->NaturalSize().width() : rect.width());
    const qreal gap = TextItem::CONTAINER_TEXT_EDGE_GAP;
    QPointF center = rect.center();
    switch (static_cast<Placement>(placement)) {
    case Placement::Top:
        center = QPointF(rect.center().x(), rect.top() - gap - size.height() / 2.0);
        break;
    case Placement::Bottom:
        center = QPointF(rect.center().x(), rect.bottom() + gap + size.height() / 2.0);
        break;
    case Placement::Left:
        center = QPointF(rect.left() - gap - size.width() / 2.0, rect.center().y());
        break;
    case Placement::Right:
        center = QPointF(rect.right() + gap + size.width() / 2.0, rect.center().y());
        break;
    case Placement::Center:
    default:
        break;
    }
    // 位置预设只是普通几何落点：偏移由派生同步从 pos 推出，撤销 / 动画模式与位移同口径。
    const ItemPlacement before{text, text->pos(), text->ContentSize()};
    text->SetContentSize(size);
    text->setPos(center - QPointF(size.width(), size.height()) / 2.0);
    const ItemPlacement after{text, text->pos(), text->ContentSize()};
    m_scene->PushGeometry({before}, {after}, tr("Place text"));
    Refresh();
}

void PropertiesPanel::ApplyItemName(const QString& name)
{
    const QList<CanvasItem*> items = SelectedItems();
    if (items.size() != 1 || !m_scene) {
        return;
    }
    CanvasItem* item = items.first();
    const QString typed = name.trimmed();
    if (!typed.isEmpty() && !m_scene->IsItemNameAvailable(typed, item)) {
        emit statusMessage(tr("Another item already uses this name."));
        Refresh();
        return;
    }
    // 清空名称回到自动命名；未自定义时保持原显示名，不因打开面板就写成一个自定义名。
    QString value = typed;
    if (typed.isEmpty()) {
        value = m_scene->UniqueItemName(item->TypeDisplayName(), item);
    } else if (!item->HasCustomName() && typed == item->DisplayName()) {
        value.clear();
    }
    ApplyPropertyValues({{ItemProperty::NAME, value}}, tr("Rename item"), {item});
}

void PropertiesPanel::ApplyItemRemark(const QString& remark)
{
    const QList<CanvasItem*> items = SelectedItems();
    if (items.size() != 1 || !m_scene) {
        return;
    }
    // 备注和名称一样走公共属性通道，撤销 / 重做与自动命名共用同一套命令。
    ApplyPropertyValues({{ItemProperty::REMARK, remark.trimmed()}}, tr("Edit remark"), items);
}

void PropertiesPanel::ApplyItemLayer(int layerId)
{
    const QList<CanvasItem*> items = SelectedItems();
    if (items.size() != 1 || !m_scene) {
        return;
    }
    ApplyItemStack(layerId, items.first()->ZOrder(), tr("Move item to another layer"));
}

void PropertiesPanel::ApplyItemHeight(int height)
{
    const QList<CanvasItem*> items = SelectedItems();
    if (items.size() != 1 || !m_scene) {
        return;
    }
    ApplyItemStack(items.first()->LayerId(), height, tr("Change item height"));
}

void PropertiesPanel::ApplyItemStack(int layerId, int height, const QString& text)
{
    const QList<CanvasItem*> items = SelectedItems();
    if (items.size() != 1 || !m_scene || !m_scene->UndoStack()) {
        return;
    }
    CanvasItem* item = items.first();
    if (item->LayerId() == layerId && item->ZOrder() == height) {
        return;
    }
    // D6：组内成员不许单独换层，只有整组一起换层才放行。
    if (!m_scene->CanMoveItemToLayer(item, layerId)) {
        m_scene->NotifyGroupLayerBlocked();
        Refresh();
        return;
    }

    // 与属性窗一致：目标位置已有图元时，两条记录互换，不留同层同高度。
    CanvasItem* colliding = nullptr;
    for (CanvasItem* peer : m_scene->LayerItems(layerId)) {
        if (peer != item && peer->ZOrder() == height) {
            colliding = peer;
            break;
        }
    }

    ItemStackList before{{item, item->LayerId(), item->ZOrder()}};
    ItemStackList after{{item, layerId, height}};
    if (colliding) {
        before.append({colliding, colliding->LayerId(), colliding->ZOrder()});
        after.append({colliding, item->LayerId(), item->ZOrder()});
    }
    m_scene->UndoStack()->push(new ItemStackCommand(m_scene, before, after, text));
    Refresh();
}

void PropertiesPanel::AdjustLayer(int delta)
{
    if (m_scene) {
        const int count = m_scene->MoveSelectedItemsToAdjacentLayer(delta);
        statusMessage(count > 0 ? tr("Moved %n Item(s) to another layer.", nullptr, count)
                                : tr("No layer to move to in that direction."));
        Refresh();
    }
}

void PropertiesPanel::AdjustHeight(int delta)
{
    if (m_scene) {
        const int count = m_scene->AdjustSelectedHeights(delta);
        statusMessage(count > 0 ? tr("Adjusted the height of %n Item(s).", nullptr, count)
                                : tr("The height did not change."));
        Refresh();
    }
}
