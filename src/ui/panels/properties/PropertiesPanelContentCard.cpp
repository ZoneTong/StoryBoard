#include "ui/panels/properties/PropertiesPanelContentCard.h"

#include "items/CanvasItem.h"
#include "items/properties/ItemStyleVisuals.h"
#include "items/text/TextItem.h"
#include "ui/icons/IconFactory.h"
#include "ui/panels/properties/PropertiesPanel.h"
#include "ui/widgets/RowMetrics.h"

#include <QColorDialog>
#include <QFontComboBox>
#include <QHBoxLayout>
#include <QLineEdit>
#include <QSpinBox>
#include <QToolButton>
#include <QVBoxLayout>
#include <utility>

namespace {


QToolButton* MakeRowIcon(IconId id, QWidget* parent)
{
    auto* button = new QToolButton(parent);
    button->setObjectName(QStringLiteral("ItemRowIcon"));
    button->setIcon(IconFactory::Make(id, QColor(139, 144, 156), RowMetrics::GlyphSize()));
    button->setIconSize(QSize(RowMetrics::GlyphSize(), RowMetrics::GlyphSize()));
    button->setFixedSize(RowMetrics::IconButtonSize());
    button->setAutoRaise(true);
    button->setFocusPolicy(Qt::NoFocus);
    return button;
}

QToolButton* MakeSwatch(const QColor& color, QWidget* parent)
{
    auto* button = new QToolButton(parent);
    button->setObjectName(QStringLiteral("ItemTextColorSwatch"));
    button->setFixedSize(RowMetrics::IconButtonSize());
    button->setCheckable(true);
    button->setToolTip(color.name(QColor::HexRgb).toUpper());
    button->setStyleSheet(QStringLiteral("QToolButton { border: 1px solid #CBD5E1; border-radius: 3px; "
                                         "background: %1; } QToolButton:hover { border-color: #2563EB; } "
                                         "QToolButton:checked { border: 2px solid #1D4ED8; }")
                              .arg(color.name(QColor::HexArgb)));
    button->setProperty("swatchColor", color);
    return button;
}

} // namespace

