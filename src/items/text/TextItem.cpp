#include "items/text/TextItem.h"

#include "app/I18n.h"
#include "items/CanvasItemVisitor.h"

#include <QFontMetricsF>
#include <QJsonObject>
#include <QList>
#include <QPainter>
#include <QPainterPath>
#include <QTransform>
#include <QtMath>

namespace {
// 普通文字沿用画板自己的 12px 内边距；容器文字与 Excalidraw 的 bound text 对齐，取 5px。
constexpr qreal TEXT_PADDING = 12.0;
constexpr qreal CONTAINER_TEXT_PADDING = 5.0;

// 竖排里的常见标点要侧转 90°，否则“，”会躺倒、括号像在吞字。
bool IsVerticalRotatedPunctuation(QChar character)
{
    switch (character.unicode()) {
    case 0x3001: // 、
    case 0x3002: // 。
    case 0xFF0C: // ，
    case 0xFF0E: // ．
    case 0xFF1A: // ：
    case 0xFF1B: // ；
    case 0xFF1F: // ？
    case 0xFF01: // ！
    case 0xFF08: // （
    case 0xFF09: // ）
    case 0x3008: // 〈
    case 0x3009: // 〉
    case 0x300A: // 《
    case 0x300B: // 》
    case 0x3010: // 【
    case 0x3011: // 】
    case 0x301C: // ～
    case 0x2026: // …
    case 0x2014: // —
    case 0x2018:
    case 0x2019:
    case 0x201C:
    case 0x201D:
        return true;
    default:
        return false;
    }
}

// 单列式竖排：一列一个字，列自右向左；text 的 '\n' 表示换列。
struct VerticalGlyph {
    QString text;
    qreal centerX = 0.0;
    qreal baseline = 0.0;
    qreal advance = 0.0;
    bool rotated = false;
};

QList<VerticalGlyph> LayoutVerticalGlyphs(const QString& text, const QFont& font, const QSizeF& area, TextAlign align,
                                          const QFontMetricsF& metrics)
{
    QList<VerticalGlyph> glyphs;
    const QStringList columns = text.split(QLatin1Char('\n'), Qt::KeepEmptyParts);
    const qreal columnWidth = metrics.height();
    const qreal step = metrics.lineSpacing();
    const qreal blockWidth = columnWidth * qMax(1, columns.size());
    qreal startX = 0.0;
    if (align == TextAlign::CENTER) {
        startX = (area.width() - blockWidth) / 2.0;
    } else if (align == TextAlign::RIGHT) {
        startX = area.width() - blockWidth;
    }
    startX = qMax<qreal>(0.0, startX);

    for (int column = 0; column < columns.size(); ++column) {
        const QString& characters = columns.at(column);
        const qreal centerX = startX + (columns.size() - 1 - column) * columnWidth + columnWidth / 2.0;
        for (int index = 0; index < characters.size(); ++index) {
            VerticalGlyph glyph;
            glyph.text = QString(characters.at(index));
            glyph.centerX = centerX;
            glyph.baseline = metrics.ascent() + index * step;
            glyph.advance = metrics.horizontalAdvance(glyph.text);
            glyph.rotated = IsVerticalRotatedPunctuation(characters.at(index));
            glyphs.append(glyph);
        }
    }
    return glyphs;
}

qreal AlignOffset(qreal available, qreal advance, TextAlign align)
{
    if (align == TextAlign::CENTER) {
        return qMax<qreal>(0.0, (available - advance) / 2.0);
    }
    if (align == TextAlign::RIGHT) {
        return qMax<qreal>(0.0, available - advance);
    }
    return 0.0;
}

// 竖排字形统一按“先摆到格子中心再侧转”的方式落笔，绘制与遮挡轮廓共用同一套变换。
QTransform VerticalGlyphTransform(const VerticalGlyph& glyph, const QFontMetricsF& metrics)
{
    QTransform transform;
    if (!glyph.rotated) {
        transform.translate(glyph.centerX - glyph.advance / 2.0, glyph.baseline);
        return transform;
    }
    const qreal centerY = glyph.baseline - (metrics.ascent() - metrics.descent()) / 2.0;
    transform.translate(glyph.centerX, centerY);
    transform.rotate(90.0);
    transform.translate(-glyph.advance / 2.0, (metrics.ascent() - metrics.descent()) / 2.0);
    return transform;
}

} // namespace

