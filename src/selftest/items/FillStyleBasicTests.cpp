#include "items/CanvasTypes.h"
#include "items/shapes/ShapeAbstractItem.h"
#include "items/shapes/ShapeFactory.h"
#include "scene/CanvasScene.h"
#include "scene/Commands.h"
#include "selftest/core/SelfTestContext.h"
#include "selftest/core/SelftestEntries.h"
#include "ui/mainwindow/MainWindow.h"
#include "ui/widgets/rows/FillStrokeRows.h"

#include <QColor>
#include <QCoreApplication>
#include <QImage>
#include <QJsonObject>
#include <QPainter>
#include <QPointF>
#include <QRectF>
#include <QSizeF>
#include <QUndoStack>


void selftest::RunFillStyleBasicTests(Context& ctx)
{
    // 需求 7：11 个填充样式按钮收紧后，整行与填充颜色行都要收进编辑面板的宽度上限（320，扣除两侧留白与滚动条约 30）。
    {
        FillStyleRow styleRow;
        FillColorRow colorRow;
        styleRow.show();
        colorRow.show();
        styleRow.adjustSize();
        colorRow.adjustSize();
        // 色块放大到 28px 后，填充颜色行自然宽度约 302px，仍在编辑面板内容宽度（约 308px）内。
        const int kPanelContentWidth = 310;
        ctx.Check(
            styleRow.sizeHint().width() <= kPanelContentWidth && colorRow.sizeHint().width() <= kPanelContentWidth,
            QStringLiteral("Fill style and fill color rows stay within the panel width cap"),
            QStringLiteral("style=%1 color=%2").arg(styleRow.sizeHint().width()).arg(colorRow.sizeHint().width()));
    }

    // 需求 10/11/12/13/14 回归：锁定、椭圆、填充样式、画板尺寸。
    {
        CanvasScene reqScene;
        reqScene.SetMode(ToolMode::EDIT);
        reqScene.SetShowGrid(false);
        QUndoStack reqUndo;
        reqScene.SetUndoStack(&reqUndo);

        // 需求 11：只保留椭圆，插入即标准圆形，可拉伸。
        ctx.Check(ShapeTypes::Name(ShapeType::ELLIPSE) == QCoreApplication::translate("StoryBoard", "Ellipse"),
                  QStringLiteral("The shape name is uniformly ellipse"));
        const QSizeF ellipseDefault = DefaultShapeSize(ShapeType::ELLIPSE);
        ctx.Check(qFuzzyCompare(ellipseDefault.width(), ellipseDefault.height()),
                  QStringLiteral("An ellipse inserts as a true circle"));
        auto* circleItem = ShapeFactory::Create(ShapeType::ELLIPSE);
        circleItem->SetContentSize(QSizeF(200, 200));
        circleItem->SetContentSize(QSizeF(260, 140));
        ctx.Check(circleItem->ContentSize() == QSizeF(260, 140),
                  QStringLiteral("The circle stretches into an ellipse in edit mode"));
        delete circleItem;

        // 需求 14：填充样式（无/纯色/斜线/交叉线），名称与列表在 FillStylePatternTests 里统一校验。
        ctx.Check(FillStyleFromString(QStringLiteral("cross_hatch")) == FillStyle::CROSS_HATCH,
                  QStringLiteral("The cross-hatch fill deserialises"));

        auto* filledShape = ShapeFactory::Create(ShapeType::RECTANGLE);
        filledShape->SetContentSize(QSizeF(120, 80));
        filledShape->setPos(QPointF(30, 30));
        filledShape->SetFill(QColor(59, 130, 246, 160), FillStyle::HACHURE);
        ctx.Check(filledShape->fillStyle() == FillStyle::HACHURE && filledShape->FillColor().alpha() == 160,
                  QStringLiteral("Shapes take a fill color and hatch fill"));
        reqScene.AttachItem(filledShape);

        // 需求 23：箭头内部空心，可参与填充；只有纯色填充才整体遮挡下层。
        // 直线已成为曲线族（零面积描线），不再出现在形状类型的填充判定里。
        // 空心箭头类型已撤除，空心检验由双向箭头承担。
        ctx.Check(ShapeTypeIsFilled(ShapeType::DOUBLE_ARROW),
                  QStringLiteral("Arrows support fill while lines stay zero-area strokes"));

        CanvasScene arrowScene;
        arrowScene.ApplyCanvasSize(QSizeF(400, 200));
        arrowScene.SetShowGrid(false);
        auto* hollowArrow = ShapeFactory::Create(ShapeType::DOUBLE_ARROW);
        hollowArrow->setPos(QPointF(40, 50));
        hollowArrow->SetContentSize(QSizeF(240, 100));
        hollowArrow->SetStyle(QColor(QStringLiteral("#DC2626")), QColor(Qt::transparent), 6.0);
        hollowArrow->SetFill(QColor(Qt::transparent), FillStyle::NONE);
        arrowScene.AttachItem(hollowArrow);

        ctx.Check(!hollowArrow->PaintedShape().contains(QPointF(70, 50)),
                  QStringLiteral("An unfilled arrow is hollow and hides nothing"));

        QImage hollowArrowImage(400, 200, QImage::Format_ARGB32_Premultiplied);
        hollowArrowImage.fill(Qt::white);
        QPainter hollowArrowPainter(&hollowArrowImage);
        arrowScene.render(&hollowArrowPainter, QRectF(0, 0, 400, 200), QRectF(0, 0, 400, 200));
        hollowArrowPainter.end();
        const QColor hollowPixel = hollowArrowImage.pixelColor(110, 100);
        ctx.Check(hollowPixel.red() > 245 && hollowPixel.green() > 245 && hollowPixel.blue() > 245,
                  QStringLiteral("It renders hollow"), hollowPixel.name());

        hollowArrow->SetFill(QColor(QStringLiteral("#2563EB")), FillStyle::SOLID);
        ctx.Check(hollowArrow->PaintedShape().contains(QPointF(70, 50)),
                  QStringLiteral("A solid-filled arrow covers the layer below"));
        QImage filledArrowImage(400, 200, QImage::Format_ARGB32_Premultiplied);
        filledArrowImage.fill(Qt::white);
        QPainter filledArrowPainter(&filledArrowImage);
        arrowScene.render(&filledArrowPainter, QRectF(0, 0, 400, 200), QRectF(0, 0, 400, 200));
        filledArrowPainter.end();
        const QColor filledPixel = filledArrowImage.pixelColor(110, 100);
        ctx.Check(filledPixel.blue() > 200 && filledPixel.red() < 80, QStringLiteral("It renders in the fill color"),
                  filledPixel.name());

        const QJsonObject filledRoot = reqScene.ToJson();
        CanvasScene filledLoaded;
        QString filledError;
        ctx.Check(filledLoaded.FromJson(filledRoot, &filledError), QStringLiteral("deserialise the fill style canvas"),
                  filledError);
        ShapeAbstractItem* loadedShape = nullptr;
        for (CanvasItem* item : filledLoaded.CanvasItems()) {
            if (auto* shape = dynamic_cast<ShapeAbstractItem*>(item)) {
                loadedShape = shape;
                break;
            }
        }
        ctx.Check(loadedShape && loadedShape->fillStyle() == FillStyle::HACHURE &&
                      loadedShape->FillColor().alpha() == 160,
                  QStringLiteral("Fill styles save and restore with the canvas"));

        QUndoStack styleUndo;
        CanvasScene styleScene;
        styleScene.SetUndoStack(&styleUndo);
        auto* styleShape = ShapeFactory::Create(ShapeType::RECTANGLE);
        styleShape->SetContentSize(QSizeF(100, 60));
        styleScene.AttachItem(styleShape);
        const FillStyle styleBefore = styleShape->fillStyle();
        const QColor styleBeforeColor = styleShape->FillColor();
        styleShape->SetFill(QColor(239, 68, 68, 120), FillStyle::CROSS_HATCH);
        QMap<PropertyKey, QVariant> beforeValues;
        beforeValues.insert(ItemProperty::FILL_COLOR, styleBeforeColor);
        beforeValues.insert(ItemProperty::FILL_STYLE, static_cast<int>(styleBefore));
        QMap<PropertyKey, QVariant> afterValues;
        afterValues.insert(ItemProperty::FILL_COLOR, QColor(239, 68, 68, 120));
        afterValues.insert(ItemProperty::FILL_STYLE, static_cast<int>(FillStyle::CROSS_HATCH));
        QList<CanvasItem*> styleItems{styleShape};
        styleUndo.push(new ItemPropertyCommand(&styleScene, styleItems, {beforeValues}, {afterValues},
                                               QStringLiteral("Change fill style")));
        ctx.Check(styleShape->fillStyle() == FillStyle::CROSS_HATCH,
                  QStringLiteral("The fill style command applies at once"));
        styleUndo.undo();
        ctx.Check(styleShape->fillStyle() == styleBefore && styleShape->FillColor() == styleBeforeColor,
                  QStringLiteral("undoable"));
        styleUndo.redo();
        ctx.Check(styleShape->fillStyle() == FillStyle::CROSS_HATCH, QStringLiteral("redoable"));
    }

    // 需求 16：常见图形按工具栏已选择的填充样式 / 描线颜色 / 描线宽度生成；
    // 填充色默认是工具栏灰 #9CA3AF（首启初值），不再回退到画笔色。
    {
        qreal insertedWidth = -1.0;
        QString fillColorText;
        QString strokeColorText;
        FillStyle insertedFillStyle = FillStyle::NONE;
        {
            MainWindow window;
            window.SetFillStyle(FillStyle::HACHURE);
            window.SetBrushColor(QColor(37, 99, 235), false);
            window.SetBrushWidthUi(1);
            window.InsertShape(ShapeType::RECTANGLE);
            CanvasScene* scene = window.findChild<CanvasScene*>();
            if (auto* shape = qgraphicsitem_cast<ShapeAbstractItem*>(scene->CanvasItems().value(0))) {
                insertedWidth = shape->StrokeWidth();
                fillColorText = shape->FillColor().name();
                strokeColorText = shape->StrokeColor().name();
                insertedFillStyle = shape->fillStyle();
            }
        }
        ctx.Check(
            insertedFillStyle == FillStyle::HACHURE && fillColorText == QStringLiteral("#9ca3af") &&
                strokeColorText == QStringLiteral("#2563eb") && qAbs(insertedWidth - 1.0) < 0.01,
            QStringLiteral("Common shapes take the toolbar style"),
            QStringLiteral("fill=%1 stroke=%2 width=%3").arg(fillColorText).arg(strokeColorText).arg(insertedWidth));
        // 宽度偏大时同样不再被钳到 10。
        {
            MainWindow wideWindow;
            wideWindow.SetFillStyle(FillStyle::NONE);
            wideWindow.SetBrushColor(QColor(37, 99, 235), false);
            wideWindow.SetBrushWidthUi(18);
            wideWindow.InsertShape(ShapeType::ELLIPSE);
            CanvasScene* wideScene = wideWindow.findChild<CanvasScene*>();
            if (auto* wideShape = qgraphicsitem_cast<ShapeAbstractItem*>(wideScene->CanvasItems().value(0))) {
                insertedWidth = wideShape->StrokeWidth();
                insertedFillStyle = wideShape->fillStyle();
            }
        }
        ctx.Check(qAbs(insertedWidth - 18.0) < 0.01 && insertedFillStyle == FillStyle::NONE,
                  QStringLiteral("The inserted stroke width follows the toolbar unclamped"),
                  QString::number(insertedWidth));
    }
}