PropertiesPanelContentCard::PropertiesPanelContentCard(QWidget* parent) : QWidget(parent)
{
    auto* outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->setSpacing(2);

    m_textContentRow = new QWidget(this);
    RowMetrics::ApplyRow(m_textContentRow);
    m_textContentRow->setObjectName(QStringLiteral("ItemTextContentRow"));
    auto* contentLayout = new QHBoxLayout(m_textContentRow);
    contentLayout->setContentsMargins(0, 0, 0, 0);
    contentLayout->setSpacing(4);
    QToolButton* contentIcon = MakeRowIcon(IconId::TEXT, m_textContentRow);
    contentIcon->setToolTip(PropertiesPanel::tr("Text content"));
    contentLayout->addWidget(contentIcon);
    m_textEdit = new QLineEdit(m_textContentRow);
    m_textEdit->setObjectName(QStringLiteral("ItemTextContentEdit"));
    m_textEdit->setPlaceholderText(PropertiesPanel::tr("Text content"));
    m_textEdit->setToolTip(PropertiesPanel::tr("Edit the selected text"));
    connect(m_textEdit, &QLineEdit::editingFinished, this, [this]() {
        if (!m_refreshing) {
            emit textContentChosen(m_textEdit->text());
        }
    });
    contentLayout->addWidget(m_textEdit, 1);
    outer->addWidget(m_textContentRow);

    m_textFontRow = new QWidget(this);
    RowMetrics::ApplyRow(m_textFontRow);
    m_textFontRow->setObjectName(QStringLiteral("ItemTextFontRow"));
    auto* fontLayout = new QHBoxLayout(m_textFontRow);
    fontLayout->setContentsMargins(0, 0, 0, 0);
    fontLayout->setSpacing(3);
    QToolButton* fontIcon = MakeRowIcon(IconId::TEXT, m_textFontRow);
    fontIcon->setToolTip(PropertiesPanel::tr("Font"));
    fontLayout->addWidget(fontIcon);
    m_fontCombo = new QFontComboBox(m_textFontRow);
    m_fontCombo->setObjectName(QStringLiteral("ItemTextFontCombo"));
    m_fontCombo->setToolTip(PropertiesPanel::tr("Font"));
    // 字体下拉的自然宽度按最长字体名算，会把这一行撑到比背景图片行宽一倍；
    // 改按最小内容长度估算，长字体名省略显示，完整名字留在提示里。
    m_fontCombo->setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    m_fontCombo->setMinimumContentsLength(6);
    m_fontCombo->setMinimumWidth(88);
    m_fontCombo->setMaximumWidth(132);
    fontLayout->addWidget(m_fontCombo, 1);
    m_fontSizeSpin = new QSpinBox(m_textFontRow);
    m_fontSizeSpin->setObjectName(QStringLiteral("ItemTextFontSizeSpin"));
    m_fontSizeSpin->setRange(6, 96);
    m_fontSizeSpin->setSuffix(QStringLiteral(" pt"));
    m_fontSizeSpin->setToolTip(PropertiesPanel::tr("Font size"));
    m_fontSizeSpin->setFixedWidth(62);
    fontLayout->addWidget(m_fontSizeSpin);
    m_boldButton = new QToolButton(m_textFontRow);
    m_boldButton->setObjectName(QStringLiteral("ItemTextBoldButton"));
    m_boldButton->setText(QStringLiteral("B"));
    m_boldButton->setCheckable(true);
    m_boldButton->setFixedSize(RowMetrics::IconButtonSize());
    m_boldButton->setToolTip(PropertiesPanel::tr("Bold"));
    QFont boldFont = m_boldButton->font();
    boldFont.setBold(true);
    m_boldButton->setFont(boldFont);
    fontLayout->addWidget(m_boldButton);
    m_italicButton = new QToolButton(m_textFontRow);
    m_italicButton->setObjectName(QStringLiteral("ItemTextItalicButton"));
    m_italicButton->setText(QStringLiteral("I"));
    m_italicButton->setCheckable(true);
    m_italicButton->setFixedSize(RowMetrics::IconButtonSize());
    m_italicButton->setToolTip(PropertiesPanel::tr("Italic"));
    QFont italicFont = m_italicButton->font();
    italicFont.setItalic(true);
    m_italicButton->setFont(italicFont);
    fontLayout->addWidget(m_italicButton);
    // 下划线 / 删除线：字体位已进 JSON，这里只补两个开关。
    m_underlineButton = new QToolButton(m_textFontRow);
    m_underlineButton->setObjectName(QStringLiteral("ItemTextUnderlineButton"));
    m_underlineButton->setText(QStringLiteral("U"));
    m_underlineButton->setCheckable(true);
    m_underlineButton->setFixedSize(RowMetrics::IconButtonSize());
    m_underlineButton->setToolTip(PropertiesPanel::tr("Underline"));
    QFont underlineFont = m_underlineButton->font();
    underlineFont.setUnderline(true);
    m_underlineButton->setFont(underlineFont);
    fontLayout->addWidget(m_underlineButton);
    m_strikeOutButton = new QToolButton(m_textFontRow);
    m_strikeOutButton->setObjectName(QStringLiteral("ItemTextStrikeOutButton"));
    m_strikeOutButton->setText(QStringLiteral("S"));
    m_strikeOutButton->setCheckable(true);
    m_strikeOutButton->setFixedSize(RowMetrics::IconButtonSize());
    m_strikeOutButton->setToolTip(PropertiesPanel::tr("Strike out"));
    QFont strikeFont = m_strikeOutButton->font();
    strikeFont.setStrikeOut(true);
    m_strikeOutButton->setFont(strikeFont);
    fontLayout->addWidget(m_strikeOutButton);
    connect(m_fontCombo, &QFontComboBox::currentFontChanged, this, [this]() { EmitFontChanged(); });
    connect(m_fontSizeSpin, &QSpinBox::valueChanged, this, [this]() { EmitFontChanged(); });
    connect(m_boldButton, &QToolButton::toggled, this, [this]() { EmitFontChanged(); });
    connect(m_italicButton, &QToolButton::toggled, this, [this]() { EmitFontChanged(); });
    connect(m_underlineButton, &QToolButton::toggled, this, [this]() { EmitFontChanged(); });
    connect(m_strikeOutButton, &QToolButton::toggled, this, [this]() { EmitFontChanged(); });
    outer->addWidget(m_textFontRow);

    m_textLayoutRow = MakeTextLayoutRow();
    outer->addWidget(m_textLayoutRow);

    m_textColorRow = MakeTextColorRow();
    outer->addWidget(m_textColorRow);

    hide();
}