TextItem::TextItem(QGraphicsItem* parent) : CanvasItem(parent) {}

void TextItem::SetContainerUid(const QString& uid)
{
    const QString trimmed = uid.trimmed();
    if (m_containerUid == trimmed) {
        return;
    }
    m_containerUid = trimmed;
    // 归属变了，派生偏移的锚点作废：首次同步按“当前 pos 相对新容器”重新派生。
    ClearLastContainerRect();
    // 容器文字沿用旧的居中排版，除非用户显式选过对齐；容器也不支持竖排。
    if (!trimmed.isEmpty()) {
        m_vertical = false;
        if (!m_alignExplicit) {
            m_align = TextAlign::CENTER;
        }
        // 挂进容器后排版宽度换成容器内宽：即使宽度碰巧相等，折行口径也变了，重排一次。
        m_containerLayoutDirty = true;
    }
    update();
}

void TextItem::Accept(CanvasItemVisitor& visitor)
{
    visitor.VisitText(*this);
}

ItemPropertySet TextItem::Properties() const
{
    return CanvasItem::Properties().United(
        ItemPropertySet{ItemProperty::TEXT_CONTENT, ItemProperty::TEXT_COLOR, ItemProperty::TEXT_FONT});
}

QVariant TextItem::PropertyValue(ItemProperty property) const
{
    switch (property) {
    case ItemProperty::TEXT_CONTENT:
        return TextContent();
    case ItemProperty::TEXT_COLOR:
        return TextColor();
    case ItemProperty::TEXT_FONT:
        return TextFont();
    default:
        return CanvasItem::PropertyValue(property);
    }
}

void TextItem::SetPropertyValue(ItemProperty property, const QVariant& value)
{
    switch (property) {
    case ItemProperty::TEXT_CONTENT:
        SetTextFormat(value.toString(), TextFont(), TextColor());
        break;
    case ItemProperty::TEXT_COLOR:
        SetTextFormat(TextContent(), TextFont(), value.value<QColor>());
        break;
    case ItemProperty::TEXT_FONT:
        SetTextFormat(TextContent(), value.value<QFont>(), TextColor());
        break;
    default:
        CanvasItem::SetPropertyValue(property, value);
        break;
    }
}

QString TextItem::DisplayName() const
{
    QString snippet = TextContent().simplified();
    if (snippet.size() > 18) {
        snippet = snippet.left(18) + QStringLiteral("…");
    }
    return snippet.isEmpty() ? tr("Text") : tr("Text: %1").arg(snippet);
}

QString TextItem::TypeDisplayName() const
{
    return tr("Text");
}

QSizeF TextItem::Measure(const QString& text, const QFont& font, bool vertical)
{
    return TextAttributes::Measure(text, font, vertical);
}

QStringList TextItem::WrappedLines(qreal width) const
{
    const QFontMetricsF metrics(TextFont());
    const qreal available = qMax<qreal>(1.0, width - 2.0 * CONTAINER_TEXT_PADDING);
    QStringList lines;
    const QStringList paragraphs = TextContent().split(QLatin1Char('\n'), Qt::KeepEmptyParts);
    for (const QString& paragraph : paragraphs) {
        if (paragraph.isEmpty()) {
            lines.append(QString());
            continue;
        }
        QString line;
        for (const QChar character : paragraph) {
            const QString candidate = line + character;
            if (line.isEmpty() || metrics.horizontalAdvance(candidate) <= available) {
                line = candidate;
                continue;
            }
            // 优先在空格处断行；中文没有空格就按字符断。
            const int breakAt = line.lastIndexOf(QLatin1Char(' '));
            if (breakAt > 0) {
                lines.append(line.left(breakAt));
                line = line.mid(breakAt + 1) + character;
            } else {
                lines.append(line);
                line = QString(character);
            }
        }
        lines.append(line);
    }
    return lines;
}

