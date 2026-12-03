#include "app/I18n.h"
#include "app/Settings.h"
#include "canvas/CanvasView.h"
#include "io/CustomShapeTemplates.h"
#include "items/CanvasTypes.h"
#include "items/lines/CurveItem.h"
#include "items/polygon/PolygonItem.h"
#include "items/shapes/ShapeAbstractItem.h"
#include "items/shapes/ShapeFactory.h"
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


void selftest::RunLayerModelTests(Context& ctx)
{
    CanvasScene& layerScene = ctx.layerScene;
    QUndoStack& layerUndo = ctx.layerUndo;

    layerUndo.setUndoLimit(100);
    layerScene.SetUndoStack(&layerUndo);
    layerScene.ApplyCanvasSize(QSizeF(400, 300));

    ctx.Check(layerScene.Layers().size() == 2 &&
                  layerScene.Layers().constFirst().id == CanvasScene::BackgroundLayerId &&
                  layerScene.LayerIndex(CanvasScene::BackgroundLayerId) == 0,
              QStringLiteral("background layer 0 included by default"));
    ctx.Check(layerScene.ActiveLayerId() == layerScene.Layers().at(1).id,
              QStringLiteral("lowest user layer active by default"));


    auto* lower = MakeLineItem(QPointF(20, 20), QPointF(180, 120), QColor(QStringLiteral("#DC2626")));
    layerScene.AddItemsWithUndo({lower}, QStringLiteral("add item to the lowest layer"));
    ctx.Check(lower->LayerId() == layerScene.ActiveLayerId() && lower->ZOrder() == 1,
              QStringLiteral("A new item joins the active layer at height 1"),
              QStringLiteral("layer=%1 height=%2").arg(lower->LayerId()).arg(lower->ZOrder()));

    auto* upper = MakeLineItem(QPointF(40, 40), QPointF(200, 160), QColor(QStringLiteral("#2563EB")));
    layerScene.AddItemsWithUndo({upper}, QStringLiteral("add a second item to the same layer"));
    ctx.Check(upper->ZOrder() == 2 && upper->zValue() > lower->zValue(),
              QStringLiteral("A newer item in the same layer takes the next height and covers the older one"));

    ctx.Check(layerScene.AddLayerWithUndo(QStringLiteral("top layer")),
              QStringLiteral("Adding a layer lands one undo record"));
    const int topLayerId = layerScene.ActiveLayerId();
    ctx.Check(layerScene.UserLayerCount() == 2 && topLayerId > CanvasScene::BackgroundLayerId,
              QStringLiteral("The new layer sits on top and becomes active"));

    auto* topLine = MakeLineItem(QPointF(60, 60), QPointF(220, 180), QColor(QStringLiteral("#059669")));
    layerScene.AddItemsWithUndo({topLine}, QStringLiteral("add item on the upper layer"));
    ctx.Check(topLine->LayerId() == topLayerId && topLine->ZOrder() == 1,
              QStringLiteral("The upper item uses the new layer"));
    ctx.Check(topLine->zValue() > upper->zValue(),
              QStringLiteral("A lower height on a higher layer still covers a lower layer item"));

    ctx.Check(layerScene.MoveLayerWithUndo(topLayerId, -1), QStringLiteral("move layer down one step"));
    ctx.Check(topLine->zValue() < lower->zValue(), QStringLiteral("Moving a layer down lowers its paint order"));
    layerUndo.undo();
    ctx.Check(topLine->zValue() > upper->zValue(), QStringLiteral("Undo restores the paint order"));
    layerUndo.redo();
    ctx.Check(topLine->zValue() < lower->zValue(), QStringLiteral("redo the layer move"));
    layerUndo.undo();

    ctx.Check(!layerScene.MoveLayerWithUndo(CanvasScene::BackgroundLayerId, 1),
              QStringLiteral("Background layer 0 cannot move up"));

    QString layerError;
    ctx.Check(!layerScene.RemoveLayerWithUndo(topLayerId, &layerError) && !layerError.isEmpty(),
              QStringLiteral("A non-empty layer cannot be deleted directly"));

    ctx.Check(layerScene.AddLayerWithUndo(QStringLiteral("temp empty layer")),
              QStringLiteral("create a temporary layer"));
    const int temporaryLayerId = layerScene.ActiveLayerId();
    ctx.Check(layerScene.RemoveLayerWithUndo(temporaryLayerId), QStringLiteral("An empty layer can be deleted"));
    ctx.Check(!layerScene.HasLayer(temporaryLayerId) && layerScene.UserLayerCount() == 2,
              QStringLiteral("Layer count drops after deleting an empty layer"));
    layerUndo.undo();
    ctx.Check(layerScene.HasLayer(temporaryLayerId) && layerScene.ActiveLayerId() == temporaryLayerId,
              QStringLiteral("undo the layer delete"));
    layerUndo.redo();
    ctx.Check(!layerScene.HasLayer(temporaryLayerId), QStringLiteral("redo the layer delete"));

    ctx.Check(layerScene.AdjustItemHeight(upper, 1), QStringLiteral("Raising an item height lands one undo record"));
    ctx.Check(upper->ZOrder() == 3 && upper->zValue() > lower->zValue(),
              QStringLiteral("After +1 the item sits higher in the layer"));
    layerUndo.undo();
    ctx.Check(upper->ZOrder() == 2, QStringLiteral("undo the +1 height change"));
    layerUndo.redo();
    ctx.Check(upper->ZOrder() == 3, QStringLiteral("redo the +1 height change"));
    layerUndo.undo();

    ctx.Check(layerScene.AdjustItemHeight(lower, 1),
              QStringLiteral("+1 swaps with an item already at the target height"));
    ctx.Check(lower->ZOrder() == 2 && upper->ZOrder() == 1 && lower->zValue() > upper->zValue(),
              QStringLiteral("+1 steps over the neighbouring item"));
    layerUndo.undo();
    ctx.Check(lower->ZOrder() == 1 && upper->ZOrder() == 2 && lower->zValue() < upper->zValue(),
              QStringLiteral("undo the height swap"));
    layerUndo.redo();
    ctx.Check(lower->ZOrder() == 2 && upper->ZOrder() == 1, QStringLiteral("redo the height swap"));
    layerUndo.undo();

    ctx.Check(layerScene.AdjustItemHeight(upper, -1), QStringLiteral("Lowering an item height lands one undo record"));
    ctx.Check(upper->ZOrder() == 1 && lower->ZOrder() == 2 && upper->zValue() < lower->zValue(),
              QStringLiteral("After -1 the item sits lower in the layer"));
    layerUndo.undo();
    ctx.Check(upper->ZOrder() == 2 && lower->ZOrder() == 1, QStringLiteral("undo the -1 height change"));

    ctx.Check(layerScene.AdjustItemHeight(lower, -1) && lower->ZOrder() == 0, QStringLiteral("Height can drop to 0"));
    ctx.Check(!layerScene.AdjustItemHeight(lower, -1) && lower->ZOrder() == 0,
              QStringLiteral("Height never goes below 0"));
    layerUndo.undo();
    ctx.Check(lower->ZOrder() == 1, QStringLiteral("undo the drop to height 0"));

    // 需求 24：height 合法值包含 0；编辑面板的高度行必须原样显示 0，不能夹成 1，
    // 也不能因为层内存在 height 空洞而把上限收紧（行实现见 HeightValueRow）。
    lower->SetZOrder(0);
    ctx.Check(lower->ZOrder() == 0, QStringLiteral("Height 0 is kept as is"));
    lower->SetZOrder(1);

    ctx.Check(layerScene.MoveItemToAdjacentLayer(lower, 1), QStringLiteral("move the item one layer up"));
    ctx.Check(lower->LayerId() == topLayerId && lower->zValue() > topLine->zValue(),
              QStringLiteral("After the cross-layer move the item covers the target layer item"));
    layerUndo.undo();
    ctx.Check(lower->LayerId() == layerScene.Layers().at(1).id && lower->ZOrder() == 1,
              QStringLiteral("undo the cross-layer move"));
    layerUndo.redo();
    ctx.Check(lower->LayerId() == topLayerId, QStringLiteral("redo the cross-layer move"));
    layerUndo.undo();

    const QJsonObject layerRoot = layerScene.ToJson();
    ctx.Check(layerRoot.value(QStringLiteral("version")).toInt() == 2 &&
                  layerRoot.value(QStringLiteral("layers")).toArray().size() == 3 &&
                  layerRoot.value(QStringLiteral("activeLayer")).toInt() == layerScene.ActiveLayerId(),
              QStringLiteral("canvas saves layers and the active layer"));
    const QByteArray layerBytes = QJsonDocument(layerRoot).toJson(QJsonDocument::Compact);
    ctx.Check(layerBytes.contains("\"layer\":") && layerBytes.contains("\"height\":"),
              QStringLiteral("canvas saves the item layer and height"));

    CanvasScene layerLoaded;
    QString layerLoadError;
    ctx.Check(layerLoaded.FromJson(layerRoot, &layerLoadError), QStringLiteral("deserialize the layer canvas"),
              layerLoadError);
    ctx.Check(layerLoaded.Layers() == layerScene.Layers() && layerLoaded.ActiveLayerId() == layerScene.ActiveLayerId(),
              QStringLiteral("Layer order and active layer are restored"));
    ctx.Check(layerLoaded.CanvasItemCount() == 3, QStringLiteral("Item count matches after loading"));
    bool layerRoundTrip = layerLoaded.CanvasItemCount() == layerScene.CanvasItemCount();
    for (const CanvasLayer& entry : layerScene.Layers()) {
        if (layerLoaded.LayerItemCount(entry.id) != layerScene.LayerItemCount(entry.id)) {
            layerRoundTrip = false;
            break;
        }
    }
    ctx.Check(layerRoundTrip, QStringLiteral("Item layer membership is restored"));

    QJsonObject missingLayersRoot = layerRoot;
    missingLayersRoot.remove(QStringLiteral("layers"));
    missingLayersRoot.remove(QStringLiteral("activeLayer"));
    CanvasScene missingLayersScene;
    QString missingLayersError;
    ctx.Check(!missingLayersScene.FromJson(missingLayersRoot, &missingLayersError),
              QStringLiteral("A canvas without a layer array is rejected"));

    // ---------------------------------------------------------------

    ctx.lowerLine = lower;
    ctx.upperLine = upper;
    ctx.topLine = topLine;
    ctx.topLayerId = topLayerId;
}

