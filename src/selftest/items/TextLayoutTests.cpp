#include "items/shapes/RectangleItem.h"
#include "items/text/TextItem.h"
#include "scene/CanvasScene.h"
#include "scene/Commands.h"
#include "selftest/core/SelfTestContext.h"
#include "selftest/core/SelftestEntries.h"
#include "ui/panels/properties/PropertiesPanel.h"
#include "ui/panels/properties/PropertiesPanelContentCard.h"

#include <QJsonObject>
#include <QToolButton>
#include <QUndoStack>
#include <QWidget>

namespace {

QFont TestFont()
{
    QFont font(QStringLiteral("Microsoft YaHei UI"));
    font.setPointSizeF(32.0);
    return font;
}

TextItem* MakeText(const QString& content)
{
    auto* item = new TextItem();
    item->SetTextFormat(content, TestFont(), QColor(QStringLiteral("#1E293B")));
    return item;
}

} // namespace

void selftest::RunTextLayoutTests(Context& ctx)
{
    // 1) 对齐与竖排进 JSON，往返后不变。
    {
        TextItem item;
        item.SetTextFormat(QStringLiteral("ABC"), TestFont(), QColor(QStringLiteral("#1E293B")));
        item.SetTextAlignMode(TextAlign::RIGHT);
        item.SetTextVertical(true);
        const QJsonObject json = item.ToJson();
        TextItem restored;
        restored.FromJson(json);
        ctx.Check(json.value(QStringLiteral("textAlign")).toString() == QStringLiteral("right") &&
                      json.value(QStringLiteral("vertical")).toBool(),
                  QStringLiteral("Alignment and vertical layout serialise to JSON"),
                  json.value(QStringLiteral("textAlign")).toString());
        ctx.Check(restored.TextAlignMode() == TextAlign::RIGHT && restored.IsVerticalText(),
                  QStringLiteral("They read back from JSON"),
                  QString::number(static_cast<int>(restored.TextAlignMode())));
    }

    // 2) 老画布没有 textAlign：独立文字左对齐，容器文字居中。
    {
        QJsonObject legacy;
        legacy.insert(QStringLiteral("text"), QStringLiteral("legacy text"));
        legacy.insert(QStringLiteral("fontSize"), 32.0);
        TextItem plain;
        plain.FromJson(legacy);
        TextItem bound;
        QJsonObject withContainer = legacy;
        withContainer.insert(QStringLiteral("containerId"), QStringLiteral("uid-1"));
        bound.FromJson(withContainer);
        ctx.Check(plain.TextAlignMode() == TextAlign::LEFT && bound.TextAlignMode() == TextAlign::CENTER,
                  QStringLiteral("Old files fall back to container identity for alignment"));
        ctx.Check(!bound.IsVerticalText(), QStringLiteral("Container text never goes vertical"));
    }

    // 3) 竖排度量：单列更窄更高；'\n' 多出一列。
    {
        const QFont font = TestFont();
        const QString text = QStringLiteral("ABCD");
        const QSizeF horizontal = TextItem::Measure(text, font, false);
        const QSizeF single = TextItem::Measure(text, font, true);
        const QSizeF twoColumns = TextItem::Measure(QStringLiteral("AB\nCD"), font, true);
        ctx.Check(single.width() < horizontal.width() && single.height() > horizontal.height(),
                  QStringLiteral("One vertical column is narrower and taller than horizontal"),
                  QStringLiteral("%1x%2 vs %3x%4")
                      .arg(single.width())
                      .arg(single.height())
                      .arg(horizontal.width())
                      .arg(horizontal.height()));
        ctx.Check(twoColumns.width() > single.width() * 1.6,
                  QStringLiteral("A line break adds a column in vertical layout"), QString::number(twoColumns.width()));
    }

    // 4) 竖排的字形遮挡区域非空且落在内容框内。
    {
        TextItem item;
        item.SetTextFormat(QStringLiteral("Vertical"), TestFont(), QColor(QStringLiteral("#1E293B")));
        item.SetTextVertical(true);
        const QPainterPath shape = item.GeometryPaintedShape();
        const QRectF bounds = shape.boundingRect();
        ctx.Check(!shape.isEmpty(), QStringLiteral("Vertical text exposes its glyph area"),
                  QStringLiteral("%1x%2").arg(bounds.width()).arg(bounds.height()));
        ctx.Check(item.ContentRect().adjusted(-1.0, -1.0, 1.0, 1.0).contains(bounds),
                  QStringLiteral("Vertical glyphs stay inside the content box"), QString::number(bounds.right()));
    }

    // 5) 撤销：对齐改动可回退。
    {
        CanvasScene scene;
        QUndoStack undo;
        scene.SetUndoStack(&undo);
        auto* item = MakeText(QStringLiteral("Align"));
        scene.AddItemsWithUndo({item}, QStringLiteral("Add text"));
        const TextItemState before = item->State();
        TextItemState after = before;
        after.align = TextAlign::CENTER;
        after.alignExplicit = true;
        undo.push(new TextItemCommand(&scene, item, before, after, QStringLiteral("Align text")));
        undo.undo();
        ctx.Check(item->TextAlignMode() == TextAlign::LEFT, QStringLiteral("The alignment change can be undone"));
        // 显式标记必须跟着撤销 / 重做走：重做后仍算"用户选过"，撤销后回到未显式。
        undo.redo();
        const TextItemState redone = item->State();
        ctx.Check(redone.align == TextAlign::CENTER && redone.alignExplicit,
                  QStringLiteral("The explicit alignment flag survives redo"));
    }

    // 6) 离屏渲染一遍竖排，确认绘制路径真的跑通并落下深色像素。
    {
        CanvasScene scene;
        QUndoStack undo;
        scene.SetUndoStack(&undo);
        scene.ApplyCanvasSize(QSizeF(400, 400));
        auto* item = MakeText(QStringLiteral("vertical text"));
        item->SetTextVertical(true);
        item->setPos(QPointF(60, 40));
        scene.AddItemsWithUndo({item}, QStringLiteral("Add text"));
        const QImage image = scene.RenderImage(QRectF(0, 0, 400, 400), 1.0);
        bool darkPixel = false;
        if (!image.isNull()) {
            const QRgb background = image.pixel(0, 0);
            for (int y = 0; y < image.height() && !darkPixel; y += 2) {
                for (int x = 0; x < image.width(); x += 2) {
                    if (image.pixel(x, y) != background) {
                        darkPixel = true;
                        break;
                    }
                }
            }
        }
        ctx.Check(!image.isNull() && darkPixel, QStringLiteral("Vertical text renders glyphs offscreen"),
                  QStringLiteral("%1x%2").arg(image.width()).arg(image.height()));
    }

    // 7) 对齐在绘制里真的生效：容器内居左 / 居右时字形中心位置不同。
    {
        TextItem alignedLeft;
        alignedLeft.SetTextFormat(QStringLiteral("A"), TestFont(), QColor(QStringLiteral("#1E293B")));
        alignedLeft.SetContainerUid(QStringLiteral("uid-3"));
        alignedLeft.SetContentSize(QSizeF(200.0, 80.0));
        alignedLeft.SetTextAlignMode(TextAlign::LEFT);
        TextItem alignedRight;
        alignedRight.SetTextFormat(QStringLiteral("A"), TestFont(), QColor(QStringLiteral("#1E293B")));
        alignedRight.SetContainerUid(QStringLiteral("uid-3"));
        alignedRight.SetContentSize(QSizeF(200.0, 80.0));
        alignedRight.SetTextAlignMode(TextAlign::RIGHT);
        const qreal leftCenter = alignedLeft.GeometryPaintedShape().boundingRect().center().x();
        const qreal rightCenter = alignedRight.GeometryPaintedShape().boundingRect().center().x();
        ctx.Check(rightCenter > leftCenter + 10.0, QStringLiteral("Right align shifts the glyphs to the right edge"),
                  QStringLiteral("%1 vs %2").arg(leftCenter).arg(rightCenter));
    }

    // 8) 面板：U / S 与三个对齐按钮在位，容器文字的竖排开关被禁用。
    {
        PropertiesPanelContentCard card;
        TextItem* text = MakeText(QStringLiteral("panel"));
        card.Refresh(QList<TextItem*>{text});
        const bool hasButtons = card.findChild<QToolButton*>(QStringLiteral("ItemTextUnderlineButton")) &&
                                card.findChild<QToolButton*>(QStringLiteral("ItemTextStrikeOutButton")) &&
                                card.findChild<QToolButton*>(QStringLiteral("ItemTextAlignLeftButton")) &&
                                card.findChild<QToolButton*>(QStringLiteral("ItemTextAlignCenterButton")) &&
                                card.findChild<QToolButton*>(QStringLiteral("ItemTextAlignRightButton"));
        QToolButton* vertical = card.findChild<QToolButton*>(QStringLiteral("ItemTextVerticalButton"));
        ctx.Check(hasButtons, QStringLiteral("The text panel gains underline, strikethrough and align buttons"));
        ctx.Check(vertical && vertical->isEnabled(), QStringLiteral("Free text can switch to vertical"));

        text->SetContainerUid(QStringLiteral("uid-2"));
        card.Refresh(QList<TextItem*>{text});
        ctx.Check(vertical && !vertical->isEnabled(), QStringLiteral("Container text disables the vertical switch"));
        delete text;
    }

    // 9) 排版行必须真的挂进编辑面板：只把控件建在卡片里，面板上看不到对齐与竖排。
    {
        CanvasScene scene;
        TextItem* text = MakeText(QStringLiteral("layout"));
        text->setPos(QPointF(40.0, 40.0));
        scene.AddItemsWithUndo({text}, QStringLiteral("Add text"));
        scene.SetMode(ToolMode::EDIT);
        scene.clearSelection();
        text->setSelected(true);
        PropertiesPanel panel(&scene);
        panel.Refresh();
        QWidget* content = panel.findChild<QWidget*>(QStringLiteral("PropertiesPanelContent"));
        QWidget* layoutRow = panel.findChild<QWidget*>(QStringLiteral("ItemTextLayoutRow"));
        const bool mounted = content && layoutRow && layoutRow->parentWidget() == content;
        const bool shown = mounted && !layoutRow->isHidden() &&
                           panel.findChild<QToolButton*>(QStringLiteral("ItemTextAlignLeftButton")) &&
                           panel.findChild<QToolButton*>(QStringLiteral("ItemTextVerticalButton"));

        QWidget* fontRow = panel.findChild<QWidget*>(QStringLiteral("ItemTextFontRow"));
        ctx.Check(shown, QStringLiteral("Align and vertical rows join the edit panel and show with a text selection"),
                  QStringLiteral("mounted=%1 hidden=%2 fontHidden=%3 selected=%4")
                      .arg(mounted ? QStringLiteral("yes") : QStringLiteral("no"))
                      .arg(layoutRow && layoutRow->isHidden() ? QStringLiteral("yes") : QStringLiteral("no"))
                      .arg(fontRow && fontRow->isHidden() ? QStringLiteral("yes") : QStringLiteral("no"))
                      .arg(scene.selectedItems().size()));
    }

    // 10) 容器文字改字体 / 正文后必须重新折行：容器没动也不能被同步早退跳过。
    //     属性面板改字号的路径最终落在 SetTextFormat 上，这里直接以同一入口模拟。
    {
        CanvasScene scene;
        scene.SetMode(ToolMode::EDIT);
        RectangleItem* rect = new RectangleItem();
        rect->setPos(QPointF(64.0, 64.0));
        rect->SetContentSize(QSizeF(240.0, 120.0));
        scene.AddItemsWithUndo({rect}, QStringLiteral("Add rectangle"));
        TextItem* text = new TextItem();
        QFont smallFont = TestFont();
        smallFont.setPointSizeF(10.0);
        text->SetTextFormat(QStringLiteral("wrap the body many times over and over"), smallFont,
                            QColor(QStringLiteral("#1E293B")));
        scene.AddItemsWithUndo({text}, QStringLiteral("Add text"));
        text->SetContainerUid(rect->Uid());
        scene.SyncContainerTexts();
        const QSizeF before = text->ContentSize();
        ctx.Check(before.width() > 0.0, QStringLiteral("Container text picks up the container width first"),
                  QString::number(before.width()));

        // 字号加大、正文变长，容器未动：同步不得因“宽度没变、位置没变”而早退。
        text->SetTextFormat(QStringLiteral("wrap the body many times over and over again and again"), TestFont(),
                            QColor(QStringLiteral("#1E293B")));
        scene.SyncContainerTexts();
        const QSizeF after = text->ContentSize();
        ctx.Check(after.height() > before.height(),
                  QStringLiteral("Container text rewraps after the font or body changes while the container stays put"),
                  QStringLiteral("before=%1 after=%2").arg(before.height()).arg(after.height()));
    }
}
