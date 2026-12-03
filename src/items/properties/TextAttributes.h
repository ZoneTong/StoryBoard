#pragma once

#include <QColor>
#include <QFont>
#include <QJsonObject>
#include <QPointF>
#include <QSizeF>
#include <QString>

// 文字水平对齐：独立文字默认左对齐，容器文字默认居中（导入老文件时按容器身份兜底）。
enum class TextAlign {
    LEFT,
    CENTER,
    RIGHT
};

// 文字属性基类：正文、字体、颜色、自然尺寸的唯一存处。
// TextItem 只保留 CanvasItem 的几何，文字状态通过本类多继承获得；
// 编辑面板 / 属性窗 / 撤销都按这一份状态读写，未来图形标签或多边形文字层可直接复用。
struct TextAttributesState {
    QString text;
    QFont font;
    QColor color;
    QSizeF baseSize;
    TextAlign align = TextAlign::LEFT;
    bool vertical = false;
    bool alignExplicit = false;

    bool operator==(const TextAttributesState& other) const
    {
        return text == other.text && font == other.font && color == other.color && baseSize == other.baseSize &&
               align == other.align && vertical == other.vertical && alignExplicit == other.alignExplicit;
    }
    bool operator!=(const TextAttributesState& other) const { return !(*this == other); }
};

// 文字图元的状态快照（撤销 / 属性窗共用）；放在文字属性头里，
// 上层不必为了读写文字而强转到 TextItem。
struct TextItemState {
    QString text;
    QFont font;
    QColor color;
    QPointF pos;
    QSizeF size;
    QSizeF baseSize;
    TextAlign align = TextAlign::LEFT;
    bool vertical = false;
    bool alignExplicit = false;

    bool operator==(const TextItemState& other) const
    {
        return text == other.text && font == other.font && color == other.color && pos == other.pos &&
               size == other.size && baseSize == other.baseSize && align == other.align && vertical == other.vertical &&
               alignExplicit == other.alignExplicit;
    }
    bool operator!=(const TextItemState& other) const { return !(*this == other); }
};

class TextAttributes {
  public:
    TextAttributes();
    virtual ~TextAttributes() = default;

    QString TextContent() const { return m_text; }
    QFont TextFont() const { return m_font; }
    QColor TextColor() const { return m_color; }
    QSizeF TextNaturalSize() const { return m_baseSize; }
    TextAlign TextAlignMode() const { return m_align; }
    bool IsVerticalText() const { return m_vertical; }

    void SetTextContent(const QString& text);
    void SetTextFont(const QFont& font);
    void SetTextColor(const QColor& color);
    void SetTextFormat(const QString& text, const QFont& font, const QColor& color);
    // 对齐 / 竖排只改排版，不动正文与颜色；竖排必须重算自然尺寸。
    void SetTextAlignMode(TextAlign align);
    void SetTextVertical(bool vertical);

    TextAttributesState TextAttributeState() const;
    void ApplyTextAttributeState(const TextAttributesState& state);

    // JSON 键沿用 text / color / fontFamily / fontSize / fontWeight / italic /
    // underline / strikeOut / baseWidth / baseHeight，另有 textAlign / textAlignExplicit / vertical；
    // 旧画布不需要迁移，缺 textAlign 时按调用方给的兜底值。
    void WriteTextJson(QJsonObject& json) const;
    void ReadTextJson(const QJsonObject& json, TextAlign fallbackAlign = TextAlign::LEFT);

    static QSizeF Measure(const QString& text, const QFont& font, bool vertical = false);
    // 画板文字的默认字族（新建、导入同源），保留字族便于按指定字号量自然尺寸。
    static QFont DefaultFont(qreal pointSize = 32.0);

    static QString AlignKey(TextAlign align);
    static TextAlign AlignFromKey(const QString& key, TextAlign fallback);

  protected:
    // 文字内容或字体变化后的钩子：文字图元据此重算自然尺寸并刷新。
    virtual void TextChanged() {}

    QString m_text;
    QFont m_font;
    QColor m_color = QColor(30, 41, 59);
    QSizeF m_baseSize;
    TextAlign m_align = TextAlign::LEFT;
    bool m_vertical = false;
    // 对齐是否是用户显式选的：容器文字在未显式选择时才沿用居中排版。
    bool m_alignExplicit = false;
};
