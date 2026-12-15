#pragma once

#include "items/CanvasItem.h"
#include "items/properties/TextAttributes.h"

#include <QColor>
#include <QFont>
#include <QSizeF>
#include <QString>
#include <QStringList>

// 文字图元：几何来自 CanvasItem，正文 / 字体 / 颜色 / 自然尺寸来自 TextAttributes。
// 基类只保留虚文字 facet 接口，实际状态读写都委托给属性基类。
class TextItem : public CanvasItem, public TextAttributes {
    Q_OBJECT
  public:
    explicit TextItem(QGraphicsItem* parent = nullptr);

    QString Kind() const override { return QStringLiteral("text"); }
    ItemCategory Category() const override { return ItemCategory::TEXT; }
    void Accept(CanvasItemVisitor& visitor) override;
    QString DisplayName() const override;
    QString TypeDisplayName() const override;
    QJsonObject ToJson() const override;
    void FromJson(const QJsonObject& json) override;
    ItemPropertySet Properties() const override;
    QVariant PropertyValue(ItemProperty property) const override;
    void SetPropertyValue(ItemProperty property, const QVariant& value) override;
    QPainterPath GeometryOutline() const override;
    QPainterPath GeometryPaintedShape() const override;
    QPainterPath ClippingShape() const override;

    QSizeF NaturalSize() const { return TextNaturalSize(); }
    QString Text() const { return TextContent(); }
    static QSizeF Measure(const QString& text, const QFont& font, bool vertical = false);
    // 容器文字：非空时表示这段文字归属该 uid 的图形，位置与换行由容器决定。
    // 容器文字不支持竖排；未显式选过对齐时沿用旧的居中排版。
    QString ContainerUid() const { return m_containerUid; }
    void SetContainerUid(const QString& uid);
    // 容器文字的折行结果是否过期：字体 / 正文在属性面板改过而容器未动时，
    // 同步的早退条件（宽度没变、位置没变）察觉不到，靠这个标记驱动一次重排。
    bool IsContainerLayoutDirty() const { return m_containerLayoutDirty; }
    void SetContainerLayoutDirty(bool dirty) { m_containerLayoutDirty = dirty; }
    // 边档预设（上 / 下 / 左 / 右）文字块与容器边缘的呼吸间隙。
    static constexpr qreal CONTAINER_TEXT_EDGE_GAP = 4.0;
    // 派生偏移的锚点：上一次同步时的容器 ContentRect（场景坐标），只在内存里。
    // 序列化只落 pos（CanvasItem::BaseJson），首次同步与撤销恢复 pos 后都能
    // 按“当前 pos 相对锚点”重新派生偏移，不需要额外落盘字段。
    QRectF LastContainerRect() const { return m_lastContainerRect; }
    bool HasLastContainerRect() const { return m_hasLastContainerRect; }
    void SetLastContainerRect(const QRectF& rect)
    {
        m_lastContainerRect = rect;
        m_hasLastContainerRect = true;
    }
    void ClearLastContainerRect() { m_hasLastContainerRect = false; }
    // 容器文字的排版尺寸：宽度取容器内宽，高度按换行后的行数算，供容器同步使用。
    QSizeF ContainerLayoutSize(qreal width) const;
    // 按容器宽度折行后的正文行，容器文字绘制与字形轮廓共用同一份结果。
    QStringList WrappedLines(qreal width) const;

    // TextItemState 是文字专用的 Memento：正文 / 字体 / 颜色 / 自然尺寸一次快照恢复，
    // 不拆成逐属性命令（§3.6）。基类 CanvasItem 不再持有文字 facet。
    TextItemState State() const;
    void ApplyState(const TextItemState& state);

  protected:
    void PaintContent(QPainter* painter) override;
    qreal FramePadding() const override { return 20.0; }
    void TextChanged() override;

  private:
    QString m_containerUid;
    bool m_containerLayoutDirty = false;
    QRectF m_lastContainerRect;
    bool m_hasLastContainerRect = false;
};
