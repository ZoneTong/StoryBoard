#include "items/properties/TextAttributes.h"

#include <QFontMetricsF>
#include <QJsonValue>
#include <QStringList>

namespace {

constexpr qreal PADDING = 12.0;
constexpr qreal DEFAULT_POINT_SIZE = 32.0;
constexpr qreal MINIMUM_WIDTH = 64.0;
constexpr qreal MINIMUM_HEIGHT = 32.0;

QFont NormalizedFont(QFont font)
{
    if (font.pointSizeF() <= 0.0) {
        font.setPointSizeF(DEFAULT_POINT_SIZE);
    }
    return font;
}

QColor NormalizedColor(const QColor& color)
{
    return color.isValid() ? color : QColor(30, 41, 59);
}

} // namespace

QString TextAttributes::AlignKey(TextAlign align)
{
    switch (align) {
    case TextAlign::CENTER:
        return QStringLiteral("center");
    case TextAlign::RIGHT:
        return QStringLiteral("right");
    case TextAlign::LEFT:
        break;
    }
    return QStringLiteral("left");
}

TextAlign TextAttributes::AlignFromKey(const QString& key, TextAlign fallback)
{
    if (key == QStringLiteral("center")) {
        return TextAlign::CENTER;
    }
    if (key == QStringLiteral("right")) {
        return TextAlign::RIGHT;
    }
    if (key == QStringLiteral("left")) {
        return TextAlign::LEFT;
    }
    return fallback;
}

QFont TextAttributes::DefaultFont(qreal pointSize)
{
    QFont font;
    font.setFamily(QStringLiteral("Microsoft YaHei UI"));
    font.setPointSizeF(pointSize > 0.0 ? pointSize : DEFAULT_POINT_SIZE);
    return font;
}

TextAttributes::TextAttributes()
{
    m_font = DefaultFont();
    m_baseSize = Measure(QString(), m_font);
}

void TextAttributes::SetTextContent(const QString& text)
{
    SetTextFormat(text, m_font, m_color);
}

void TextAttributes::SetTextFont(const QFont& font)
{
    SetTextFormat(m_text, font, m_color);
}

void TextAttributes::SetTextColor(const QColor& color)
{
    SetTextFormat(m_text, m_font, color);
}

void TextAttributes::SetTextAlignMode(TextAlign align)
{
    m_align = align;
    m_alignExplicit = true;
    TextChanged();
}

void TextAttributes::SetTextVertical(bool vertical)
{
    if (m_vertical == vertical) {
        return;
    }
    m_vertical = vertical;
    m_baseSize = Measure(m_text, m_font, m_vertical);
    TextChanged();
}

void TextAttributes::SetTextFormat(const QString& text, const QFont& font, const QColor& color)
{
    m_text = text;
    m_font = NormalizedFont(font);
    m_color = NormalizedColor(color);
    m_baseSize = Measure(m_text, m_font, m_vertical);
    TextChanged();
}

TextAttributesState TextAttributes::TextAttributeState() const
{
    return TextAttributesState{m_text, m_font, m_color, m_baseSize, m_align, m_vertical, m_alignExplicit};
}

void TextAttributes::ApplyTextAttributeState(const TextAttributesState& state)
{
    m_text = state.text;
    m_font = NormalizedFont(state.font);
    m_color = NormalizedColor(state.color);
    m_align = state.align;
    // 显式与否随状态一起来：撤销一次"容器文字自动居中"不能把用户的左 / 右对齐判成没选过，
    // 反过来也不能把从没选过的对齐洗成显式。
    m_alignExplicit = state.alignExplicit;
    m_vertical = state.vertical;
    m_baseSize = state.baseSize.isEmpty() ? Measure(m_text, m_font, m_vertical) : state.baseSize;
    TextChanged();
}