QWidget* PropertiesPanelContentCard::MakeTextLayoutRow()
{
    auto* row = new QWidget(this);
    RowMetrics::ApplyRow(row);
    row->setObjectName(QStringLiteral("ItemTextLayoutRow"));
    auto* layout = new QHBoxLayout(row);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(1);

    QToolButton* icon = MakeRowIcon(IconId::TEXT, row);
    icon->setToolTip(PropertiesPanel::tr("Text alignment and direction"));
    layout->addWidget(icon);

    auto addAlign = [this, row, layout](int align, IconId id, const QString& objectName, const QString& tip) {
        QToolButton* button = new QToolButton(row);
        button->setObjectName(objectName);
        button->setCheckable(true);
        button->setAutoExclusive(true);
        button->setFixedSize(RowMetrics::IconButtonSize());
        button->setIconSize(QSize(RowMetrics::GlyphSize(), RowMetrics::GlyphSize()));
        button->setIcon(IconFactory::Make(id, QColor(58, 64, 80), RowMetrics::GlyphSize()));
        button->setToolTip(tip);
        connect(button, &QToolButton::clicked, this, [this, align]() {
            if (!m_refreshing) {
                emit textAlignChosen(align);
            }
        });
        layout->addWidget(button);
        m_alignButtons.append(button);
    };
    addAlign(0, IconId::ALIGN_LEFT, QStringLiteral("ItemTextAlignLeftButton"), PropertiesPanel::tr("Align text left"));
    addAlign(1, IconId::ALIGN_CENTER_H, QStringLiteral("ItemTextAlignCenterButton"),
             PropertiesPanel::tr("Center text"));
    addAlign(2, IconId::ALIGN_RIGHT, QStringLiteral("ItemTextAlignRightButton"),
             PropertiesPanel::tr("Align text right"));

    m_verticalButton = new QToolButton(row);
    m_verticalButton->setObjectName(QStringLiteral("ItemTextVerticalButton"));
    m_verticalButton->setText(QStringLiteral("V"));
    m_verticalButton->setCheckable(true);
    m_verticalButton->setFixedSize(RowMetrics::IconButtonSize());
    m_verticalButton->setToolTip(PropertiesPanel::tr("Vertical text (one column, right to left)"));
    connect(m_verticalButton, &QToolButton::toggled, this, [this](bool checked) {
        if (!m_refreshing) {
            emit textVerticalChosen(checked);
        }
    });
    layout->addWidget(m_verticalButton);
    layout->addStretch(1);
    return row;
}

QWidget* PropertiesPanelContentCard::MakeTextColorRow()
{
    auto* row = new QWidget(this);
    RowMetrics::ApplyRow(row);
    row->setObjectName(QStringLiteral("ItemTextColorRow"));
    auto* layout = new QHBoxLayout(row);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(1);

    QToolButton* icon = MakeRowIcon(IconId::PALETTE, row);
    icon->setToolTip(PropertiesPanel::tr("Text color"));
    layout->addWidget(icon);

    // 色块 20px 后 8 个预设也放得下，与填充 / 描边颜色行取同一组颜色。
    const QStringList presets = {QStringLiteral("#1E293B"), QStringLiteral("#EF4444"), QStringLiteral("#F97316"),
                                 QStringLiteral("#EAB308"), QStringLiteral("#22C55E"), QStringLiteral("#14B8A6"),
                                 QStringLiteral("#3B82F6"), QStringLiteral("#8B5CF6")};
    for (const QString& hex : presets) {
        const QColor color(hex);
        QToolButton* swatch = MakeSwatch(color, row);
        connect(swatch, &QToolButton::clicked, this, [this, color]() {
            if (!m_refreshing) {
                emit textColorChosen(color);
            }
        });
        m_textColorSwatches.append(swatch);
        layout->addWidget(swatch);
    }

    m_textColorButton = new QToolButton(row);
    m_textColorButton->setObjectName(QStringLiteral("ItemTextColorButton"));
    m_textColorButton->setFixedSize(RowMetrics::IconButtonSize());
    m_textColorButton->setIconSize(QSize(RowMetrics::GlyphSize(), RowMetrics::GlyphSize()));
    m_textColorButton->setIcon(ItemStyleVisuals::FillColorIcon(m_textColorFallback, RowMetrics::GlyphSize()));
    m_textColorButton->setToolTip(PropertiesPanel::tr("Text color"));
    connect(m_textColorButton, &QToolButton::clicked, this, [this]() {
        const QColor chosen = QColorDialog::getColor(m_textColorFallback, this, PropertiesPanel::tr("Text color"),
                                                     QColorDialog::ShowAlphaChannel);
        if (chosen.isValid() && !m_refreshing) {
            emit textColorChosen(chosen);
        }
    });
    layout->addWidget(m_textColorButton);
    layout->addStretch(1);
    return row;
}

