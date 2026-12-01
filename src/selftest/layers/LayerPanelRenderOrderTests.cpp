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


void selftest::RunLayerPanelTests(Context& ctx)
{
    // Exercise the actual layer panel buttons, not only the scene API.
    CanvasScene panelScene;
    QUndoStack panelUndo;
    panelUndo.setUndoLimit(50);
    panelScene.SetUndoStack(&panelUndo);
    LayerPanel panel(&panelScene);
    panel.resize(240, 360);

    auto* panelList = panel.findChild<QListWidget*>(QStringLiteral("LayerList"));
    QToolButton* panelAdd = nullptr;
    QToolButton* panelRemove = nullptr;
    QToolButton* panelUp = nullptr;
    QToolButton* panelDown = nullptr;
    const QList<QToolButton*> panelButtons = panel.findChildren<QToolButton*>();
    for (QToolButton* button : panelButtons) {
        if (button->text() == QStringLiteral("+")) {
            panelAdd = button;
        } else if (button->text() == QStringLiteral("−")) {
            panelRemove = button;
        } else if (button->text() == QStringLiteral("↑")) {
            panelUp = button;
        } else if (button->text() == QStringLiteral("↓")) {
            panelDown = button;
        }
    }
    ctx.Check(panelList && panelAdd && panelRemove && panelUp && panelDown,
              QStringLiteral("The layer panel builds its list and buttons"));
    ctx.Check(panelList && panelList->count() == 2,
              QStringLiteral("The layer panel shows the background and one user item"));

    if (panelList && panelAdd && panelRemove && panelUp && panelDown) {
        panelAdd->click();
        QApplication::processEvents();
        const int panelTopId = panelScene.ActiveLayerId();
        ctx.Check(panelScene.UserLayerCount() == 2 && panelList->count() == 3 && panelScene.LayerIndex(panelTopId) == 2,
                  QStringLiteral("A new panel layer sits on top"));

        panelDown->click();
        QApplication::processEvents();
        ctx.Check(panelScene.LayerIndex(panelTopId) == 1, QStringLiteral("the panel button moves a layer down"));

        panelUp->click();
        QApplication::processEvents();
        ctx.Check(panelScene.LayerIndex(panelTopId) == 2, QStringLiteral("the panel button moves a layer up"));

        auto* panelItem = MakeLineItem(QPointF(10, 10), QPointF(80, 80), QColor(QStringLiteral("#7C3AED")));
        panelScene.AddItemsWithUndo({panelItem}, QStringLiteral("panel test item"));
        QApplication::processEvents();
        ctx.Check(!panelRemove->isEnabled(), QStringLiteral("A non-empty layer disables the panel delete button"));

        panelUndo.undo();
        QApplication::processEvents();
        ctx.Check(panelRemove->isEnabled(), QStringLiteral("An empty layer enables it"));

        panelRemove->click();
        QApplication::processEvents();
        ctx.Check(panelScene.UserLayerCount() == 1 && panelList->count() == 2,
                  QStringLiteral("the panel button deletes the empty layer"));

        panelUndo.undo();
        QApplication::processEvents();
        ctx.Check(panelScene.UserLayerCount() == 2 && panelScene.HasLayer(panelTopId),
                  QStringLiteral("The panel layer delete can be undone"));
    }

    {
        CanvasScene visibilityPanelScene;
        QUndoStack visibilityPanelUndo;
        visibilityPanelScene.SetUndoStack(&visibilityPanelUndo);
        auto* lowerItem = MakeLineItem(QPointF(8, 8), QPointF(60, 60), QColor(QStringLiteral("#0F766E")));
        visibilityPanelScene.AddItemsWithUndo({lowerItem}, QStringLiteral("lower panel item"));
        const int lowerId = visibilityPanelScene.ActiveLayerId();

        visibilityPanelScene.AddLayerWithUndo(QStringLiteral("panel upper layer"));
        const int upperId = visibilityPanelScene.ActiveLayerId();
        auto* upperItem = MakeLineItem(QPointF(20, 20), QPointF(80, 80), QColor(QStringLiteral("#EA580C")));
        visibilityPanelScene.AddItemsWithUndo({upperItem}, QStringLiteral("upper panel item"));

        LayerPanel visibilityPanel(&visibilityPanelScene);
        auto* visibilityList = visibilityPanel.findChild<QListWidget*>(QStringLiteral("LayerList"));
        auto findRow = [visibilityList](int layerId) -> QListWidgetItem* {
            if (!visibilityList) {
                return nullptr;
            }
            for (int row = 0; row < visibilityList->count(); ++row) {
                QListWidgetItem* item = visibilityList->item(row);
                if (item->data(Qt::UserRole).toInt() == layerId) {
                    return item;
                }
            }
            return nullptr;
        };

        auto rowCheckBox = [visibilityList](int layerId) -> QCheckBox* {
            if (!visibilityList) {
                return nullptr;
            }
            for (int row = 0; row < visibilityList->count(); ++row) {
                QListWidgetItem* item = visibilityList->item(row);
                if (item->data(Qt::UserRole).toInt() != layerId) {
                    continue;
                }
                QWidget* widget = visibilityList->itemWidget(item);
                return widget ? widget->findChild<QCheckBox*>(QStringLiteral("LayerVisibleBox")) : nullptr;
            }
            return nullptr;
        };
        auto rowLockButton = [visibilityList](int layerId) -> QToolButton* {
            if (!visibilityList) {
                return nullptr;
            }
            for (int row = 0; row < visibilityList->count(); ++row) {
                QListWidgetItem* item = visibilityList->item(row);
                if (item->data(Qt::UserRole).toInt() != layerId) {
                    continue;
                }
                QWidget* widget = visibilityList->itemWidget(item);
                return widget ? widget->findChild<QToolButton*>(QStringLiteral("LayerLockButton")) : nullptr;
            }
            return nullptr;
        };

        QListWidgetItem* lowerRow = findRow(lowerId);
        QCheckBox* lowerBox = rowCheckBox(lowerId);
        ctx.Check(lowerRow && lowerBox && lowerBox->isChecked(),
                  QStringLiteral("The panel reflects the visibility checkbox"));
        if (lowerBox) {
            lowerBox->setChecked(false);
            QApplication::processEvents();
            ctx.Check(!visibilityPanelScene.IsLayerVisible(lowerId), QStringLiteral("Unchecking hides the layer"));
            QCheckBox* hiddenBox = rowCheckBox(lowerId);
            QLabel* hiddenLabel = hiddenBox && hiddenBox->parentWidget()
                                      ? hiddenBox->parentWidget()->findChild<QLabel*>(QStringLiteral("LayerRowLabel"))
                                      : nullptr;
            ctx.Check(hiddenBox && !hiddenBox->isChecked() && hiddenLabel &&
                          hiddenLabel->text().contains(QCoreApplication::translate("LayerPanel", "  · Hidden")),
                      QStringLiteral("The panel marks the hidden layer"));

            QListWidgetItem* hiddenRow = findRow(lowerId);
            if (hiddenRow) {
                visibilityList->setCurrentItem(hiddenRow);
                QApplication::processEvents();
                ctx.Check(visibilityPanelScene.ActiveLayerId() == lowerId &&
                              visibilityPanelScene.IsLayerVisible(lowerId),
                          QStringLiteral("Selecting a hidden layer shows it"));
                QCheckBox* shownBox = rowCheckBox(lowerId);
                ctx.Check(shownBox && shownBox->isChecked(), QStringLiteral("That auto-show syncs the checkbox"));
                if (shownBox) {
                    shownBox->setChecked(false);
                    QApplication::processEvents();
                    ctx.Check(!visibilityPanelScene.IsLayerVisible(lowerId) &&
                                  visibilityPanelScene.ActiveLayerId() == upperId,
                              QStringLiteral("Hiding the active layer picks another one"));
                }
            }
        }

        QCheckBox* backgroundBox = rowCheckBox(CanvasScene::BackgroundLayerId);
        ctx.Check(backgroundBox && backgroundBox->isChecked(),
                  QStringLiteral("The panel shows the background checkbox"));
        if (backgroundBox) {
            backgroundBox->setChecked(false);
            QApplication::processEvents();
            ctx.Check(!visibilityPanelScene.IsLayerVisible(CanvasScene::BackgroundLayerId),
                      QStringLiteral("The panel can hide the background"));
            QCheckBox* hiddenBackgroundBox = rowCheckBox(CanvasScene::BackgroundLayerId);
            if (hiddenBackgroundBox) {
                hiddenBackgroundBox->setChecked(true);
                QApplication::processEvents();
            }
            ctx.Check(visibilityPanelScene.IsLayerVisible(CanvasScene::BackgroundLayerId),
                      QStringLiteral("The panel can show it again"));
        }

        QCheckBox* allVisibleBox = visibilityPanel.findChild<QCheckBox*>(QStringLiteral("LayerVisibleAllBox"));
        ctx.Check(allVisibleBox && allVisibleBox->isTristate(),
                  QStringLiteral("The panel header has a tri-state checkbox"));
        ctx.Check(allVisibleBox && allVisibleBox->checkState() == Qt::PartiallyChecked,
                  QStringLiteral("The header checkbox reflects a partial hide"));
        if (allVisibleBox) {
            allVisibleBox->click();
            QApplication::processEvents();
            bool everyLayerVisible = true;
            for (const CanvasLayer& layer : visibilityPanelScene.Layers()) {
                if (!layer.visible) {
                    everyLayerVisible = false;
                }
            }
            ctx.Check(everyLayerVisible && allVisibleBox->checkState() == Qt::Checked,
                      QStringLiteral("It shows every layer at once"));

            allVisibleBox->click();
            QApplication::processEvents();
            bool everyLayerHidden = true;
            for (const CanvasLayer& layer : visibilityPanelScene.Layers()) {
                if (layer.visible) {
                    everyLayerHidden = false;
                }
            }
            ctx.Check(everyLayerHidden && allVisibleBox->checkState() == Qt::Unchecked,
                      QStringLiteral("It hides every layer at once"));

            allVisibleBox->click();
            QApplication::processEvents();
            bool restoredAllVisible = true;
            for (const CanvasLayer& layer : visibilityPanelScene.Layers()) {
                if (!layer.visible) {
                    restoredAllVisible = false;
                }
            }
            ctx.Check(restoredAllVisible && allVisibleBox->checkState() == Qt::Checked,
                      QStringLiteral("It shows them all again"));
        }

        QToolButton* upperLock = rowLockButton(upperId);
        if (upperLock) {
            upperLock->click();
            QApplication::processEvents();
            ctx.Check(visibilityPanelScene.IsLayerLocked(upperId) && !visibilityPanelScene.IsItemEditable(upperItem),
                      QStringLiteral("The lock button locks the layer and blocks edits"));
            QToolButton* restoredLock = rowLockButton(upperId);
            if (restoredLock) {
                restoredLock->click();
            }
            QApplication::processEvents();
            ctx.Check(!visibilityPanelScene.IsLayerLocked(upperId), QStringLiteral("A second click unlocks it"));
        }

        visibilityList->clearSelection();
        for (int row = 0; row < visibilityList->count(); ++row) {
            QListWidgetItem* item = visibilityList->item(row);
            if (item->data(Qt::UserRole).toInt() == upperId) {
                item->setSelected(true);
            }
        }
        ctx.Check(visibilityPanel.SelectedLayerIds().size() == 1 &&
                      visibilityPanel.SelectedLayerIds().first() == upperId,
                  QStringLiteral("The panel exposes the selected layer set"));

        upperItem->setSelected(true);
        QApplication::processEvents();
        ctx.Check(visibilityPanelScene.ActiveLayerId() == upperId,
                  QStringLiteral("Selecting an item selects its layer"));
    }
}

