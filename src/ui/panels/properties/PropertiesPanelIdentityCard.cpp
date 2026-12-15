#include "ui/panels/properties/PropertiesPanelIdentityCard.h"

#include "items/CanvasItem.h"
#include "items/text/TextItem.h"
#include "scene/CanvasScene.h"
#include "scene/ItemTypeConversion.h"
#include "ui/icons/IconFactory.h"
#include "ui/panels/properties/PropertiesPanel.h"
#include "ui/widgets/RowMetrics.h"
#include "ui/widgets/rows/ValueRows.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDesktopServices>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QToolButton>
#include <QUrl>
#include <QVBoxLayout>

namespace {

// 三型互换的固定顺位：与虚线通用口径一致，
// 下拉里始终列出三项，当前项只是选中态，不因目标类型变化而增删。
const QStringList& ConvertibleKinds()
{
    static const QStringList KINDS{QStringLiteral("sector"), QStringLiteral("arc"), QStringLiteral("angle")};
    return KINDS;
}

} // namespace

PropertiesPanelIdentityCard::PropertiesPanelIdentityCard(QWidget* parent) : QWidget(parent)
{
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(2);

    // 名称行在最上，三型互换的类型行紧跟其后：先确认是哪个图元，再决定要不要改类型。
    m_nameRow = new TextValueRow(PropertiesPanel::tr("Item name"), this);
    m_nameRow->Edit()->setToolTip(PropertiesPanel::tr("Item name"));
    layout->addWidget(m_nameRow);

    // 类型行：扇形 / 弧线 / 角度线三者等价的几何，靠下拉直接换类，改动进撤销记录。
    m_typeRow = new QWidget(this);
    m_typeRow->setObjectName(QStringLiteral("ItemTypeRow"));
    RowMetrics::ApplyRow(m_typeRow);
    m_typeRow->setToolTip(PropertiesPanel::tr("Item type"));
    auto* typeLayout = new QHBoxLayout(m_typeRow);
    typeLayout->setContentsMargins(0, 0, 0, 0);
    typeLayout->setSpacing(4);
    auto* typeIcon = new QToolButton(m_typeRow);
    typeIcon->setObjectName(QStringLiteral("ItemRowIcon"));
    typeIcon->setIcon(IconFactory::Make(IconId::SECTOR, QColor(139, 144, 156), RowMetrics::GlyphSize()));
    typeIcon->setIconSize(QSize(RowMetrics::GlyphSize(), RowMetrics::GlyphSize()));
    typeIcon->setFixedSize(RowMetrics::IconButtonSize());
    typeIcon->setAutoRaise(true);
    typeIcon->setFocusPolicy(Qt::NoFocus);
    typeIcon->setToolTip(PropertiesPanel::tr("Item type"));
    typeLayout->addWidget(typeIcon);
    m_typeCombo = new QComboBox(m_typeRow);
    m_typeCombo->setObjectName(QStringLiteral("ItemTypeCombo"));
    m_typeCombo->setToolTip(PropertiesPanel::tr("Item type"));
    for (const QString& kind : ConvertibleKinds()) {
        m_typeCombo->addItem(ItemTypeConversion::DisplayNameOf(kind), kind);
    }
    connect(m_typeCombo, QOverload<int>::of(&QComboBox::currentIndexChanged), this, [this](int) {
        if (!m_refreshing && m_item) {
            emit TypeChosen(m_typeCombo->currentData().toString());
        }
    });
    typeLayout->addWidget(m_typeCombo, 1);
    m_typeRow->setVisible(false);
    layout->addWidget(m_typeRow);

    // 所属图形行：文字绑定在图形内时出现，右侧的“解绑”按钮把文字放回画布自由摆放。
    m_containerRow = new QWidget(this);
    m_containerRow->setObjectName(QStringLiteral("ItemContainerRow"));
    RowMetrics::ApplyRow(m_containerRow);
    m_containerRow->setToolTip(PropertiesPanel::tr("Attached shape"));
    auto* containerLayout = new QHBoxLayout(m_containerRow);
    containerLayout->setContentsMargins(0, 0, 0, 0);
    containerLayout->setSpacing(4);
    auto* containerIcon = new QToolButton(m_containerRow);
    containerIcon->setObjectName(QStringLiteral("ItemRowIcon"));
    containerIcon->setIcon(IconFactory::Make(IconId::TEXT, QColor(139, 144, 156), RowMetrics::GlyphSize()));
    containerIcon->setIconSize(QSize(RowMetrics::GlyphSize(), RowMetrics::GlyphSize()));
    containerIcon->setFixedSize(RowMetrics::IconButtonSize());
    containerIcon->setAutoRaise(true);
    containerIcon->setFocusPolicy(Qt::NoFocus);
    containerIcon->setToolTip(PropertiesPanel::tr("Attached shape"));
    containerLayout->addWidget(containerIcon);
    m_containerLabel = new QLabel(m_containerRow);
    m_containerLabel->setObjectName(QStringLiteral("ItemContainerLabel"));
    m_containerLabel->setTextFormat(Qt::PlainText);
    containerLayout->addWidget(m_containerLabel, 1);
    m_containerUnbind = new QToolButton(m_containerRow);
    m_containerUnbind->setObjectName(QStringLiteral("ItemContainerUnbind"));
    m_containerUnbind->setText(PropertiesPanel::tr("Unbind"));
    m_containerUnbind->setToolTip(PropertiesPanel::tr("Attached shape"));
    m_containerUnbind->setAutoRaise(true);
    containerLayout->addWidget(m_containerUnbind);
    connect(m_containerUnbind, &QToolButton::clicked, this, [this]() {
        if (!m_refreshing && m_item) {
            emit ContainerUnbindChosen();
        }
    });
    // 位置预设：选中即落位并立刻归位到占位项。位置可被自由拖到任意处，
    // 下拉只表达动作，不表达当前状态，因此不做选中回显。
    m_containerPlacement = new QComboBox(m_containerRow);
    m_containerPlacement->setObjectName(QStringLiteral("ItemContainerPlacement"));
    m_containerPlacement->addItem(PropertiesPanel::tr("Place at"), -1);
    m_containerPlacement->addItem(PropertiesPanel::tr("Top"), static_cast<int>(ContainerTextPlacement::Top));
    m_containerPlacement->addItem(PropertiesPanel::tr("Bottom"), static_cast<int>(ContainerTextPlacement::Bottom));
    m_containerPlacement->addItem(PropertiesPanel::tr("Center"), static_cast<int>(ContainerTextPlacement::Center));
    m_containerPlacement->addItem(PropertiesPanel::tr("Left"), static_cast<int>(ContainerTextPlacement::Left));
    m_containerPlacement->addItem(PropertiesPanel::tr("Right"), static_cast<int>(ContainerTextPlacement::Right));
    containerLayout->addWidget(m_containerPlacement);
    connect(m_containerPlacement, &QComboBox::activated, this, [this](int index) {
        const int placement = m_containerPlacement->itemData(index).toInt();
        if (!m_refreshing && m_item && placement >= 0) {
            emit ContainerPlacementChosen(placement);
        }
        m_containerPlacement->setCurrentIndex(0);
    });
    m_containerRow->setVisible(false);
    layout->addWidget(m_containerRow);

    m_layerRow = new LayerHeightRow(this);
    layout->addWidget(m_layerRow);

    // 锁定行：只拒改不拒选；锁住的图元仍能从这里和右键菜单解开。
    m_lockRow = new QWidget(this);
    m_lockRow->setObjectName(QStringLiteral("ItemLockRow"));
    RowMetrics::ApplyRow(m_lockRow);
    auto* lockLayout = new QHBoxLayout(m_lockRow);
    lockLayout->setContentsMargins(0, 0, 0, 0);
    lockLayout->setSpacing(4);
    auto* lockIcon = new QToolButton(m_lockRow);
    lockIcon->setObjectName(QStringLiteral("ItemRowIcon"));
    lockIcon->setIcon(IconFactory::Make(IconId::LOCK, QColor(139, 144, 156), RowMetrics::GlyphSize()));
    lockIcon->setIconSize(QSize(RowMetrics::GlyphSize(), RowMetrics::GlyphSize()));
    lockIcon->setFixedSize(RowMetrics::IconButtonSize());
    lockIcon->setAutoRaise(true);
    lockIcon->setFocusPolicy(Qt::NoFocus);
    lockIcon->setToolTip(PropertiesPanel::tr("Lock item"));
    lockLayout->addWidget(lockIcon);
    m_lockCheck = new QCheckBox(PropertiesPanel::tr("Lock item (selectable, not editable)"), m_lockRow);
    m_lockCheck->setObjectName(QStringLiteral("ItemLockCheck"));
    m_lockCheck->setToolTip(PropertiesPanel::tr("Lock item (selectable, not editable)"));
    // 半选只在多选且部分锁定时出现（见 Refresh），平时保持两态，第一次点击就直接是对勾 / 取消。
    m_lockCheck->setTristate(false);
    connect(m_lockCheck, &QCheckBox::clicked, this, [this]() {
        if (m_refreshing || m_lockTargetCount <= 0) {
            return;
        }
        // 点击的语义看集合原来的状态：没全锁就锁全，已全锁就解全；半选那一档只是回显。
        emit LockChosen(!m_lockAllLocked);
    });
    lockLayout->addWidget(m_lockCheck, 1);
    layout->addWidget(m_lockRow);

    // 链接行：写进图元 JSON 的 link 字段，导出 Excalidraw 时原样带出。
    m_linkRow = new QWidget(this);
    m_linkRow->setObjectName(QStringLiteral("ItemLinkRow"));
    RowMetrics::ApplyRow(m_linkRow);
    auto* linkLayout = new QHBoxLayout(m_linkRow);
    linkLayout->setContentsMargins(0, 0, 0, 0);
    linkLayout->setSpacing(4);
    auto* linkIcon = new QToolButton(m_linkRow);
    linkIcon->setObjectName(QStringLiteral("ItemRowIcon"));
    linkIcon->setIcon(IconFactory::Make(IconId::LINK, QColor(139, 144, 156), RowMetrics::GlyphSize()));
    linkIcon->setIconSize(QSize(RowMetrics::GlyphSize(), RowMetrics::GlyphSize()));
    linkIcon->setFixedSize(RowMetrics::IconButtonSize());
    linkIcon->setAutoRaise(true);
    linkIcon->setFocusPolicy(Qt::NoFocus);
    linkIcon->setToolTip(PropertiesPanel::tr("Link"));
    linkLayout->addWidget(linkIcon);
    m_linkEdit = new QLineEdit(m_linkRow);
    m_linkEdit->setObjectName(QStringLiteral("ItemLinkEdit"));
    m_linkEdit->setPlaceholderText(PropertiesPanel::tr("https://…"));
    m_linkEdit->setToolTip(PropertiesPanel::tr("Link"));
    connect(m_linkEdit, &QLineEdit::editingFinished, this, [this]() {
        const QString link = m_linkEdit->text().trimmed();
        if (!m_refreshing && m_item && link != m_item->Link()) {
            emit LinkChosen(link);
        }
    });
    linkLayout->addWidget(m_linkEdit, 1);
    m_linkOpen = new QToolButton(m_linkRow);
    m_linkOpen->setObjectName(QStringLiteral("ItemLinkOpen"));
    m_linkOpen->setText(PropertiesPanel::tr("Open"));
    m_linkOpen->setAutoRaise(true);
    m_linkOpen->setToolTip(PropertiesPanel::tr("Open link"));
    m_linkOpen->setEnabled(false);
    connect(m_linkOpen, &QToolButton::clicked, this, [this]() {
        const QUrl url = QUrl::fromUserInput(m_linkEdit->text().trimmed());
        if (url.isValid() && !url.scheme().isEmpty()) {
            QDesktopServices::openUrl(url);
        }
    });
    connect(m_linkEdit, &QLineEdit::textChanged, this,
            [this](const QString& text) { m_linkOpen->setEnabled(!text.trimmed().isEmpty()); });
    linkLayout->addWidget(m_linkOpen);
    layout->addWidget(m_linkRow);

    // 备注行：来源标注与用户说明共用，写进图元 JSON 的 remark 字段；同样只对单选开放。
    m_remarkRow = new QWidget(this);
    m_remarkRow->setObjectName(QStringLiteral("ItemRemarkRow"));
    RowMetrics::ApplyRow(m_remarkRow);
    auto* remarkLayout = new QHBoxLayout(m_remarkRow);
    remarkLayout->setContentsMargins(0, 0, 0, 0);
    remarkLayout->setSpacing(4);
    auto* remarkIcon = new QToolButton(m_remarkRow);
    remarkIcon->setObjectName(QStringLiteral("ItemRowIcon"));
    remarkIcon->setIcon(IconFactory::Make(IconId::TEXT, QColor(139, 144, 156), RowMetrics::GlyphSize()));
    remarkIcon->setIconSize(QSize(RowMetrics::GlyphSize(), RowMetrics::GlyphSize()));
    remarkIcon->setFixedSize(RowMetrics::IconButtonSize());
    remarkIcon->setAutoRaise(true);
    remarkIcon->setFocusPolicy(Qt::NoFocus);
    remarkIcon->setToolTip(PropertiesPanel::tr("Remark"));
    remarkLayout->addWidget(remarkIcon);
    m_remarkEdit = new QLineEdit(m_remarkRow);
    m_remarkEdit->setObjectName(QStringLiteral("ItemRemarkEdit"));
    m_remarkEdit->setPlaceholderText(PropertiesPanel::tr("Where it came from"));
    m_remarkEdit->setToolTip(PropertiesPanel::tr("Remark"));
    m_remarkEdit->setMaxLength(1000);
    connect(m_remarkEdit, &QLineEdit::editingFinished, this, [this]() {
        const QString remark = m_remarkEdit->text().trimmed();
        if (!m_refreshing && m_item && remark != m_item->Remark()) {
            emit RemarkChosen(remark);
        }
    });
    remarkLayout->addWidget(m_remarkEdit, 1);
    layout->addWidget(m_remarkRow);

    connect(m_nameRow, &TextValueRow::textChosen, this, [this](const QString& name) {
        if (!m_refreshing && m_item && name != m_item->Name()) {
            emit nameChosen(name);
        }
    });
    connect(m_layerRow, &LayerHeightRow::layerChosen, this, [this](int layerId) {
        if (!m_refreshing && m_item && layerId != m_item->LayerId()) {
            emit layerChosen(layerId);
        }
    });
    connect(m_layerRow, &LayerHeightRow::heightChosen, this, [this](int height) {
        if (!m_refreshing && m_item && height != m_item->ZOrder()) {
            emit heightChosen(height);
        }
    });
}