QSizeF TextItem::ContainerLayoutSize(qreal width) const
{
    const QFontMetricsF metrics(TextFont());
    const int lineCount = qMax(1, WrappedLines(width).size());
    const qreal height = metrics.lineSpacing() * lineCount + 2.0 * CONTAINER_TEXT_PADDING;
    return QSizeF(qMax<qreal>(1.0, width), qMax<qreal>(2.0 * CONTAINER_TEXT_PADDING + metrics.height(), height));
}

TextItemState TextItem::State() const
{
    TextItemState result;
    const TextAttributesState text = TextAttributeState();
    result.text = text.text;
    result.font = text.font;
    result.color = text.color;
    result.baseSize = text.baseSize;
    result.align = text.align;
    result.vertical = text.vertical;
    result.alignExplicit = text.alignExplicit;
    result.pos = pos();
    result.size = ContentSize();
    return result;
}

void TextItem::ApplyState(const TextItemState& state)
{
    ApplyTextAttributeState(TextAttributesState{state.text, state.font, state.color, state.baseSize, state.align,
                                                state.vertical, state.alignExplicit});
    setPos(state.pos);
    SetContentSize(state.size.isEmpty() ? TextNaturalSize() : state.size);
    update();
}

void TextItem::TextChanged()
{
    // 容器文字的高度由容器宽度和换行结果决定，不能回退到单行自然尺寸；
    // 折行结果已过期，等下一次容器同步时按脏标记重排。
    if (m_containerUid.isEmpty()) {
        SetContentSize(TextNaturalSize());
    } else {
        m_containerLayoutDirty = true;
    }
    update();
}

void TextItem::PaintContent(QPainter* painter)
{
    const QSizeF baseSize = TextNaturalSize();
    const QFont font = TextFont();
    const QString text = TextContent();
    if (baseSize.isEmpty() || ContentSize().isEmpty()) {
        return;
    }

    const qreal scaleX = ContentSize().width() / baseSize.width();
    const qreal scaleY = ContentSize().height() / baseSize.height();
    const QFontMetricsF metrics(font);
    const bool containerText = !m_containerUid.isEmpty();
    const qreal padding = containerText ? CONTAINER_TEXT_PADDING : TEXT_PADDING;

    painter->save();
    // IntersectClip：保留 DrawItems() 设置的“被遮挡裁剪”区域，不能整个替换。
    painter->setClipRect(ContentRect(), Qt::IntersectClip);
    if (!containerText) {
        painter->scale(scaleX, scaleY);
    }
    painter->translate(padding, padding);
    painter->setFont(font);
    painter->setPen(TextColor());

    // 空正文图元不该存在（新建时没输入即丢弃、清空即删除、载入时跳过），
    // 因此这里不再画"空文字"占位，画布上不会出现只有提示语的文字框。
    if (m_vertical && !containerText) {
        const QSizeF area(baseSize.width() - 2.0 * padding, baseSize.height() - 2.0 * padding);
        for (const VerticalGlyph& glyph : LayoutVerticalGlyphs(text, font, area, m_align, metrics)) {
            painter->save();
            painter->setTransform(VerticalGlyphTransform(glyph, metrics), true);
            painter->drawText(QPointF(0.0, 0.0), glyph.text);
            painter->restore();
        }
    } else {
        const qreal available = (containerText ? ContentSize().width() : baseSize.width()) - 2.0 * padding;
        const QStringList lines =
            containerText ? WrappedLines(ContentSize().width()) : text.split(QLatin1Char('\n'), Qt::KeepEmptyParts);
        qreal baseline = metrics.ascent();
        for (const QString& line : lines) {
            const qreal x = AlignOffset(available, metrics.horizontalAdvance(line), m_align);
            painter->drawText(QPointF(x, baseline), line);
            baseline += metrics.lineSpacing();
        }
    }
    painter->restore();
}