void selftest::RunPaintOrderTests(Context& ctx)
{
    // Verify the actual paint order, not just the numeric z values.
    CanvasScene paintScene;
    paintScene.ApplyCanvasSize(QSizeF(100, 100));
    const QColor redColor(QStringLiteral("#DC2626"));
    const QColor blueColor(QStringLiteral("#2563EB"));

    auto* redItem = ShapeFactory::Create(ShapeType::RECTANGLE);
    redItem->SetStyle(QColor(Qt::transparent), redColor, 1.0);
    redItem->SetContentSize(QSizeF(80, 80));
    redItem->setPos(QPointF(10, 10));
    paintScene.AddItemsWithUndo({redItem}, QStringLiteral("add a red item"));

    ctx.Check(paintScene.AddLayerWithUndo(QStringLiteral("Blue layer")),
              QStringLiteral("new upper layer for the render test"));
    auto* blueItem = ShapeFactory::Create(ShapeType::RECTANGLE);
    blueItem->SetStyle(QColor(Qt::transparent), blueColor, 1.0);
    blueItem->SetContentSize(QSizeF(80, 80));
    blueItem->setPos(QPointF(20, 20));
    paintScene.AddItemsWithUndo({blueItem}, QStringLiteral("add a blue item"));
    const int blueLayerId = paintScene.ActiveLayerId();

    const QImage painted = paintScene.RenderImage(paintScene.CanvasRect(), 1.0);
    ctx.Check(painted.pixelColor(30, 30) == QColor(QStringLiteral("#2563EB")),
              QStringLiteral("The upper item really covers the lower one"));
    ctx.Check(painted.pixelColor(15, 15) == QColor(QStringLiteral("#DC2626")),
              QStringLiteral("Outside the overlap the lower item remains"));

    paintScene.MoveLayerWithUndo(blueLayerId, -1);
    const QImage paintedLower = paintScene.RenderImage(paintScene.CanvasRect(), 1.0);
    ctx.Check(paintedLower.pixelColor(30, 30) == QColor(QStringLiteral("#DC2626")),
              QStringLiteral("After the layer moves down the coverage flips"));

    const QString demoPath = DemoCanvasPath();
    if (QFileInfo::exists(demoPath)) {
        QFile demoFile(demoPath);
        ctx.Check(demoFile.open(QIODevice::ReadOnly), QStringLiteral("read the sample canvas file"));
        const QJsonDocument demoDocument = QJsonDocument::fromJson(demoFile.readAll());
        CanvasScene demoLoaded;
        QString demoError;
        ctx.Check(demoLoaded.FromJson(demoDocument.object(), &demoError), QStringLiteral("load the sample canvas"),
                  demoError);
        ctx.Check(
            demoLoaded.UserLayerCount() == 3 && demoLoaded.ActiveLayerId() == demoLoaded.Layers().last().id &&
                demoLoaded.CanvasItemCount() == 27,
            QStringLiteral("The sample canvas keeps all layers and items"),
            QStringLiteral("layers=%1 items=%2").arg(demoLoaded.UserLayerCount()).arg(demoLoaded.CanvasItemCount()));
    }

    // ---------------------------------------------------------------
}
