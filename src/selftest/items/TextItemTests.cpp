#include "app/I18n.h"
#include "app/Settings.h"
#include "canvas/CanvasView.h"
#include "io/CustomShapeTemplates.h"
#include "items/CanvasTypes.h"
#include "items/lines/CurveItem.h"
#include "items/polygon/PolygonItem.h"
#include "items/shapes/ShapeAbstractItem.h"
#include "items/text/TextItem.h"
#include "lineart/LineArtConverter.h"
#include "lineart/LineArtDialog.h"
#include "lineart/LineArtPresets.h"
#include "ops/Alignment.h"
#include "ops/BoolOps.h"
#include "scene/CanvasScene.h"
#include "scene/Commands.h"
#include "selftest/core/SelfTestContext.h"
#include "selftest/core/SelftestEntries.h"
#include "selftest/core/SelftestHelpers.h"
#include "ui/dialogs/ExportDialog.h"
#include "ui/mainwindow/MainWindow.h"
#include "ui/panels/layers/LayerPanel.h"
#include "ui/panels/properties/PropertiesPanel.h"
#include "ui/settings/SettingsDialog.h"

#include <QAction>
#include <QApplication>
#include <QBuffer>
#include <QCheckBox>
#include <QComboBox>
#include <QContextMenuEvent>
#include <QCoreApplication>
#include <QDialogButtonBox>
#include <QDir>
#include <QDockWidget>
#include <QDoubleSpinBox>
#include <QFile>
#include <QFileInfo>
#include <QFont>
#include <QGroupBox>
#include <QImage>
#include <QImageWriter>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLabel>
#include <QLineEdit>
#include <QLineF>
#include <QLinearGradient>
#include <QListWidget>
#include <QListWidgetItem>
#include <QMarginsF>
#include <QMenu>
#include <QMenuBar>
#include <QMouseEvent>
#include <QPageLayout>
#include <QPageSize>
#include <QPainter>
#include <QPainterPath>
#include <QPdfWriter>
#include <QPixmap>
#include <QPlainTextEdit>
#include <QPolygonF>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QSet>
#include <QSize>
#include <QSpinBox>
#include <QStandardPaths>
#include <QStringConverter>
#include <QTextStream>
#include <QTimer>
#include <QToolBar>
#include <QToolButton>
#include <QUndoStack>
#include <QWheelEvent>
#include <QWidget>
#include <QWidgetAction>
#include <QtMath>
#include <cstdlib>


