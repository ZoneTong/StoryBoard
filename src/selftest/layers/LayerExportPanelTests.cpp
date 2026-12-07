#include "app/I18n.h"
#include "app/Settings.h"
#include "canvas/CanvasView.h"
#include "io/CustomShapeTemplates.h"
#include "items/CanvasItem.h"
#include "items/CanvasTypes.h"
#include "items/lines/ArcItem.h"
#include "items/lines/CurveItem.h"
#include "items/polygon/PolygonItem.h"
#include "items/properties/ArrowStyle.h"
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
#include "scene/SceneConstants.h"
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


void selftest::RunLayerExportPanelTests(Context& ctx)
{
    {
        // 默认层名不再以中文写死在数据里：行标签显示当前语言的「Layer N」，改过名的层照原名显示。
        CanvasScene nameScene;
        LayerPanel namePanel(&nameScene);
        auto* nameList = namePanel.findChild<QListWidget*>();
        const QString defaultText = QCoreApplication::translate("LayerPanel", "Layer %1").arg(1);
        QString firstRowText;
        if (nameList) {
            for (int row = 0; row < nameList->count(); ++row) {
                auto* widget = nameList->itemWidget(nameList->item(row));
                for (auto* label : widget ? widget->findChildren<QLabel*>() : QList<QLabel*>{}) {
                    if (label->objectName() == QStringLiteral("LayerRowLabel")) {
                        firstRowText = label->text();
                        break;
                    }
                }
                if (!firstRowText.isEmpty()) {
                    break;
                }
            }
        }
        ctx.Check(firstRowText.contains(defaultText),
                  QStringLiteral("The default layer row shows the layer name in the current language"),
                  QStringLiteral("row=%1 default=%2").arg(firstRowText, defaultText));
        const int userLayerId = nameScene.Layers().at(1).id;
        nameScene.RenameLayerWithUndo(userLayerId, QStringLiteral("custom layer"));
        LayerPanel renamedPanel(&nameScene);
        auto* renamedList = renamedPanel.findChild<QListWidget*>();
        QString renamedText;
        if (renamedList) {
            for (int row = 0; row < renamedList->count(); ++row) {
                auto* widget = renamedList->itemWidget(renamedList->item(row));
                for (auto* label : widget ? widget->findChildren<QLabel*>() : QList<QLabel*>{}) {
                    if (label->objectName() == QStringLiteral("LayerRowLabel")) {
                        renamedText = label->text();
                        break;
                    }
                }
                if (renamedText.contains(QStringLiteral("custom layer"))) {
                    break;
                }
                renamedText.clear();
            }
        }
        ctx.Check(renamedText.contains(QStringLiteral("custom layer")),
                  QStringLiteral("A renamed row shows the user name"), QStringLiteral("row=%1").arg(renamedText));
    }
    {
        // 行上的默认层名要按图层 id 显示，不是按列表里的行号：删掉中间一层后，
        // 剩下的层 id 不再和行序对齐，按行号会显示成别人的名字。
        CanvasScene idScene;
        idScene.AddLayerWithUndo();
        idScene.AddLayerWithUndo();
        const QList<CanvasLayer> layers = idScene.Layers();
        const int middleId = layers.at(layers.size() - 2).id;
        const int keptId = layers.constLast().id;
        idScene.RemoveLayerWithUndo(middleId);
        LayerPanel idPanel(&idScene);
        auto* idList = idPanel.findChild<QListWidget*>();
        QString keptText;
        bool middleShown = false;
        const QString keptExpected = QCoreApplication::translate("LayerPanel", "Layer %1").arg(keptId);
        const QString middleExpected = QCoreApplication::translate("LayerPanel", "Layer %1").arg(middleId);
        if (idList) {
            for (int row = 0; row < idList->count(); ++row) {
                auto* widget = idList->itemWidget(idList->item(row));
                for (auto* label : widget ? widget->findChildren<QLabel*>() : QList<QLabel*>{}) {
                    if (label->objectName() != QStringLiteral("LayerRowLabel")) {
                        continue;
                    }
                    if (label->text().contains(keptExpected)) {
                        keptText = label->text();
                    }
                    middleShown = middleShown || label->text().contains(middleExpected);
                }
            }
        }
        ctx.Check(!keptText.isEmpty() && !middleShown,
                  QStringLiteral("A layer row shows its own layer id, not the row position"),
                  QStringLiteral("kept=%1 expected=%2 middleShown=%3 id=%4")
                      .arg(keptText, keptExpected)
                      .arg(middleShown ? 1 : 0)
                      .arg(keptId));
    }

    {
        // 需求 15：图层面板选中行有高亮，且重叠图元优先命中已选图层。
        CanvasScene styleScene;
        LayerPanel stylePanel(&styleScene);
        auto* layerList = stylePanel.findChild<QListWidget*>();
        ctx.Check(layerList && layerList->count() >= 2,
                  QStringLiteral("The layer panel holds user layers and the background row"));
        QListWidgetItem* selectedEntry = nullptr;
        for (int row = 0; row < layerList->count(); ++row) {
            QListWidgetItem* entry = layerList->item(row);
            if (entry->data(Qt::UserRole).toInt() == styleScene.ActiveLayerId()) {
                selectedEntry = entry;
            }
        }
        // 高亮改由 QSS 的 selected 属性驱动，这里校验选中行确实带上了该属性。
        ctx.Check(selectedEntry && layerList->itemWidget(selectedEntry) &&
                      layerList->itemWidget(selectedEntry)->property("selected").toBool(),
                  QStringLiteral("The selected row carries a highlight"));
        ctx.Check(styleScene.PreferredLayerIds().contains(styleScene.ActiveLayerId()),
                  QStringLiteral("Selecting a layer makes it the preferred hit layer"));

        CanvasScene overlapScene;
        overlapScene.SetMode(ToolMode::EDIT);
        overlapScene.AddLayerWithUndo(QStringLiteral("Upper layer"));
        const int upperLayerId = overlapScene.ActiveLayerId();
        auto* lowerItem = ShapeFactory::Create(ShapeType::RECTANGLE);
        lowerItem->SetLayerId(CanvasScene::BackgroundLayerId + 1);
        lowerItem->SetStyle(QColor(QStringLiteral("#2563EB")), QColor(Qt::transparent), 4.0);
        lowerItem->setPos(QPointF(200, 170));
        lowerItem->SetContentSize(QSizeF(200, 140));
        auto* upperItem = ShapeFactory::Create(ShapeType::RECTANGLE);
        upperItem->SetLayerId(upperLayerId);
        upperItem->SetStyle(QColor(QStringLiteral("#DC2626")), QColor(Qt::transparent), 4.0);
        upperItem->setPos(QPointF(200, 170));
        upperItem->SetContentSize(QSizeF(200, 140));
        overlapScene.AddItemsWithUndo({lowerItem, upperItem}, QStringLiteral("overlapping item"));

        CanvasView overlapView(&overlapScene);
        overlapView.resize(640, 460);
        overlapView.SetMode(ToolMode::EDIT);
        overlapView.centerOn(QPointF(300, 240));
        QApplication::processEvents();
        const QPoint overlapPoint = overlapView.mapFromScene(QPointF(300, 240));

        overlapScene.clearSelection();
        overlapScene.SetPreferredLayerIds({CanvasScene::BackgroundLayerId + 1});
        SendMouseEvent(overlapView.viewport(), QEvent::MouseButtonPress, overlapPoint, Qt::LeftButton, Qt::LeftButton);
        SendMouseEvent(overlapView.viewport(), QEvent::MouseButtonRelease, overlapPoint, Qt::LeftButton, Qt::NoButton);
        const QList<CanvasItem*> lowerSelection = overlapScene.SelectedCanvasItems();
        ctx.Check(lowerSelection.size() == 1 && lowerSelection.first() == lowerItem,
                  QStringLiteral("In the overlap the selected layer wins"),
                  QStringLiteral("selected=%1").arg(lowerSelection.size()));

        overlapScene.clearSelection();
        overlapScene.SetPreferredLayerIds({upperLayerId});
        SendMouseEvent(overlapView.viewport(), QEvent::MouseButtonPress, overlapPoint, Qt::LeftButton, Qt::LeftButton);
        SendMouseEvent(overlapView.viewport(), QEvent::MouseButtonRelease, overlapPoint, Qt::LeftButton, Qt::NoButton);
        const QList<CanvasItem*> upperSelection = overlapScene.SelectedCanvasItems();
        ctx.Check(upperSelection.size() == 1 && upperSelection.first() == upperItem,
                  QStringLiteral("After switching layers the other layer wins"));

        // 需求 16：批量高度调整只占一条撤销记录。
        overlapScene.clearSelection();
        lowerItem->setSelected(true);
        upperItem->setSelected(true);
        QUndoStack heightUndo;
        overlapScene.SetUndoStack(&heightUndo);
        const int lowerHeightBefore = lowerItem->ZOrder();
        const int upperHeightBefore = upperItem->ZOrder();
        const int heightIndexBefore = heightUndo.index();
        const int heightChanged = overlapScene.AdjustSelectedHeights(1);
        ctx.Check(heightChanged == 2 && lowerItem->ZOrder() == lowerHeightBefore + 1 &&
                      upperItem->ZOrder() == upperHeightBefore + 1,
                  QStringLiteral("A shortcut raises every selected item height"));
        ctx.Check(heightUndo.index() == heightIndexBefore + 1,
                  QStringLiteral("The batch height change lands one undo record"));
        heightUndo.undo();
        ctx.Check(lowerItem->ZOrder() == lowerHeightBefore && upperItem->ZOrder() == upperHeightBefore,
                  QStringLiteral("The batch can be undone as a whole"));
        overlapScene.SetUndoStack(nullptr);
    }

    {
        // 需求 27：合并可见图层导出 / 每个可见图层单独导出。
        CanvasScene layerExportScene;
        CanvasBackground exportBackground;
        exportBackground.type = BackgroundType::COLOR;
        exportBackground.color = QColor(Qt::white);
        layerExportScene.SetCanvasBackground(exportBackground);

        layerExportScene.AddLayerWithUndo(QStringLiteral("Red layer"));
        const int redLayer = layerExportScene.ActiveLayerId();
        auto* red = ShapeFactory::Create(ShapeType::RECTANGLE);
        red->SetLayerId(redLayer);
        red->SetStyle(QColor(QStringLiteral("#DC2626")), QColor(QStringLiteral("#DC2626")), 8.0);
        red->setPos(QPointF(10, 10));
        red->SetContentSize(QSizeF(40, 40));
        layerExportScene.AttachItem(red);

        layerExportScene.AddLayerWithUndo(QStringLiteral("Blue layer"));
        const int blueLayer = layerExportScene.ActiveLayerId();
        auto* blue = ShapeFactory::Create(ShapeType::RECTANGLE);
        blue->SetLayerId(blueLayer);
        blue->SetStyle(QColor(QStringLiteral("#2563EB")), QColor(QStringLiteral("#2563EB")), 1.0);
        blue->setPos(QPointF(100, 100));
        blue->SetContentSize(QSizeF(40, 40));
        layerExportScene.AttachItem(blue);

        const QImage merged = layerExportScene.RenderImage(layerExportScene.CanvasRect(), 1.0);
        ctx.Check(merged.pixelColor(20, 20) == QColor(QStringLiteral("#DC2626")) &&
                      merged.pixelColor(110, 110) == QColor(QStringLiteral("#2563EB")),
                  QStringLiteral("The merged export covers every visible layer"));
        const QImage redOnly = layerExportScene.RenderLayerImage(layerExportScene.CanvasRect(), 1.0, redLayer);
        const QImage blueOnly = layerExportScene.RenderLayerImage(layerExportScene.CanvasRect(), 1.0, blueLayer);
        ctx.Check(redOnly.pixelColor(20, 20) == QColor(QStringLiteral("#DC2626")) &&
                      redOnly.pixelColor(110, 110) == QColor(Qt::white),
                  QStringLiteral("The per-layer export renders only the red layer"));
        ctx.Check(blueOnly.pixelColor(110, 110) == QColor(QStringLiteral("#2563EB")) &&
                      blueOnly.pixelColor(20, 20) == QColor(Qt::white),
                  QStringLiteral("The per-layer export renders only the blue layer"));
        // 自适应尺寸的包围框按图层算：单层只框本层图元，合并模式才是全部可见图元的并集。
        const QRectF redLayerRect = layerExportScene.LayerContentRect(redLayer);
        const QRectF blueLayerRect = layerExportScene.LayerContentRect(blueLayer);
        const QRectF allRect = layerExportScene.ContentRect();
        ctx.Check(!redLayerRect.isEmpty() && !blueLayerRect.isEmpty() && redLayerRect.left() < blueLayerRect.left() &&
                      qAbs(redLayerRect.united(blueLayerRect).width() - allRect.width()) < 0.5 &&
                      redLayerRect.width() < allRect.width(),
                  QStringLiteral("The layer box comes from its own items and their union equals the visible bound"),
                  QStringLiteral("red=%1x%2 blue=%3x%4 all=%5x%6")
                      .arg(redLayerRect.width())
                      .arg(redLayerRect.height())
                      .arg(blueLayerRect.width())
                      .arg(blueLayerRect.height())
                      .arg(allRect.width())
                      .arg(allRect.height()));
        // 描线以路径为中心向外各占半宽，包围框必须把它算进去，否则导出图边缘会被切掉。
        ctx.Check(qAbs(redLayerRect.left() - 6.0) < 0.6 && qAbs(redLayerRect.width() - 48.0) < 0.6,
                  QStringLiteral("The layer box includes the stroke half width"),
                  QStringLiteral("left=%1 width=%2").arg(redLayerRect.left()).arg(redLayerRect.width()));

        // 箭头头长是线宽的 4 倍，翅膀比描线宽得多：0°→180° 的半圆弧线两端箭头
        // 横向各外伸一个头长，包围框不把箭头算进去就会切掉半边。
        CanvasScene arrowScene;
        arrowScene.ApplyCanvasSize(QSizeF(600, 400));
        arrowScene.SetShowGrid(false);
        auto* arrowArc = new ArcItem();
        arrowArc->SetArcGeometry(QPointF(50, 50), QSizeF(200, 200), 0.0, 180.0, QColor(QStringLiteral("#1E293B")),
                                 10.0);
        arrowScene.AttachItem(arrowArc);
        const QRectF plainRect = arrowScene.ContentRect();
        arrowArc->SetArrowStyles(ArrowStyle::TRIANGLE_FILLED, ArrowStyle::TRIANGLE_FILLED);
        const QRectF arrowRect = arrowScene.ContentRect();
        const qreal headLength = 40.0; // 4 × 线宽 10
        ctx.Check(arrowRect.width() > plainRect.width() + headLength * 1.5 && arrowRect.height() >= plainRect.height(),
                  QStringLiteral("The export bound counts both arrow heads"),
                  QStringLiteral("plain=%1x%2 arrow=%3x%4")
                      .arg(plainRect.width())
                      .arg(plainRect.height())
                      .arg(arrowRect.width())
                      .arg(arrowRect.height()));
        arrowArc->SetArrowStyles(ArrowStyle::NONE, ArrowStyle::NONE);
        ctx.Check(qAbs(arrowScene.ContentRect().width() - plainRect.width()) < 0.5,
                  QStringLiteral("Without heads the bound falls back to the stroke half width"),
                  QStringLiteral("width=%1 plain=%2").arg(arrowScene.ContentRect().width()).arg(plainRect.width()));

        // 自适应尺寸对所有图元类型都得成立：这里混放“旋转粗描边矩形 + 文字 + 带箭头弧线”，
        // 逐个核对图元实际绘制轮廓都落在包围框里（描边、圆角连接、字形、箭头都不能出框）。
        CanvasScene mixedScene;
        mixedScene.ApplyCanvasSize(QSizeF(800, 600));
        mixedScene.SetShowGrid(false);
        auto* mixedRect = ShapeFactory::Create(ShapeType::RECTANGLE);
        mixedRect->setPos(QPointF(120, 90));
        mixedRect->SetContentSize(QSizeF(120, 80));
        mixedRect->SetStyle(QColor(QStringLiteral("#1E293B")), QColor(QStringLiteral("#1E293B")), 12.0);
        mixedRect->SetRotationAngle(25.0);
        mixedScene.AttachItem(mixedRect);
        auto* mixedText = new TextItem();
        mixedText->SetTextFormat(QStringLiteral("Output size"), QFont(QStringLiteral("Microsoft YaHei"), 22),
                                 QColor(QStringLiteral("#DC2626")));
        mixedText->setPos(QPointF(330, 120));
        mixedScene.AttachItem(mixedText);
        auto* mixedArc = new ArcItem();
        mixedArc->SetArcGeometry(QPointF(420, 260), QSizeF(180, 180), 0.0, 180.0, QColor(QStringLiteral("#2563EB")),
                                 10.0);
        mixedArc->SetArrowStyles(ArrowStyle::TRIANGLE_FILLED, ArrowStyle::TRIANGLE_FILLED);
        mixedScene.AttachItem(mixedArc);
        const QRectF mixedRectBox = mixedScene.ContentRect();
        bool mixedCovered = true;
        QString mixedDetail;
        for (CanvasItem* item : mixedScene.CanvasItems()) {
            const QRectF painted = item->sceneTransform().map(item->PaintedShape()).boundingRect();
            if (painted.isEmpty()) {
                continue;
            }
            const QRectF padded = mixedRectBox.adjusted(-0.5, -0.5, 0.5, 0.5);
            if (!padded.contains(painted)) {
                mixedCovered = false;
                mixedDetail = QStringLiteral("item=%1 painted=%2,%3 %4x%5 box=%6,%7 %8x%9")
                                  .arg(item->Kind())
                                  .arg(painted.left())
                                  .arg(painted.top())
                                  .arg(painted.width())
                                  .arg(painted.height())
                                  .arg(mixedRectBox.left())
                                  .arg(mixedRectBox.top())
                                  .arg(mixedRectBox.width())
                                  .arg(mixedRectBox.height());
                break;
            }
        }
        ctx.Check(mixedCovered,
                  QStringLiteral("The adaptive size covers the painted outline of shapes, text and arrows"),
                  mixedDetail);

        ExportDialog exportDialog(&layerExportScene, QDir::tempPath());
        auto* modeCombo = exportDialog.findChild<QComboBox*>(QStringLiteral("ExportLayerModeCombo"));
        ctx.Check(modeCombo && modeCombo->count() == 2 && modeCombo->currentIndex() == 0,
                  QStringLiteral("The export dialog merges visible layers by default"));
        const ExportDialog::Options mergedOptions = exportDialog.options();
        ctx.Check(!mergedOptions.separateLayers && mergedOptions.filePaths.size() == 1,
                  QStringLiteral("Merge mode writes one file"),
                  QStringLiteral("files=%1").arg(mergedOptions.filePaths.size()));
        if (modeCombo) {
            modeCombo->setCurrentIndex(1);
        }
        const ExportDialog::Options layerOptions = exportDialog.options();
        int visibleLayers = 0;
        for (const CanvasLayer& layer : layerExportScene.Layers()) {
            if (layer.visible) {
                ++visibleLayers;
            }
        }
        bool namesLookRight = layerOptions.separateLayers && layerOptions.filePaths.size() == visibleLayers &&
                              layerOptions.layerIds.size() == visibleLayers;
        for (const QString& path : layerOptions.filePaths) {
            if (!QFileInfo(path).fileName().contains(QStringLiteral("_L"))) {
                namesLookRight = false;
            }
        }
        ctx.Check(namesLookRight, QStringLiteral("Per-layer mode writes one file per visible layer"),
                  QStringLiteral("files=%1 visible=%2").arg(layerOptions.filePaths.size()).arg(visibleLayers));

        // 自适应尺寸：默认不勾，范围与比例仍按下拉；勾上后改由画布内容接管，
        // 输出尺寸恰好等于可见图元并集的最小包围框（比例 1），两个旧控件同时失效。
        CanvasView fitView(&layerExportScene);
        fitView.resize(900, 620);
        fitView.show();
        QApplication::processEvents();
        fitView.FitAll();
        ExportDialog fitDialog(&layerExportScene, QDir::tempPath(), nullptr, &fitView);
        QCheckBox* fitCheck = fitDialog.findChild<QCheckBox*>(QStringLiteral("ExportFitViewCheck"));
        auto* fitScope = fitDialog.findChild<QComboBox*>(QStringLiteral("ExportScopeCombo"));
        ctx.Check(fitCheck && fitCheck->isEnabled() && !fitCheck->isChecked(),
                  QStringLiteral("The export dialog leaves adaptive size off by default"));
        const ExportDialog::Options plainOptions = fitDialog.options();
        if (fitCheck) {
            fitCheck->setChecked(true);
        }
        QApplication::processEvents();
        const ExportDialog::Options fitOptions = fitDialog.options();
        const QRectF contentRect = layerExportScene.ContentRect();
        const qreal fitPad = scene_constants::EXPORT_FIT_PADDING;
        const int fitWidth = qCeil(fitOptions.area.width() * fitOptions.scale);
        const int fitHeight = qCeil(fitOptions.area.height() * fitOptions.scale);
        ctx.Check(fitCheck && fitCheck->isChecked() && fitOptions.area != plainOptions.area &&
                      qAbs(fitOptions.scale - 1.0) < 0.001 && fitScope && !fitScope->isEnabled() &&
                      qAbs(fitOptions.area.left() - (contentRect.left() - fitPad)) < 0.5 &&
                      qAbs(fitOptions.area.top() - (contentRect.top() - fitPad)) < 0.5 &&
                      qAbs(fitWidth - qCeil(contentRect.width() + 2.0 * fitPad)) <= 1 &&
                      qAbs(fitHeight - qCeil(contentRect.height() + 2.0 * fitPad)) <= 1,
                  QStringLiteral("With adaptive size the output equals the visible bound plus 2px"),
                  QStringLiteral("fit=%1x%2 content=%3x%4 pad=%5")
                      .arg(fitWidth)
                      .arg(fitHeight)
                      .arg(contentRect.width())
                      .arg(contentRect.height())
                      .arg(fitPad));

        // 上次勾过就记住：构造时直接带回来，范围与比例控件一开始就是关的。
        ExportDialog rememberedDialog(&layerExportScene, QDir::tempPath(), nullptr, &fitView, true);
        QCheckBox* rememberedCheck = rememberedDialog.findChild<QCheckBox*>(QStringLiteral("ExportFitViewCheck"));
        auto* rememberedScope = rememberedDialog.findChild<QComboBox*>(QStringLiteral("ExportScopeCombo"));
        const ExportDialog::Options rememberedOptions = rememberedDialog.options();
        ctx.Check(rememberedCheck && rememberedCheck->isChecked() && rememberedOptions.fitViewSize && rememberedScope &&
                      !rememberedScope->isEnabled(),
                  QStringLiteral("The last adaptive size choice is remembered"),
                  QStringLiteral("checked=%1 scopeEnabled=%2")
                      .arg(rememberedCheck && rememberedCheck->isChecked() ? 1 : 0)
                      .arg(rememberedScope && rememberedScope->isEnabled() ? 1 : 0));
    }

    {
        // 需求 28：图层名可编辑，进入撤销栈并随画布持久化。
        CanvasScene renameScene;
        QUndoStack renameUndo;
        renameUndo.setUndoLimit(30);
        renameScene.SetUndoStack(&renameUndo);
        renameScene.AddLayerWithUndo(QStringLiteral("First cut"));
        const int renameLayerId = renameScene.ActiveLayerId();
        // 建层也进了撤销栈；本段只验证重命名自己的撤销记录，先把栈清干净。
        renameUndo.clear();
        const QString beforeName = renameScene.layer(renameLayerId).name;
        ctx.Check(renameScene.RenameLayerWithUndo(renameLayerId, QStringLiteral("Final cut")),
                  QStringLiteral("The layer rename succeeds"));
        ctx.Check(renameScene.layer(renameLayerId).name == QStringLiteral("Final cut"),
                  QStringLiteral("The layer rename takes effect at once"));
        ctx.Check(renameUndo.count() == 1, QStringLiteral("The layer rename lands one undo record"));
        renameUndo.undo();
        ctx.Check(renameScene.layer(renameLayerId).name == beforeName,
                  QStringLiteral("The layer rename can be undone"));
        renameUndo.redo();
        ctx.Check(renameScene.layer(renameLayerId).name == QStringLiteral("Final cut"),
                  QStringLiteral("The layer rename can be redone"));
        ctx.Check(!renameScene.RenameLayerWithUndo(CanvasScene::BackgroundLayerId, QStringLiteral("cannot rename")),
                  QStringLiteral("The background layer name is read-only"));
        ctx.Check(!renameScene.RenameLayerWithUndo(renameLayerId, QStringLiteral("  ")),
                  QStringLiteral("An empty layer name is refused"));

        CanvasScene reloadedScene;
        ctx.Check(reloadedScene.FromJson(renameScene.ToJson()), QStringLiteral("The renamed canvas reloads"));
        ctx.Check(reloadedScene.layer(renameLayerId).name == QStringLiteral("Final cut"),
                  QStringLiteral("The layer name is persisted in the canvas"));

        LayerPanel renamePanel(&renameScene);
        auto* renameList = renamePanel.findChild<QListWidget*>(QStringLiteral("LayerList"));
        QLabel* renameLabel = nullptr;
        if (renameList) {
            for (int row = 0; row < renameList->count(); ++row) {
                if (renameList->item(row)->data(Qt::UserRole).toInt() != renameLayerId) {
                    continue;
                }
                QWidget* rowWidget = renameList->itemWidget(renameList->item(row));
                renameLabel = rowWidget ? rowWidget->findChild<QLabel*>(QStringLiteral("LayerRowLabel")) : nullptr;
                break;
            }
        }
        ctx.Check(renameLabel && renameLabel->property("layerId").toInt() == renameLayerId &&
                      renameLabel->toolTip().contains(
                          QCoreApplication::translate("LayerPanel", "Double-click to rename layer")),
                  QStringLiteral("The row name opens rename on double-click"));
        renameScene.SetUndoStack(nullptr);
    }
}