QPainterPath TextItem::GeometryOutline() const
{
    QPainterPath path;
    path.addRect(ContentRect());
    return path;
}

QPainterPath TextItem::GeometryPaintedShape() const
{
    const QString text = TextContent();
    const QFont font = TextFont();
    if (ContentSize().isEmpty() || TextColor().alpha() == 0 || text.isEmpty()) {
        return CanvasItem::GeometryPaintedShape();
    }

    const QSizeF base = TextNaturalSize().isEmpty() ? QSizeF(1.0, 1.0) : TextNaturalSize();
    const qreal scaleX = ContentSize().width() / base.width();
    const qreal scaleY = ContentSize().height() / base.height();
    const QFontMetricsF metrics(font);
    const bool containerText = !m_containerUid.isEmpty();
    const qreal padding = containerText ? CONTAINER_TEXT_PADDING : TEXT_PADDING;

    // 文字没有底色，只有字形占住画布：用字形轮廓（而不是整块行高矩形）作为
    // “涂满区域”，这样文字既能遮挡下层，字缝之间又不会挡住下层颜色。
    QPainterPath path;
    if (m_vertical && !containerText) {
        const QSizeF area(base.width() - 2.0 * padding, base.height() - 2.0 * padding);
        for (const VerticalGlyph& glyph : LayoutVerticalGlyphs(text, font, area, m_align, metrics)) {
            QPainterPath glyphPath;
            glyphPath.addText(0.0, 0.0, font, glyph.text);
            path.addPath(VerticalGlyphTransform(glyph, metrics).map(glyphPath));
        }
        path.translate(padding, padding);
    } else {
        const qreal available = (containerText ? ContentSize().width() : base.width()) - 2.0 * padding;
        const QStringList lines =
            containerText ? WrappedLines(ContentSize().width()) : text.split(QLatin1Char('\n'), Qt::KeepEmptyParts);
        qreal baseline = metrics.ascent();
        for (const QString& line : lines) {
            if (!line.isEmpty()) {
                const qreal x = padding + AlignOffset(available, metrics.horizontalAdvance(line), m_align);
                QPainterPath linePath;
                linePath.addText(x, baseline, font, line);
                path = path.united(linePath);
            }
            baseline += metrics.lineSpacing();
        }
    }

    if (path.isEmpty()) {
        return CanvasItem::GeometryPaintedShape();
    }

    QTransform transform;
    if (!containerText) {
        transform.scale(scaleX, scaleY);
    }
    QPainterPath scaled = transform.map(path);

    QPainterPath contentPath;
    contentPath.addRect(ContentRect());
    return scaled.intersected(contentPath);
}

QPainterPath TextItem::ClippingShape() const
{
    // 文字直接叠在下层上绘制，不参与下层的遮挡裁剪。按字形裁剪下层会
    // 在低缩放和亚像素位置露出画板底色，表现为黑字后面的白色错位重影。
    return QPainterPath();
}

QJsonObject TextItem::ToJson() const
{
    QJsonObject json = BaseJson();
    WriteTextJson(json);
    if (!m_containerUid.isEmpty()) {
        json.insert(QStringLiteral("containerId"), m_containerUid);
    }
    return json;
}

void TextItem::FromJson(const QJsonObject& json)
{
    // 老画布没有 textAlign：容器文字按旧的居中排版兜底，独立文字保持左对齐。
    const QString containerId = json.value(QStringLiteral("containerId")).toString().trimmed();
    ReadTextJson(json, containerId.isEmpty() ? TextAlign::LEFT : TextAlign::CENTER);
    ApplyBaseJson(json);
    if (ContentSize().isEmpty()) {
        SetContentSize(TextNaturalSize());
    }
    SetContainerUid(containerId);
    if (!containerId.isEmpty()) {
        m_vertical = false;
    }
}