void selftest::RunTextItemTests(Context& ctx)
{
    // Text items and the per-layer unique-height invariant.
    // ---------------------------------------------------------------
    CanvasScene textScene;
    QUndoStack textUndo;
    textUndo.setUndoLimit(100);
    textScene.SetUndoStack(&textUndo);
    textScene.ApplyCanvasSize(QSizeF(900, 600));
    textScene.SetShowGrid(false);

    QFont headingFont(QStringLiteral("Microsoft YaHei UI"));
    headingFont.setPointSize(36);
    headingFont.setBold(true);
    auto* heading = new TextItem();
    heading->SetTextFormat(QStringLiteral("First heading line\nSecond body line"), headingFont,
                           QColor(QStringLiteral("#1D4ED8")));
    heading->setPos(QPointF(80, 70));
    const QSizeF headingNatural = heading->NaturalSize();
    textScene.AddItemsWithUndo({heading}, QStringLiteral("Add text"));

    ctx.Check(heading->Kind() == QStringLiteral("text") && textScene.CanvasItemCount() == 1,
              QStringLiteral("The text item joins the scene"));
    ctx.Check(heading->Text() == QStringLiteral("First heading line\nSecond body line"),
              QStringLiteral("The text content is kept"));
    ctx.Check(heading->TextFont().bold() && qAbs(heading->TextFont().pointSizeF() - 36.0) < 0.1,
              QStringLiteral("The font style is kept"));
    ctx.Check(heading->TextColor() == QColor(QStringLiteral("#1D4ED8")), QStringLiteral("The color is kept"));
    TextAttributes* textAttrs = dynamic_cast<TextAttributes*>(heading);
    const TextAttributesState textState = textAttrs ? textAttrs->TextAttributeState() : TextAttributesState();
    ctx.Check(textAttrs != nullptr && textState.text == heading->Text() &&
                  qAbs(textState.baseSize.width() - headingNatural.width()) < 0.5,
              QStringLiteral("Text state goes through the TextAttributes base"));
    ctx.Check(heading->ContentSize().width() >= headingNatural.width() - 0.5 &&
                  heading->ContentSize().height() >= headingNatural.height() - 0.5,
              QStringLiteral("The text sizes itself from its content"),
              GeometryText(heading->pos(), heading->ContentSize()));
    ctx.Check(heading->LayerId() == textScene.ActiveLayerId() && heading->ZOrder() == 1,
              QStringLiteral("The text joins the active layer at height 1"));
    ctx.Check(textScene.LayerHeightsUnique(textScene.ActiveLayerId()),
              QStringLiteral("The in-layer height stays unique"));

    const QImage textRendered = textScene.RenderImage(textScene.CanvasRect(), 1.0);
    const QRect textArea = heading->SceneContentRect().toAlignedRect().intersected(textRendered.rect());
    int textInkPixels = 0;
    for (int y = textArea.top(); y <= textArea.bottom(); ++y) {
        for (int x = textArea.left(); x <= textArea.right(); ++x) {
            const QColor textPixel = textRendered.pixelColor(x, y);
            if (textPixel.alpha() > 0 && textPixel.lightness() < 240) {
                ++textInkPixels;
            }
        }
    }
    ctx.Check(textInkPixels > 40, QStringLiteral("The text really renders on the board"),
              QStringLiteral("ink=%1").arg(textInkPixels));

    textUndo.undo();
    ctx.Check(textScene.CanvasItemCount() == 0, QStringLiteral("undo adding the text"));
    textUndo.redo();
    ctx.Check(textScene.CanvasItemCount() == 1, QStringLiteral("redo adding the text"));

    heading->SetItemOpacity(0.35);
    ctx.Check(qAbs(heading->ItemOpacity() - 0.35) < 0.01 && qFuzzyCompare(heading->opacity(), 1.0),
              QStringLiteral("Opacity resolution lives in CanvasItem"));

    QFont editedFont(QStringLiteral("Microsoft YaHei UI"));
    editedFont.setPointSize(24);
    editedFont.setItalic(true);
    editedFont.setUnderline(true);
    editedFont.setStrikeOut(true);
    ctx.Check(textScene.ChangeTextWithUndo(heading, QStringLiteral("updated text"), editedFont,
                                           QColor(QStringLiteral("#B91C1C")), QStringLiteral("Edit text")),
              QStringLiteral("Editing the text lands one undo record"));
    ctx.Check(heading->Text() == QStringLiteral("updated text") && heading->TextFont().italic() &&
                  heading->TextFont().underline() && heading->TextFont().strikeOut() &&
                  heading->TextColor() == QColor(QStringLiteral("#B91C1C")),
              QStringLiteral("The edited content and style apply"));
    textUndo.undo();
    ctx.Check(heading->Text() == QStringLiteral("First heading line\nSecond body line") && heading->TextFont().bold() &&
                  heading->TextColor() == QColor(QStringLiteral("#1D4ED8")),
              QStringLiteral("undo the text edit"));
    textUndo.redo();
    ctx.Check(heading->Text() == QStringLiteral("updated text"), QStringLiteral("redo the text edit"));

    auto* secondText = new TextItem();
    QFont bodyFont(QStringLiteral("Microsoft YaHei UI"));
    bodyFont.setPointSize(22);
    secondText->SetTextFormat(QStringLiteral("second text run"), bodyFont, QColor(QStringLiteral("#0F766E")));
    secondText->setPos(QPointF(120, 260));
    textScene.AddItemsWithUndo({secondText}, QStringLiteral("add the second text run"));
    ctx.Check(secondText->ZOrder() == 2 && textScene.LayerHeightsUnique(textScene.ActiveLayerId()),
              QStringLiteral("The second text takes the next height and stays unique"));

    ctx.Check(textScene.AdjustItemHeight(secondText, -1), QStringLiteral("Text items support height -1"));
    ctx.Check(secondText->ZOrder() == 1 && heading->ZOrder() == 2 &&
                  textScene.LayerHeightsUnique(textScene.ActiveLayerId()),
              QStringLiteral("Heights stay unique after the swap"));
    textUndo.undo();
    ctx.Check(secondText->ZOrder() == 2 && heading->ZOrder() == 1, QStringLiteral("undo the text height swap"));

    const QJsonObject textRoot = textScene.ToJson();
    ctx.Check(textRoot.value(QStringLiteral("version")).toInt() == 2 &&
                  QJsonDocument(textRoot).toJson(QJsonDocument::Compact).contains("\"text\""),
              QStringLiteral("The canvas saves the text item"));
    CanvasScene textLoaded;
    QString textLoadError;
    ctx.Check(textLoaded.FromJson(textRoot, &textLoadError), QStringLiteral("deserialise the text item"),
              textLoadError);
    TextItem* loadedText = nullptr;
    for (CanvasItem* item : textLoaded.CanvasItems()) {
        if (auto* text = dynamic_cast<TextItem*>(item)) {
            loadedText = text;
            break;
        }
    }
    ctx.Check(loadedText != nullptr, QStringLiteral("The text type restores"));
    if (loadedText) {
        ctx.Check(loadedText->Text() == QStringLiteral("updated text") && loadedText->TextFont().italic() &&
                      loadedText->TextFont().underline() && loadedText->TextFont().strikeOut() &&
                      loadedText->TextColor() == QColor(QStringLiteral("#B91C1C")),
                  QStringLiteral("The text content and style restore"));
        ctx.Check(loadedText->LayerId() == textScene.ActiveLayerId() && loadedText->ZOrder() == heading->ZOrder(),
                  QStringLiteral("The text layer and height restore"));
        ctx.Check(qAbs(loadedText->ItemOpacity() - 0.35) < 0.01 && qFuzzyCompare(loadedText->opacity(), 1.0),
                  QStringLiteral("The text content opacity restores"));
        ctx.Check(qAbs(loadedText->ContentSize().width() - heading->ContentSize().width()) < 0.5 &&
                      qAbs(loadedText->ContentSize().height() - heading->ContentSize().height()) < 0.5,
                  QStringLiteral("The text size restores"));
    }
    ctx.Check(textLoaded.LayerHeightsUnique(textLoaded.ActiveLayerId()),
              QStringLiteral("Heights stay unique after loading"));

    // A hand-edited canvas may contain duplicate heights. Loading it must
    // repair them to a stable, unique sequence while preserving item order.
    QJsonObject duplicateRoot = textScene.ToJson();
    QJsonArray duplicateItems = duplicateRoot.value(QStringLiteral("items")).toArray();
    for (int i = 0; i < duplicateItems.size(); ++i) {
        QJsonObject itemJson = duplicateItems.at(i).toObject();
        itemJson.insert(QStringLiteral("zOrder"), 1);
        duplicateItems.replace(i, itemJson);
    }
    duplicateRoot.insert(QStringLiteral("items"), duplicateItems);
    CanvasScene repairedScene;
    QString repairedError;
    ctx.Check(repairedScene.FromJson(duplicateRoot, &repairedError),
              QStringLiteral("load a canvas with duplicate heights"), repairedError);
    ctx.Check(repairedScene.LayerHeightsUnique(repairedScene.ActiveLayerId()) && repairedScene.CanvasItemCount() == 2,
              QStringLiteral("Duplicate heights are repaired to unique values"));
    QSet<int> repairedHeights;
    for (CanvasItem* item : repairedScene.CanvasItems()) {
        repairedHeights.insert(item->ZOrder());
    }
    ctx.Check(repairedHeights == QSet<int>({1, 2}), QStringLiteral("The repaired heights are contiguous and unique"));

    QJsonObject oversizedRoot = textScene.ToJson();
    QJsonArray oversizedItems = oversizedRoot.value(QStringLiteral("items")).toArray();
    for (int i = 0; i < oversizedItems.size(); ++i) {
        QJsonObject itemJson = oversizedItems.at(i).toObject();
        itemJson.insert(QStringLiteral("zOrder"), 1000000 + i);
        oversizedItems.replace(i, itemJson);
    }
    oversizedRoot.insert(QStringLiteral("items"), oversizedItems);
    CanvasScene oversizedScene;
    QString oversizedError;
    ctx.Check(oversizedScene.FromJson(oversizedRoot, &oversizedError),
              QStringLiteral("load a canvas beyond the height cap"), oversizedError);
    bool oversizedRepaired = oversizedScene.LayerHeightsUnique(oversizedScene.ActiveLayerId());
    for (CanvasItem* item : oversizedScene.CanvasItems()) {
        oversizedRepaired = oversizedRepaired && item->ZOrder() <= 999999;
    }
    ctx.Check(oversizedRepaired, QStringLiteral("Out-of-range heights are repaired into the legal unique range"));

    // ---------------------------------------------------------------
}
