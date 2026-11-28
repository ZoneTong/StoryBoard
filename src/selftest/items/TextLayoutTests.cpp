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
        item.SetTextFormat(QStringLiteral("甲乙丙"), TestFont(), QColor(QStringLiteral("#1E293B")));
        item.SetTextAlignMode(TextAlign::RIGHT);
        item.SetTextVertical(true);
        const QJsonObject json = item.ToJson();
        TextItem restored;
        restored.FromJson(json);
        ctx.Check(json.value(QStringLiteral("textAlign")).toString() == QStringLiteral("right") &&
                      json.value(QStringLiteral("vertical")).toBool(),
                  QStringLiteral("对齐与竖排写入 JSON"), json.value(QStringLiteral("textAlign")).toString());
        ctx.Check(restored.TextAlignMode() == TextAlign::RIGHT && restored.IsVerticalText(),
                  QStringLiteral("对齐与竖排从 JSON 读回"),
                  QString::number(static_cast<int>(restored.TextAlignMode())));
    }

    // 2) 老画布没有 textAlign：独立文字左对齐，容器文字居中。
    {
        QJsonObject legacy;
        legacy.insert(QStringLiteral("text"), QStringLiteral("老文字"));
        legacy.insert(QStringLiteral("fontSize"), 32.0);
        TextItem plain;
        plain.FromJson(legacy);
        TextItem bound;
        QJsonObject withContainer = legacy;
        withContainer.insert(QStringLiteral("containerId"), QStringLiteral("uid-1"));
        bound.FromJson(withContainer);
        ctx.Check(plain.TextAlignMode() == TextAlign::LEFT && bound.TextAlignMode() == TextAlign::CENTER,
                  QStringLiteral("旧文件按容器身份兜底对齐"));
        ctx.Check(!bound.IsVerticalText(), QStringLiteral("容器文字不启用竖排"));
    }

    // 3) 竖排度量：单列更窄更高；'\n' 多出一列。
    {
        const QFont font = TestFont();
        const QString text = QStringLiteral("甲乙丙丁");
        const QSizeF horizontal = TextItem::Measure(text, font, false);
        const QSizeF single = TextItem::Measure(text, font, true);
        const QSizeF twoColumns = TextItem::Measure(QStringLiteral("甲乙\n丙丁"), font, true);
        ctx.Check(single.width() < horizontal.width() && single.height() > horizontal.height(),
                  QStringLiteral("竖排单列比横排更窄更高"),
                  QStringLiteral("%1x%2 vs %3x%4")
                      .arg(single.width())
                      .arg(single.height())
                      .arg(horizontal.width())
                      .arg(horizontal.height()));
        ctx.Check(twoColumns.width() > single.width() * 1.6, QStringLiteral("换行符在竖排里多出一列"),
                  QString::number(twoColumns.width()));
    }

    // 4) 竖排的字形遮挡区域非空且落在内容框内。
    {
        TextItem item;
        item.SetTextFormat(QStringLiteral("竖排"), TestFont(), QColor(QStringLiteral("#1E293B")));
        item.SetTextVertical(true);
        const QPainterPath shape = item.GeometryPaintedShape();
        const QRectF bounds = shape.boundingRect();
        ctx.Check(!shape.isEmpty(), QStringLiteral("竖排文字有字形遮挡区域"),
                  QStringLiteral("%1x%2").arg(bounds.width()).arg(bounds.height()));
        ctx.Check(item.ContentRect().adjusted(-1.0, -1.0, 1.0, 1.0).contains(bounds),
                  QStringLiteral("竖排字形落在内容框内"), QString::number(bounds.right()));
    }

    // 5) 撤销：对齐改动可回退。
    {
        CanvasScene scene;
        QUndoStack undo;
        scene.SetUndoStack(&undo);
        auto* item = MakeText(QStringLiteral("对齐"));
        scene.AddItemsWithUndo({item}, QStringLiteral("添加文字"));
        const TextItemState before = item->State();
        TextItemState after = before;
        after.align = TextAlign::CENTER;
        undo.push(new TextItemCommand(&scene, item, before, after, QStringLiteral("对齐文字")));
        undo.undo();
        ctx.Check(item->TextAlignMode() == TextAlign::LEFT, QStringLiteral("对齐改动可撤销"));
    }

    // 6) 离屏渲染一遍竖排，确认绘制路径真的跑通并落下深色像素。
    {
        CanvasScene scene;
        QUndoStack undo;
        scene.SetUndoStack(&undo);
        scene.ApplyCanvasSize(QSizeF(400, 400));
        auto* item = MakeText(QStringLiteral("竖排文字"));
        item->SetTextVertical(true);
        item->setPos(QPointF(60, 40));
        scene.AddItemsWithUndo({item}, QStringLiteral("添加文字"));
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
        ctx.Check(!image.isNull() && darkPixel, QStringLiteral("竖排文字离屏渲染出字形"),
                  QStringLiteral("%1x%2").arg(image.width()).arg(image.height()));
    }

    // 7) 对齐在绘制里真的生效：容器内居左 / 居右时字形中心位置不同。
    {
        TextItem alignedLeft;
        alignedLeft.SetTextFormat(QStringLiteral("甲"), TestFont(), QColor(QStringLiteral("#1E293B")));
        alignedLeft.SetContainerUid(QStringLiteral("uid-3"));
        alignedLeft.SetContentSize(QSizeF(200.0, 80.0));
        alignedLeft.SetTextAlignMode(TextAlign::LEFT);
        TextItem alignedRight;
        alignedRight.SetTextFormat(QStringLiteral("甲"), TestFont(), QColor(QStringLiteral("#1E293B")));
        alignedRight.SetContainerUid(QStringLiteral("uid-3"));
        alignedRight.SetContentSize(QSizeF(200.0, 80.0));
        alignedRight.SetTextAlignMode(TextAlign::RIGHT);
        const qreal leftCenter = alignedLeft.GeometryPaintedShape().boundingRect().center().x();
        const qreal rightCenter = alignedRight.GeometryPaintedShape().boundingRect().center().x();
        ctx.Check(rightCenter > leftCenter + 10.0, QStringLiteral("右对齐把字形挪到内容框右侧"),
                  QStringLiteral("%1 vs %2").arg(leftCenter).arg(rightCenter));
    }

    // 8) 面板：U / S 与三个对齐按钮在位，容器文字的竖排开关被禁用。
    {
        PropertiesPanelContentCard card;
        TextItem* text = MakeText(QStringLiteral("面板"));
        card.Refresh(QList<TextItem*>{text});
        const bool hasButtons = card.findChild<QToolButton*>(QStringLiteral("ItemTextUnderlineButton")) &&
                                card.findChild<QToolButton*>(QStringLiteral("ItemTextStrikeOutButton")) &&
                                card.findChild<QToolButton*>(QStringLiteral("ItemTextAlignLeftButton")) &&
                                card.findChild<QToolButton*>(QStringLiteral("ItemTextAlignCenterButton")) &&
                                card.findChild<QToolButton*>(QStringLiteral("ItemTextAlignRightButton"));
        QToolButton* vertical = card.findChild<QToolButton*>(QStringLiteral("ItemTextVerticalButton"));
        ctx.Check(hasButtons, QStringLiteral("文字面板补上下划线、删除线与对齐按钮"));
        ctx.Check(vertical && vertical->isEnabled(), QStringLiteral("独立文字可切换竖排"));

        text->SetContainerUid(QStringLiteral("uid-2"));
        card.Refresh(QList<TextItem*>{text});
        ctx.Check(vertical && !vertical->isEnabled(), QStringLiteral("容器文字禁用竖排开关"));
        delete text;
    }

    // 9) 排版行必须真的挂进编辑面板：只把控件建在卡片里，面板上看不到对齐与竖排。
    {
        CanvasScene scene;
        TextItem* text = MakeText(QStringLiteral("排版"));
        text->setPos(QPointF(40.0, 40.0));
        scene.AddItemsWithUndo({text}, QStringLiteral("添加文字"));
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
        ctx.Check(shown, QStringLiteral("对齐与竖排行挂进编辑面板并随文字选中显示"),
                  QStringLiteral("mounted=%1 hidden=%2 fontHidden=%3 selected=%4")
                      .arg(mounted ? QStringLiteral("yes") : QStringLiteral("no"))
                      .arg(layoutRow && layoutRow->isHidden() ? QStringLiteral("yes") : QStringLiteral("no"))
                      .arg(fontRow && fontRow->isHidden() ? QStringLiteral("yes") : QStringLiteral("no"))
                      .arg(scene.selectedItems().size()));
    }
}