void TextAttributes::WriteTextJson(QJsonObject& json) const
{
    json.insert(QStringLiteral("text"), m_text);
    json.insert(QStringLiteral("color"), m_color.name(QColor::HexArgb));
    json.insert(QStringLiteral("fontFamily"), m_font.family());
    json.insert(QStringLiteral("fontSize"), m_font.pointSizeF());
    json.insert(QStringLiteral("fontWeight"), static_cast<int>(m_font.weight()));
    json.insert(QStringLiteral("italic"), m_font.italic());
    json.insert(QStringLiteral("underline"), m_font.underline());
    json.insert(QStringLiteral("strikeOut"), m_font.strikeOut());
    json.insert(QStringLiteral("textAlign"), AlignKey(m_align));
    // 对齐是"用户选的"还是"容器文字兜底居中"必须落盘，否则重载后容器文字会把
    // 用户显式选过的对齐重新当成未选过。
    json.insert(QStringLiteral("textAlignExplicit"), m_alignExplicit);
    json.insert(QStringLiteral("vertical"), m_vertical);
    json.insert(QStringLiteral("baseWidth"), m_baseSize.width());
    json.insert(QStringLiteral("baseHeight"), m_baseSize.height());
}

void TextAttributes::ReadTextJson(const QJsonObject& json, TextAlign fallbackAlign)
{
    m_text = json.value(QStringLiteral("text")).toString();

    m_font.setFamily(json.value(QStringLiteral("fontFamily")).toString(QStringLiteral("Microsoft YaHei UI")));
    const qreal pointSize = json.value(QStringLiteral("fontSize")).toDouble(DEFAULT_POINT_SIZE);
    m_font.setPointSizeF(qBound<qreal>(6.0, pointSize, 400.0));
    const int weight = json.value(QStringLiteral("fontWeight")).toInt(static_cast<int>(QFont::Normal));
    m_font.setWeight(static_cast<QFont::Weight>(qBound(1, weight, 1000)));
    m_font.setItalic(json.value(QStringLiteral("italic")).toBool(false));
    m_font.setUnderline(json.value(QStringLiteral("underline")).toBool(false));
    m_font.setStrikeOut(json.value(QStringLiteral("strikeOut")).toBool(false));

    m_color = QColor(json.value(QStringLiteral("color")).toString(QStringLiteral("#ff1e293b")));
    if (!m_color.isValid()) {
        m_color = QColor(30, 41, 59);
    }

    // 有键按键；旧文件没有这个键，但写了 textAlign 的说明当年由设置器写入（显式），
    // 只有两者都没有才是纯兜底值。
    m_alignExplicit =
        json.value(QStringLiteral("textAlignExplicit")).toBool(json.contains(QStringLiteral("textAlign")));
    m_align = AlignFromKey(json.value(QStringLiteral("textAlign")).toString(), fallbackAlign);
    m_vertical = json.value(QStringLiteral("vertical")).toBool(false);

    const QSizeF storedBase(json.value(QStringLiteral("baseWidth")).toDouble(0.0),
                            json.value(QStringLiteral("baseHeight")).toDouble(0.0));
    m_baseSize =
        (storedBase.width() > 0.0 && storedBase.height() > 0.0) ? storedBase : Measure(m_text, m_font, m_vertical);
    TextChanged();
}

QSizeF TextAttributes::Measure(const QString& text, const QFont& font, bool vertical)
{
    const QFont effective = NormalizedFont(font);
    const QFontMetricsF metrics(effective);
    const QStringList lines = text.split(QLatin1Char('\n'), Qt::KeepEmptyParts);

    if (vertical) {
        // 单列式竖排：一列一个字，列自右向左，因此宽度按列数、高度按最长一列的字数算。
        const qreal columnWidth = metrics.height();
        const qreal step = metrics.lineSpacing();
        const int columnCount = qMax(1, lines.size());
        qreal tallest = metrics.height();
        for (const QString& column : lines) {
            const int characterCount = qMax(0, column.size());
            const qreal height = metrics.ascent() + metrics.descent() + step * qMax(0, characterCount - 1);
            tallest = qMax(tallest, height);
        }
        return QSizeF(qMax<qreal>(MINIMUM_WIDTH, columnWidth * columnCount + 2.0 * PADDING),
                      qMax<qreal>(MINIMUM_HEIGHT, tallest + 2.0 * PADDING));
    }

    qreal width = 0.0;
    for (const QString& line : lines) {
        width = qMax(width, metrics.horizontalAdvance(line));
    }
    qreal height = metrics.lineSpacing() * qMax(1, lines.size());
    if (height <= 0.0) {
        height = metrics.height();
    }

    return QSizeF(qMax<qreal>(MINIMUM_WIDTH, width + 2.0 * PADDING),
                  qMax<qreal>(MINIMUM_HEIGHT, height + 2.0 * PADDING));
}