QWidget* PropertiesPanelIdentityCard::TakeRemarkRow()
{
    // 备注行在这里构造，但要排在几何属性之后，所以由属性面板取走再挂到自己的布局里。
    if (m_remarkRow == nullptr) {
        return nullptr;
    }
    if (QLayout* rowLayout = m_remarkRow->parentWidget() ? m_remarkRow->parentWidget()->layout() : nullptr) {
        rowLayout->removeWidget(m_remarkRow);
    }
    return m_remarkRow;
}

void PropertiesPanelIdentityCard::Refresh(CanvasScene* scene, const QList<CanvasItem*>& items)
{
    m_scene = scene;
    // 名称 / 类型 / 图层 / 链接改成同一个值时对多个图元没有意义，按单选口径只取首个；
    // 锁定行则作用于整个选中集合，多选时仍保留。
    CanvasItem* item = items.size() == 1 ? items.first() : nullptr;
    m_item = item;
    const bool enabled = scene && !items.isEmpty();
    setEnabled(enabled);

    // 类型行只对可互换的三型开放；其它图元（含多选、无选中）整行隐藏，
    // 不给一个选了也没用的下拉。
    const QString kind = item ? ItemTypeConversion::TypeOf(item) : QString();
    const bool convertible = enabled && !kind.isEmpty();
    m_typeRow->setVisible(convertible);
    m_lockRow->setVisible(enabled);
    m_linkRow->setVisible(enabled && item != nullptr);
    m_remarkRow->setVisible(enabled && item != nullptr);

    // 所属图形行只对已绑定容器的文字出现；容器被删掉时仍显示原 uid，便于看出是孤儿。
    TextItem* text = dynamic_cast<TextItem*>(item);
    const bool hasContainer = enabled && text && !text->ContainerUid().isEmpty();
    m_containerRow->setVisible(hasContainer);
    m_nameRow->setVisible(enabled && item != nullptr);
    m_layerRow->setVisible(enabled && item != nullptr);

    if (!enabled) {
        m_refreshing = true;
        m_lockTargetCount = 0;
        m_lockAllLocked = false;
        m_lockCheck->setTristate(false);
        m_lockCheck->setCheckState(Qt::Unchecked);
        m_containerLabel->clear();
        m_nameRow->Refresh(QString());
        m_linkEdit->clear();
        m_linkOpen->setEnabled(false);
        m_remarkEdit->clear();
        m_layerRow->Refresh(nullptr, 0, 0, 0);
        m_refreshing = false;
        return;
    }

    m_refreshing = true;
    // 锁定是集合属性：全部锁定才勾上，部分锁定显示半选，一个都没锁就是空。
    int lockedCount = 0;
    for (CanvasItem* target : items) {
        if (target->IsLocked()) {
            ++lockedCount;
        }
    }
    m_lockTargetCount = items.size();
    m_lockAllLocked = lockedCount == items.size();
    // 只有“部分锁定”才用三态显示半选；其余保持两态，避免第一次点击先落到灰色半选档。
    m_lockCheck->setTristate(lockedCount > 0 && !m_lockAllLocked);
    m_lockCheck->setCheckState(m_lockAllLocked ? Qt::Checked
                                               : (lockedCount > 0 ? Qt::PartiallyChecked : Qt::Unchecked));

    if (item) {
        if (hasContainer) {
            CanvasItem* container = scene->ItemByUid(text->ContainerUid());
            m_containerLabel->setText(container ? container->Name() : text->ContainerUid());
        } else {
            m_containerLabel->clear();
        }
        if (convertible) {
            const int index = m_typeCombo->findData(kind);
            if (index >= 0) {
                m_typeCombo->setCurrentIndex(index);
            }
        }
        m_nameRow->Refresh(item->Name());
        if (!m_linkEdit->hasFocus()) {
            m_linkEdit->setText(item->Link());
        }
        m_linkOpen->setEnabled(!m_linkEdit->text().trimmed().isEmpty());
        if (!m_remarkEdit->hasFocus()) {
            m_remarkEdit->setText(item->Remark());
        }

        // 与属性窗一致：同层最高高度上再加一格；不改当前值，允许保留下来的空洞。
        int maximum = 0;
        for (CanvasItem* peer : scene->LayerItems(item->LayerId())) {
            maximum = qMax(maximum, peer->ZOrder());
        }
        m_layerRow->Refresh(scene, item->LayerId(), item->ZOrder(), qMax(maximum + 1, item->ZOrder()));
    }
    m_refreshing = false;
}