void PropertiesPanelContentCard::Refresh(const QList<TextItem*>& texts)
{
    m_refreshing = true;

    const bool hasText = !texts.isEmpty();
    m_textContentRow->setVisible(hasText);
    m_textFontRow->setVisible(hasText);
    m_textLayoutRow->setVisible(hasText);
    m_textColorRow->setVisible(hasText);
    if (hasText) {
        TextItem* first = texts.first();
        m_textFont = first->TextFont();
        if (!m_textEdit->hasFocus()) {
            m_textEdit->setText(first->TextContent());
        }
        m_fontCombo->setCurrentFont(m_textFont);
        // 下拉被收窄后长字体名会被省略，完整族名放到提示里，仍能看清当前字体。
        m_fontCombo->setToolTip(m_textFont.family());
        m_fontSizeSpin->setValue(qMax(1, qRound(m_textFont.pointSizeF())));
        m_boldButton->setChecked(m_textFont.bold());
        m_italicButton->setChecked(m_textFont.italic());
        m_underlineButton->setChecked(m_textFont.underline());
        m_strikeOutButton->setChecked(m_textFont.strikeOut());

        const int alignIndex = static_cast<int>(first->TextAlignMode());
        if (alignIndex >= 0 && alignIndex < m_alignButtons.size()) {
            m_alignButtons.at(alignIndex)->setChecked(true);
        }
        // 容器文字的排版由容器定，竖排开关对它无效。
        bool allContainer = true;
        for (TextItem* text : texts) {
            if (text->ContainerUid().isEmpty()) {
                allContainer = false;
                break;
            }
        }
        m_verticalButton->setEnabled(!allContainer);
        m_verticalButton->setChecked(!allContainer && first->IsVerticalText());
        m_textColorFallback = first->TextColor();
        for (QToolButton* swatch : std::as_const(m_textColorSwatches)) {
            const QColor color = swatch->property("swatchColor").value<QColor>();
            swatch->setChecked(color.rgb() == m_textColorFallback.rgb());
        }
        if (m_textColorButton) {
            m_textColorButton->setIcon(ItemStyleVisuals::FillColorIcon(m_textColorFallback, RowMetrics::GlyphSize()));
            m_textColorButton->setToolTip(m_textColorFallback.name(QColor::HexRgb).toUpper());
        }
    }

    setVisible(hasText);
    m_refreshing = false;
}

QFont PropertiesPanelContentCard::ComposedFont() const
{
    QFont font = m_textFont;
    if (m_fontCombo) {
        font.setFamily(m_fontCombo->currentFont().family());
    }
    if (m_fontSizeSpin) {
        font.setPointSize(m_fontSizeSpin->value());
    }
    if (m_boldButton) {
        font.setBold(m_boldButton->isChecked());
    }
    if (m_italicButton) {
        font.setItalic(m_italicButton->isChecked());
    }
    if (m_underlineButton) {
        font.setUnderline(m_underlineButton->isChecked());
    }
    if (m_strikeOutButton) {
        font.setStrikeOut(m_strikeOutButton->isChecked());
    }
    return font;
}

void PropertiesPanelContentCard::EmitFontChanged()
{
    if (!m_refreshing) {
        emit textFontChosen(ComposedFont());
    }
}