void selftest::RunLayerVisibilityLockTests(Context& ctx)
{
    CanvasScene& layerScene = ctx.layerScene;
    CurveItem* lower = ctx.lowerLine;
    CurveItem* upper = ctx.upperLine;
    CurveItem* topLine = ctx.topLine;
    const int& topLayerId = ctx.topLayerId;

    const int lowerLayerId = layerScene.Layers().at(1).id;
    layerScene.SetMode(ToolMode::EDIT);
    ctx.Check(layerScene.IsItemEditable(topLine) && layerScene.IsItemEditable(lower) &&
                  layerScene.IsItemEditable(upper),
              QStringLiteral("In edit mode every item on a visible unlocked layer is editable"));
    ctx.Check((topLine->flags() & QGraphicsItem::ItemIsSelectable) != 0 &&
                  (lower->flags() & QGraphicsItem::ItemIsSelectable) != 0 &&
                  (upper->flags() & QGraphicsItem::ItemIsSelectable) != 0,
              QStringLiteral("Items on a visible unlocked layer can be selected"));

    layerScene.SelectAllItems();
    ctx.Check(topLine->isSelected() && lower->isSelected() && upper->isSelected(),
              QStringLiteral("Select-all covers every item on visible unlocked layers"));
    layerScene.clearSelection();

    ctx.Check(layerScene.SetLayerLocked(lowerLayerId, true) && layerScene.IsLayerLocked(lowerLayerId),
              QStringLiteral("lock the layer"));
    ctx.Check(!layerScene.IsItemEditable(lower) && (lower->flags() & QGraphicsItem::ItemIsSelectable) == 0,
              QStringLiteral("Items on a locked layer are neither editable nor selectable"));
    ctx.Check(layerScene.IsItemEditable(topLine), QStringLiteral("Locking one layer leaves other layers editable"));
    ctx.Check(layerScene.IsLayerLocked(CanvasScene::BackgroundLayerId),
              QStringLiteral("The background layer is locked by default"));
    ctx.Check(!layerScene.SetLayerLocked(CanvasScene::BackgroundLayerId, false) &&
                  layerScene.IsLayerLocked(CanvasScene::BackgroundLayerId),
              QStringLiteral("The background lock cannot be changed"));
    ctx.Check(layerScene.SetLayerLocked(lowerLayerId, false) && layerScene.IsItemEditable(lower),
              QStringLiteral("Unlocking the layer makes items editable again"));

    layerScene.SetActiveLayer(lowerLayerId);
    ctx.Check(layerScene.ActiveLayerId() == lowerLayerId && layerScene.IsLayerVisible(lowerLayerId),
              QStringLiteral("Switching the active layer makes it visible"));
    ctx.Check(layerScene.IsItemEditable(topLine) && layerScene.IsItemEditable(lower),
              QStringLiteral("Switching the active layer leaves other editable layers alone"));

    ctx.Check(layerScene.SetLayerVisible(topLayerId, false), QStringLiteral("hide a non-active layer"));
    ctx.Check(!layerScene.IsLayerVisible(topLayerId) && !topLine->isVisible(),
              QStringLiteral("Items on a hidden layer are invisible"));
    ctx.Check(!layerScene.IsItemEditable(topLine) && !topLine->isSelected(),
              QStringLiteral("Items on a hidden layer are not editable"));
    ctx.Check(layerScene.IsItemEditable(lower),
              QStringLiteral("Hiding another layer does not affect the active layer"));

    ctx.Check(layerScene.SetLayerVisible(topLayerId, true), QStringLiteral("show the non-active layer"));
    ctx.Check(topLine->isVisible() && layerScene.IsItemEditable(topLine),
              QStringLiteral("Showing the layer again makes items editable"));

    layerScene.SetActiveLayer(topLayerId);
    ctx.Check(layerScene.SetLayerVisible(topLayerId, false), QStringLiteral("hide the active layer"));
    ctx.Check(layerScene.ActiveLayerId() != topLayerId && !layerScene.IsLayerVisible(topLayerId) &&
                  layerScene.IsLayerVisible(layerScene.ActiveLayerId()),
              QStringLiteral("Hiding the active layer switches to another visible layer"));
    ctx.Check(!layerScene.IsItemEditable(topLine),
              QStringLiteral("Items on the previously active layer become non-editable"));

    const QRectF hiddenContent = layerScene.ContentRect();
    ctx.Check(hiddenContent.right() < topLine->SceneContentRect().right() - 1.0,
              QStringLiteral("Hidden layers stay out of the content bounds"),
              QStringLiteral("contentRight=%1 hiddenItemRight=%2")
                  .arg(hiddenContent.right())
                  .arg(topLine->SceneContentRect().right()));

    layerScene.SetActiveLayer(topLayerId);
    ctx.Check(layerScene.IsLayerVisible(topLayerId) && topLine->isVisible() && layerScene.IsItemEditable(topLine),
              QStringLiteral("Selecting a hidden layer shows it and allows edits"));

    CanvasBackground visibilityBackground;
    visibilityBackground.type = BackgroundType::COLOR;
    visibilityBackground.color = QColor(QStringLiteral("#FEF3C7"));
    layerScene.SetCanvasBackground(visibilityBackground);
    ctx.Check(layerScene.SetLayerVisible(CanvasScene::BackgroundLayerId, false),
              QStringLiteral("hide the background layer"));
    const QImage noBackgroundImage = layerScene.RenderImage(layerScene.CanvasRect(), 1.0);
    ctx.Check(noBackgroundImage.pixelColor(5, 5).alpha() == 0,
              QStringLiteral("A hidden background exports with a transparent base"));
    ctx.Check(layerScene.SetLayerVisible(CanvasScene::BackgroundLayerId, true),
              QStringLiteral("show the background layer"));
    const QImage backgroundImage = layerScene.RenderImage(layerScene.CanvasRect(), 1.0);
    ctx.Check(backgroundImage.pixelColor(5, 5) == visibilityBackground.color,
              QStringLiteral("Showing the background restores its color"));

    ctx.Check(layerScene.SetLayerVisible(lowerLayerId, false), QStringLiteral("hide the lower layer holding items"));
    ctx.Check(layerScene.SetLayerVisible(CanvasScene::BackgroundLayerId, false),
              QStringLiteral("hide the background before saving"));
    const QJsonObject visibilityRoot = layerScene.ToJson();
    const QJsonArray visibilityLayers = visibilityRoot.value(QStringLiteral("layers")).toArray();
    bool lowerHiddenInJson = false;
    bool backgroundHiddenInJson = false;
    for (const QJsonValue& value : visibilityLayers) {
        const QJsonObject layerJson = value.toObject();
        const int id = layerJson.value(QStringLiteral("id")).toInt();
        if (id == lowerLayerId) {
            lowerHiddenInJson = !layerJson.value(QStringLiteral("visible")).toBool(true);
        }
        if (id == CanvasScene::BackgroundLayerId) {
            backgroundHiddenInJson = !layerJson.value(QStringLiteral("visible")).toBool(true);
        }
    }
    ctx.Check(lowerHiddenInJson && backgroundHiddenInJson, QStringLiteral("canvas saves layer visibility"));

    CanvasScene visibilityLoaded;
    QString visibilityLoadError;
    ctx.Check(visibilityLoaded.FromJson(visibilityRoot, &visibilityLoadError),
              QStringLiteral("deserialize layer visibility"), visibilityLoadError);
    ctx.Check(!visibilityLoaded.IsLayerVisible(lowerLayerId) &&
                  !visibilityLoaded.IsLayerVisible(CanvasScene::BackgroundLayerId) &&
                  visibilityLoaded.IsLayerVisible(topLayerId),
              QStringLiteral("Visibility is restored after loading"));

    QJsonObject hiddenActiveRoot = visibilityRoot;
    QJsonArray hiddenActiveLayers = hiddenActiveRoot.value(QStringLiteral("layers")).toArray();
    for (int i = 0; i < hiddenActiveLayers.size(); ++i) {
        QJsonObject layerJson = hiddenActiveLayers.at(i).toObject();
        if (layerJson.value(QStringLiteral("id")).toInt() == topLayerId) {
            layerJson.insert(QStringLiteral("visible"), false);
            hiddenActiveLayers.replace(i, layerJson);
        }
    }
    hiddenActiveRoot.insert(QStringLiteral("layers"), hiddenActiveLayers);
    CanvasScene hiddenActiveScene;
    QString hiddenActiveError;
    ctx.Check(hiddenActiveScene.FromJson(hiddenActiveRoot, &hiddenActiveError),
              QStringLiteral("load a canvas whose active layer is hidden"), hiddenActiveError);
    ctx.Check(hiddenActiveScene.ActiveLayerId() == topLayerId && hiddenActiveScene.IsLayerVisible(topLayerId),
              QStringLiteral("Loading auto-shows the active layer"));

    // A hidden layer must also be absent from actual rendering.
    CanvasScene hiddenPaintScene;
    hiddenPaintScene.ApplyCanvasSize(QSizeF(120, 120));
    hiddenPaintScene.SetShowGrid(false);
    hiddenPaintScene.SetMode(ToolMode::EDIT);
    const QColor redColor(QStringLiteral("#DC2626"));
    const QColor blueColor(QStringLiteral("#2563EB"));

    auto* redImage = ShapeFactory::Create(ShapeType::RECTANGLE);
    redImage->SetStyle(QColor(Qt::transparent), redColor, 1.0);
    redImage->SetContentSize(QSizeF(80, 80));
    redImage->setPos(QPointF(10, 10));
    hiddenPaintScene.AddItemsWithUndo({redImage}, QStringLiteral("add a red item"));

    ctx.Check(hiddenPaintScene.AddLayerWithUndo(QStringLiteral("blue layer")),
              QStringLiteral("new upper layer for the hidden render test"));
    auto* blueImage = ShapeFactory::Create(ShapeType::RECTANGLE);
    blueImage->SetStyle(QColor(Qt::transparent), blueColor, 1.0);
    blueImage->SetContentSize(QSizeF(80, 80));
    blueImage->setPos(QPointF(20, 20));
    hiddenPaintScene.AddItemsWithUndo({blueImage}, QStringLiteral("add a blue item"));
    const int hiddenBlueLayerId = hiddenPaintScene.ActiveLayerId();

    ctx.Check(hiddenPaintScene.SetLayerVisible(hiddenBlueLayerId, false), QStringLiteral("hide the blue layer"));
    ctx.Check(hiddenPaintScene.ActiveLayerId() != hiddenBlueLayerId,
              QStringLiteral("Hiding the active layer switches the edit layer"));
    const QImage paintedHidden = hiddenPaintScene.RenderImage(hiddenPaintScene.CanvasRect(), 1.0);
    ctx.Check(paintedHidden.pixelColor(30, 30) == QColor(QStringLiteral("#DC2626")),
              QStringLiteral("Items on a hidden layer are not rendered"));
    ctx.Check(hiddenPaintScene.ContentRect().right() < blueImage->SceneContentRect().right() - 1.0,
              QStringLiteral("Items on a hidden layer stay out of the content bounds"));

    ctx.Check(hiddenPaintScene.SetLayerVisible(hiddenBlueLayerId, true), QStringLiteral("show the blue layer"));
    const QImage paintedShown = hiddenPaintScene.RenderImage(hiddenPaintScene.CanvasRect(), 1.0);
    ctx.Check(paintedShown.pixelColor(30, 30) == QColor(QStringLiteral("#2563EB")),
              QStringLiteral("Showing the layer renders its items again"));
    ctx.Check(hiddenPaintScene.IsItemEditable(blueImage) && hiddenPaintScene.IsItemEditable(redImage),
              QStringLiteral("Items on a shown non-active layer are editable too"));
    ctx.Check(hiddenPaintScene.SetLayerLocked(hiddenBlueLayerId, true), QStringLiteral("lock the blue layer"));
    ctx.Check(!hiddenPaintScene.IsItemEditable(blueImage) && hiddenPaintScene.IsItemEditable(redImage),
              QStringLiteral("Locking the blue layer only blocks that layer"));
    ctx.Check(hiddenPaintScene.SetLayerLocked(hiddenBlueLayerId, false), QStringLiteral("unlock the blue layer"));
    ctx.Check(hiddenPaintScene.IsItemEditable(blueImage), QStringLiteral("Unlocking makes items editable"));

    CanvasScene singleLayerScene;
    singleLayerScene.SetMode(ToolMode::EDIT);
    const int singleLayerId = singleLayerScene.ActiveLayerId();
    ctx.Check(!singleLayerScene.SetLayerVisible(singleLayerId, false) && singleLayerScene.IsLayerVisible(singleLayerId),
              QStringLiteral("The last editable layer cannot be hidden"));

    // ---------------------------------------------------------------
}
