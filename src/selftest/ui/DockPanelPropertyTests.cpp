#include "app/I18n.h"
#include "app/Settings.h"
#include "canvas/CanvasView.h"
#include "io/CustomShapeTemplates.h"
#include "items/CanvasTypes.h"
#include "items/lines/ArcItem.h"
#include "items/lines/CurveItem.h"
#include "items/lines/StraightLineItem.h"
#include "items/polygon/PolygonItem.h"
#include "items/properties/ItemStyleVisuals.h"
#include "items/shapes/AllShapes.h"
#include "items/shapes/SectorItem.h"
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
#include "ui/panels/customshape/CustomShapePanel.h"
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
#include <QKeyEvent>
#include <QLabel>
#include <QLayout>
#include <QLineEdit>
#include <QLineF>
#include <QLinearGradient>
#include <QListWidget>
#include <QListWidgetItem>
#include <QMarginsF>
#include <QMenu>
#include <QMenuBar>
#include <QMetaObject>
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
#include <QTabWidget>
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

void selftest::RunDockPanelPropertyTests(Context& ctx)
{
    // 属性联动：多边形填充描线 / 混合选中撤销 / 文字图片行 / 悬浮与停靠显隐。
    const QString dockConfig = QDir(ctx.workDirectory).filePath(QStringLiteral("dock-panel-content-config.ini"));
    QFile::remove(dockConfig);
    qputenv("STORYBOARD_CONFIG", dockConfig.toLocal8Bit());
    MainWindow dockWindow;
    dockWindow.resize(1200, 800);
    dockWindow.show();
    QApplication::processEvents();
    CanvasScene* dockScene = dockWindow.Scene();
    CanvasView* dockView = dockWindow.findChild<CanvasView*>();
    if (dockView) {
        dockView->SetMode(ToolMode::EDIT);
    }
    QApplication::processEvents();
    auto* insertedShape = ShapeFactory::Create(ShapeType::RECTANGLE);
    insertedShape->setPos(QPointF(160.0, 140.0));
    insertedShape->SetContentSize(QSizeF(140.0, 100.0));
    dockScene->AddItemsWithUndo({insertedShape}, QStringLiteral("Add rectangle"));
    insertedShape->setSelected(true);
    QApplication::processEvents();
    ShapeAbstractItem* selectedShape = dockScene->SelectedCanvasItems().isEmpty()
                                           ? nullptr
                                           : dynamic_cast<ShapeAbstractItem*>(dockScene->SelectedCanvasItems().first());
    PropertiesPanel* dockPanel = dockWindow.findChild<PropertiesPanel*>(QStringLiteral("PropertiesPanel"));
    QDockWidget* propertiesDock = dockWindow.findChild<QDockWidget*>(QStringLiteral("PropertiesPanelDock"));
    if (selectedShape && dockPanel) {
        // 需求：属性窗里可编辑的身份 / 几何字段，在编辑面板里同样有行且能改。
        QLineEdit* itemNameEdit = dockPanel->findChild<QLineEdit*>(QStringLiteral("ItemNameEdit"));
        QDoubleSpinBox* positionXSpin = dockPanel->findChild<QDoubleSpinBox*>(QStringLiteral("ItemPositionXSpin"));
        QDoubleSpinBox* sizeWidthSpin = dockPanel->findChild<QDoubleSpinBox*>(QStringLiteral("ItemSizeWidthSpin"));
        QDoubleSpinBox* rotationSpin = dockPanel->findChild<QDoubleSpinBox*>(QStringLiteral("ItemRotationSpin"));
        if (rotationSpin && positionXSpin && sizeWidthSpin) {
            // 几何行的悬停提示走 PropertiesPanel 上下文的 qm 翻译，且行图标不再
            // 泄漏 ItemRotationSpin 这类内部对象名。
            const auto& tip = [](QDoubleSpinBox* spin) { return spin->toolTip(); };
            const QString rotationTip = QCoreApplication::translate("PropertiesPanel", "Rotation");
            const QString positionTip = QCoreApplication::translate("PropertiesPanel", "Position");
            const QString sizeTip = QCoreApplication::translate("PropertiesPanel", "Item size");
            ctx.Check(tip(rotationSpin) == rotationTip && tip(positionXSpin) == positionTip &&
                          tip(sizeWidthSpin) == sizeTip && !tip(rotationSpin).contains(QStringLiteral("Item")),
                      QStringLiteral("The edit panel rotate / position / size row hints are translated"),
                      QStringLiteral("%1|%2|%3").arg(tip(rotationSpin), tip(positionXSpin), tip(sizeWidthSpin)));
        }

        const QString nameBeforeEdit = selectedShape->Name();
        if (itemNameEdit) {
            itemNameEdit->setText(QStringLiteral("panel rename"));
            QMetaObject::invokeMethod(itemNameEdit, "editingFinished");
            QApplication::processEvents();
        }
        ctx.Check(selectedShape->Name() == QStringLiteral("panel rename"),
                  QStringLiteral("The edit panel rename applies to the item"), selectedShape->Name());
        dockScene->UndoStack()->undo();
        QApplication::processEvents();
        ctx.Check(selectedShape->Name() == nameBeforeEdit, QStringLiteral("Undo restore the item name"),
                  selectedShape->Name());

        QComboBox* itemLayerCombo = dockPanel->findChild<QComboBox*>(QStringLiteral("ItemLayerCombo"));
        QSpinBox* itemHeightSpin = dockPanel->findChild<QSpinBox*>(QStringLiteral("ItemHeightSpin"));
        if (itemLayerCombo && itemLayerCombo->count() > 1) {
            const int layerBeforeEdit = selectedShape->LayerId();
            itemLayerCombo->setCurrentIndex(1);
            QApplication::processEvents();
            ctx.Check(selectedShape->LayerId() != layerBeforeEdit,
                      QStringLiteral("The edit panel layer row moves the item to the target layer"),
                      QStringLiteral("%1->%2").arg(layerBeforeEdit).arg(selectedShape->LayerId()));
            dockScene->UndoStack()->undo();
            QApplication::processEvents();
        }
        if (itemHeightSpin) {
            const int heightBeforeEdit = selectedShape->ZOrder();
            itemHeightSpin->setValue(heightBeforeEdit + 1);
            QApplication::processEvents();
            ctx.Check(selectedShape->ZOrder() == heightBeforeEdit + 1,
                      QStringLiteral("The edit panel height row sets the in-layer height"),
                      QStringLiteral("%1->%2").arg(heightBeforeEdit).arg(selectedShape->ZOrder()));
            dockScene->UndoStack()->undo();
            QApplication::processEvents();
        }

        const QPointF positionBeforeEdit = selectedShape->pos();
        if (positionXSpin) {
            positionXSpin->setValue(210.0);
            QApplication::processEvents();
        }
        ctx.Check(qAbs(selectedShape->pos().x() - 210.0) < 0.01,
                  QStringLiteral("The edit panel position row applies to the item"),
                  QString::number(selectedShape->pos().x()));
        dockScene->UndoStack()->undo();
        QApplication::processEvents();
        ctx.Check(qAbs(selectedShape->pos().x() - positionBeforeEdit.x()) < 0.01,
                  QStringLiteral("Undo restores the original coordinates"));

        const QSizeF sizeBeforeEdit = selectedShape->ContentSize();
        if (sizeWidthSpin) {
            sizeWidthSpin->setValue(170.0);
            QApplication::processEvents();
        }
        ctx.Check(qAbs(selectedShape->ContentSize().width() - 170.0) < 0.01,
                  QStringLiteral("The edit panel size row applies to the item"),
                  QString::number(selectedShape->ContentSize().width()));
        dockScene->UndoStack()->undo();
        QApplication::processEvents();
        ctx.Check(qAbs(selectedShape->ContentSize().width() - sizeBeforeEdit.width()) < 0.01,
                  QStringLiteral("Undo restores the original size"));

        const qreal rotationBeforeEdit = selectedShape->RotationAngle();
        if (rotationSpin) {
            rotationSpin->setValue(20.0);
            QApplication::processEvents();
        }
        ctx.Check(qAbs(selectedShape->RotationAngle() - 20.0) < 0.01,
                  QStringLiteral("The edit panel rotate row applies to the item"),
                  QString::number(selectedShape->RotationAngle()));
        dockScene->UndoStack()->undo();
        QApplication::processEvents();
        ctx.Check(qAbs(selectedShape->RotationAngle() - rotationBeforeEdit) < 0.01,
                  QStringLiteral("Undo restores the original angle"));

        // 平行四边形内角与椭圆长短半轴：属性窗里的专属几何字段，面板同样提供。
        auto* panelParallelogram = ShapeFactory::Create(ShapeType::PARALLELOGRAM);
        panelParallelogram->setPos(QPointF(620.0, 150.0));
        dockScene->AddItemsWithUndo({panelParallelogram}, QStringLiteral("Add panel parallelogram"));
        dockScene->clearSelection();
        panelParallelogram->setSelected(true);
        QApplication::processEvents();
        QDoubleSpinBox* parallelogramAngleSpin =
            dockPanel->findChild<QDoubleSpinBox*>(QStringLiteral("ItemInteriorAngleSpin"));
        if (parallelogramAngleSpin) {
            parallelogramAngleSpin->setValue(75);
            QApplication::processEvents();
        }
        const qreal panelAngle = panelParallelogram->PropertyValue(ItemProperty::PARALLELOGRAM_ANGLE).toDouble();
        ctx.Check(qAbs(panelAngle - 75.0) < 0.01,
                  QStringLiteral("The edit panel inner-angle row applies to a parallelogram"),
                  QString::number(panelAngle));
        dockScene->UndoStack()->undo();
        QApplication::processEvents();

        // 内角 B 与 A 合成同一行：平行四边形把 B 当补角，改 B 要回算 A。
        QDoubleSpinBox* parallelogramAngleBSpin =
            dockPanel->findChild<QDoubleSpinBox*>(QStringLiteral("ItemInteriorAngleBSpin"));
        if (parallelogramAngleBSpin) {
            parallelogramAngleBSpin->setValue(110);
            QApplication::processEvents();
        }
        const qreal panelAngleFromB = panelParallelogram->PropertyValue(ItemProperty::PARALLELOGRAM_ANGLE).toDouble();
        ctx.Check(qAbs(panelAngleFromB - 70.0) < 0.01,
                  QStringLiteral("Setting inner angle B derives inner angle A from the complement"),
                  QString::number(panelAngleFromB));
        dockScene->UndoStack()->undo();
        QApplication::processEvents();

        auto* panelEllipse = ShapeFactory::Create(ShapeType::ELLIPSE);
        panelEllipse->setPos(QPointF(620.0, 320.0));
        panelEllipse->SetContentSize(QSizeF(140.0, 100.0));
        dockScene->AddItemsWithUndo({panelEllipse}, QStringLiteral("Add panel ellipse"));
        dockScene->clearSelection();
        panelEllipse->setSelected(true);
        QApplication::processEvents();
        QDoubleSpinBox* majorAxisSpin = dockPanel->findChild<QDoubleSpinBox*>(QStringLiteral("ItemMajorAxisSpin"));
        if (majorAxisSpin) {
            majorAxisSpin->setValue(90.0);
            QApplication::processEvents();
        }
        ctx.Check(
            qAbs(panelEllipse->ContentSize().width() - 180.0) < 0.01 &&
                qAbs(panelEllipse->ContentSize().height() - 100.0) < 0.01,
            QStringLiteral("The edit panel semi-major row rewrites the ellipse size"),
            QStringLiteral("%1×%2").arg(panelEllipse->ContentSize().width()).arg(panelEllipse->ContentSize().height()));
        dockScene->UndoStack()->undo();
        QApplication::processEvents();
        ctx.Check(qAbs(panelEllipse->ContentSize().width() - 140.0) < 0.01,
                  QStringLiteral("Undo restores the ellipse size"));

        // 弧线长短半轴：与椭圆共用同一对行（属性交集驱动显隐），写入保持椭圆中心，
        // 走编辑面板的属性表撤销记录。
        auto* panelArc = new ArcItem;
        panelArc->SetArcGeometry(QPointF(620.0, 460.0), QSizeF(200.0, 100.0), 15.0, 140.0, QColor(Qt::black), 2.0);
        dockScene->AddItemsWithUndo({panelArc}, QStringLiteral("Add panel arc"));
        dockScene->clearSelection();
        panelArc->setSelected(true);
        QApplication::processEvents();
        QDoubleSpinBox* arcMajorSpin = dockPanel->findChild<QDoubleSpinBox*>(QStringLiteral("ItemMajorAxisSpin"));
        if (arcMajorSpin) {
            arcMajorSpin->setValue(90.0);
            QApplication::processEvents();
        }
        ctx.Check(qAbs(panelArc->EllipseSize().width() - 180.0) < 0.01 &&
                      qAbs(panelArc->EllipseSize().height() - 100.0) < 0.01,
                  QStringLiteral("The edit panel semi-major row rewrites the arc ellipse frame"),
                  QStringLiteral("%1x%2").arg(panelArc->EllipseSize().width()).arg(panelArc->EllipseSize().height()));
        dockScene->UndoStack()->undo();
        QApplication::processEvents();
        ctx.Check(qAbs(panelArc->EllipseSize().width() - 200.0) < 0.01 &&
                      qAbs(panelArc->EllipseSize().height() - 100.0) < 0.01,
                  QStringLiteral("Undo restores the arc ellipse frame"));

        // 起止角一行：两个框分别是起始角与扫过角，落盘字段与显示口径一致。
        QSpinBox* arcStartSpin = dockPanel->findChild<QSpinBox*>(QStringLiteral("ItemArcStartSpin"));
        QSpinBox* arcSweepSpin = dockPanel->findChild<QSpinBox*>(QStringLiteral("ItemArcSweepSpin"));
        if (arcSweepSpin) {
            arcSweepSpin->setValue(190);
            QApplication::processEvents();
        }
        ctx.Check(qAbs(panelArc->StartAngle() - 15.0) < 0.01 && qAbs(panelArc->SweepAngle() - 190.0) < 0.01,
                  QStringLiteral("Changing the sweep angle leaves the start angle alone"),
                  QStringLiteral("start=%1 sweep=%2").arg(panelArc->StartAngle()).arg(panelArc->SweepAngle()));
        dockScene->UndoStack()->undo();
        QApplication::processEvents();
        if (arcStartSpin) {
            arcStartSpin->setValue(40);
            QApplication::processEvents();
        }
        ctx.Check(qAbs(panelArc->StartAngle() - 40.0) < 0.01 && qAbs(panelArc->SweepAngle() - 140.0) < 0.01,
                  QStringLiteral("Changing the start angle leaves the sweep alone"),
                  QStringLiteral("start=%1 sweep=%2").arg(panelArc->StartAngle()).arg(panelArc->SweepAngle()));
        dockScene->UndoStack()->undo();
        QApplication::processEvents();

        // 类型行：扇形 / 弧线 / 角度线三型互换。下拉回显当前类型，切换即换类，
        // 几何、起止角与描线样式沿用原图元，撤销换回旧图元。
        QComboBox* typeCombo = dockPanel->findChild<QComboBox*>(QStringLiteral("ItemTypeCombo"));
        if (typeCombo) {
            typeCombo->setCurrentIndex(typeCombo->findData(QStringLiteral("sector")));
            QApplication::processEvents();
        }
        // 类型名走 StoryBoard 上下文的 UiText：缺条目时中文界面会漏出英文 Sector，
        // 这里按同一上下文取译文比对，英文界面下则两边都是英文。
        if (typeCombo) {
            const int sectorIndex = typeCombo->findData(QStringLiteral("sector"));
            ctx.Check(sectorIndex >= 0 &&
                          typeCombo->itemText(sectorIndex) == QCoreApplication::translate("StoryBoard", "Sector"),
                      QStringLiteral("The sector option in the type row has a translation"),
                      QStringLiteral("text=%1").arg(sectorIndex >= 0 ? typeCombo->itemText(sectorIndex) : QString()));
        }
        SectorItem* convertedSector = nullptr;
        for (CanvasItem* item : dockScene->CanvasItems()) {
            if (auto* sector = dynamic_cast<SectorItem*>(item)) {
                convertedSector = sector;
            }
        }
        ctx.Check(convertedSector != nullptr && convertedSector->isSelected(),
                  QStringLiteral("After switching to sector the canvas holds a selected sector item"));
        // 上一段把起始角改成 40 后又撤销回 15，这里按撤销后的当前值比对。
        ctx.Check(convertedSector && qAbs(convertedSector->StartAngle() - 15.0) < 0.01 &&
                      qAbs(convertedSector->SweepAngle() - 140.0) < 0.01,
                  QStringLiteral("Switching between the three shapes keeps the start and sweep angles"),
                  convertedSector ? QStringLiteral("start=%1 sweep=%2")
                                        .arg(convertedSector->StartAngle())
                                        .arg(convertedSector->SweepAngle())
                                  : QString());
        dockScene->UndoStack()->undo();
        QApplication::processEvents();
        ctx.Check(dockScene->selectedItems().size() == 1 &&
                      dynamic_cast<ArcItem*>(dockScene->selectedItems().first()) != nullptr,
                  QStringLiteral("Undo restores the arc and reselects it"));


        // 需求 2：多选也开放旋转 / 位置 / 尺寸行，行序对齐属性窗；
        // 位置与尺寸按首个图元回显，改动以增量套到其余图元，不会把选中项叠在一起。
        auto* secondGeometryShape = ShapeFactory::Create(ShapeType::RECTANGLE);
        secondGeometryShape->setPos(QPointF(420.0, 260.0));
        secondGeometryShape->SetContentSize(QSizeF(100.0, 80.0));
        dockScene->AddItemsWithUndo({secondGeometryShape}, QStringLiteral("Add second geometry shape"));
        dockScene->clearSelection();
        selectedShape->setSelected(true);
        secondGeometryShape->setSelected(true);
        QApplication::processEvents();


        const QPointF firstPositionBefore = selectedShape->pos();
        const QPointF secondPositionBefore = secondGeometryShape->pos();
        if (positionXSpin) {
            positionXSpin->setValue(positionXSpin->value() + 30.0);
            QApplication::processEvents();
        }
        ctx.Check(qAbs(selectedShape->pos().x() - firstPositionBefore.x() - 30.0) < 0.01 &&
                      qAbs(secondGeometryShape->pos().x() - secondPositionBefore.x() - 30.0) < 0.01,
                  QStringLiteral("The multi-select position row moves both items by the delta"));
        dockScene->UndoStack()->undo();
        QApplication::processEvents();
        ctx.Check(qAbs(selectedShape->pos().x() - firstPositionBefore.x()) < 0.01 &&
                      qAbs(secondGeometryShape->pos().x() - secondPositionBefore.x()) < 0.01,
                  QStringLiteral("Undo restores both items"));

        // §3.4 中心点：多选时把成员绝对对齐到同一中心，整次编辑只占一条撤销记录。
        QDoubleSpinBox* centerXSpin = dockPanel->findChild<QDoubleSpinBox*>(QStringLiteral("ItemCenterXSpin"));
        const QPointF firstCenterBefore = selectedShape->CenterScenePoint();
        const QPointF secondCenterBefore = secondGeometryShape->CenterScenePoint();
        if (centerXSpin) {
            // 中心点写回是绝对值：改一次即把所有选中项对齐到同一中心（含 Y）。
            centerXSpin->setValue(500.0);
            QApplication::processEvents();
        }
        const QPointF firstCenterAfter = selectedShape->CenterScenePoint();
        const QPointF secondCenterAfter = secondGeometryShape->CenterScenePoint();
        ctx.Check(qAbs(firstCenterAfter.x() - 500.0) < 0.01 && qAbs(secondCenterAfter.x() - 500.0) < 0.01 &&
                      qAbs(firstCenterAfter.y() - secondCenterAfter.y()) < 0.01,
                  QStringLiteral("The multi-select centre row aligns both items to one centre"),
                  QStringLiteral("%1,%2/%3,%4")
                      .arg(firstCenterAfter.x())
                      .arg(firstCenterAfter.y())
                      .arg(secondCenterAfter.x())
                      .arg(secondCenterAfter.y()));
        dockScene->UndoStack()->undo();
        QApplication::processEvents();
        ctx.Check(qAbs(selectedShape->CenterScenePoint().x() - firstCenterBefore.x()) < 0.01 &&
                      qAbs(selectedShape->CenterScenePoint().y() - firstCenterBefore.y()) < 0.01 &&
                      qAbs(secondGeometryShape->CenterScenePoint().x() - secondCenterBefore.x()) < 0.01 &&
                      qAbs(secondGeometryShape->CenterScenePoint().y() - secondCenterBefore.y()) < 0.01,
                  QStringLiteral("One undo record restores both items after the centre alignment"));

        const QSizeF firstSizeBefore = selectedShape->ContentSize();
        const QSizeF secondSizeBefore = secondGeometryShape->ContentSize();
        if (sizeWidthSpin) {
            sizeWidthSpin->setValue(sizeWidthSpin->value() + 20.0);
            QApplication::processEvents();
        }
        ctx.Check(qAbs(selectedShape->ContentSize().width() - firstSizeBefore.width() - 20.0) < 0.01 &&
                      qAbs(secondGeometryShape->ContentSize().width() - secondSizeBefore.width() - 20.0) < 0.01,
                  QStringLiteral("The multi-select size row widens both items by the delta"));
        dockScene->UndoStack()->undo();
        QApplication::processEvents();
        ctx.Check(qAbs(selectedShape->ContentSize().width() - firstSizeBefore.width()) < 0.01 &&
                      qAbs(secondGeometryShape->ContentSize().width() - secondSizeBefore.width()) < 0.01,
                  QStringLiteral("Undo restores both items after the size change"));

        const qreal firstRotationBefore = selectedShape->RotationAngle();
        const qreal secondRotationBefore = secondGeometryShape->RotationAngle();
        if (rotationSpin) {
            rotationSpin->setValue(25.0);
            QApplication::processEvents();
        }
        ctx.Check(qAbs(selectedShape->RotationAngle() - 25.0) < 0.01 &&
                      qAbs(secondGeometryShape->RotationAngle() - 25.0) < 0.01,
                  QStringLiteral("The multi-select rotate row applies the same angle to both items"));
        dockScene->UndoStack()->undo();
        QApplication::processEvents();
        ctx.Check(qAbs(selectedShape->RotationAngle() - firstRotationBefore) < 0.01 &&
                      qAbs(secondGeometryShape->RotationAngle() - secondRotationBefore) < 0.01,
                  QStringLiteral("Undo restores both items after the rotation"));
        dockScene->clearSelection();
        QApplication::processEvents();

        QSpinBox* opacitySpin = nullptr;
        for (QSpinBox* spin : dockPanel->findChildren<QSpinBox*>(QStringLiteral("ItemValueSpin"))) {
            if (spin->maximum() == 100) {
                opacitySpin = spin;
            }
        }
        const QList<QToolButton*> borderButtons =
            dockPanel->findChildren<QToolButton*>(QStringLiteral("ItemBorderStyleButton"));
        const int dashedBorderButtonIndex = ItemStyleVisuals::BorderStyles().indexOf(Qt::DashLine);
        const QList<QToolButton*> fillButtons =
            dockPanel->findChildren<QToolButton*>(QStringLiteral("ItemFillStyleButton"));
        const QList<QToolButton*> morphButtons =
            dockPanel->findChildren<QToolButton*>(QStringLiteral("ItemMorphButton"));
        // 多边形也要有填充 / 描线属性：选中后五行可见，按钮改动真正落到图层并可撤销。
        PolygonItem::Layer polygonLayer;
        polygonLayer.path.addRect(0.0, 0.0, 140.0, 90.0);
        polygonLayer.fill = QColor(QStringLiteral("#3B82F6"));
        polygonLayer.stroke = QColor(QStringLiteral("#1E293B"));
        polygonLayer.strokeWidth = 4.0;
        polygonLayer.role = PolygonItem::LayerRole::FILLED_AREA;
        auto* polygon = new PolygonItem({polygonLayer});
        polygon->setPos(QPointF(240.0, 240.0));
        dockScene->AddItemsWithUndo({polygon}, QStringLiteral("Add polygon"));
        dockScene->clearSelection();
        polygon->setSelected(true);
        QApplication::processEvents();

        QWidget* fillColorRow = dockPanel->findChild<QWidget*>(QStringLiteral("ItemFillColorRow"));
        QWidget* borderColorRow = dockPanel->findChild<QWidget*>(QStringLiteral("ItemBorderColorRow"));
        QWidget* borderWidthRow = dockPanel->findChild<QWidget*>(QStringLiteral("ItemBorderWidthRow"));

        const FillStyle polygonFillBefore = polygon->fillStyle();
        if (fillButtons.size() > 2) {
            fillButtons.at(2)->click();
            QApplication::processEvents();
        }
        ctx.Check(polygon->fillStyle() == FillStyle::HACHURE,
                  QStringLiteral("The card fill style applies to the polygon"),
                  QString::number(static_cast<int>(polygon->fillStyle())));
        dockScene->UndoStack()->undo();
        QApplication::processEvents();
        ctx.Check(polygon->fillStyle() == polygonFillBefore, QStringLiteral("Undo restores the polygon fill style"));

        const QList<QToolButton*> fillSwatches =
            fillColorRow ? fillColorRow->findChildren<QToolButton*>(QStringLiteral("ItemColorSwatch"))
                         : QList<QToolButton*>();
        const QColor polygonFillBeforeColor = polygon->FillColor();
        if (fillSwatches.size() > 1) {
            fillSwatches.at(1)->click();
            QApplication::processEvents();
        }
        ctx.Check(polygon->FillColor() == QColor(QStringLiteral("#EF4444")),
                  QStringLiteral("The card fill color applies to the polygon"), polygon->FillColor().name());
        dockScene->UndoStack()->undo();
        QApplication::processEvents();
        ctx.Check(polygon->FillColor() == polygonFillBeforeColor,
                  QStringLiteral("Undo restores the polygon fill color"), polygon->FillColor().name());

        const Qt::PenStyle polygonPenBefore = polygon->StrokeStyle();
        if (dashedBorderButtonIndex >= 0 && borderButtons.size() > dashedBorderButtonIndex) {
            borderButtons.at(dashedBorderButtonIndex)->click();
            QApplication::processEvents();
        }
        ctx.Check(polygon->StrokeStyle() != polygonPenBefore,
                  QStringLiteral("The card stroke style applies to the polygon"));
        dockScene->UndoStack()->undo();
        QApplication::processEvents();
        ctx.Check(polygon->StrokeStyle() == polygonPenBefore, QStringLiteral("Undo restores the polygon stroke style"));

        const QColor polygonStrokeBefore = polygon->StrokeColor();
        const QList<QToolButton*> polygonStrokeSwatches =
            borderColorRow ? borderColorRow->findChildren<QToolButton*>(QStringLiteral("ItemColorSwatch"))
                           : QList<QToolButton*>();
        if (polygonStrokeSwatches.size() > 1) {
            polygonStrokeSwatches.at(1)->click();
            QApplication::processEvents();
        }
        ctx.Check(polygon->StrokeColor() == QColor(QStringLiteral("#EF4444")),
                  QStringLiteral("The card stroke color applies to the polygon"), polygon->StrokeColor().name());
        dockScene->UndoStack()->undo();
        QApplication::processEvents();
        ctx.Check(polygon->StrokeColor() == polygonStrokeBefore,
                  QStringLiteral("Undo restores the polygon stroke color"), polygon->StrokeColor().name());

        const qreal polygonWidthBefore = polygon->StrokeWidth();
        QSpinBox* polygonWidthSpin =
            borderWidthRow ? borderWidthRow->findChild<QSpinBox*>(QStringLiteral("ItemBorderWidthSpin")) : nullptr;
        if (polygonWidthSpin) {
            polygonWidthSpin->setValue(9);
            QApplication::processEvents();
        }
        ctx.Check(qAbs(polygon->StrokeWidth() - 9.0) < 0.01,
                  QStringLiteral("The card stroke width applies to the polygon"),
                  QString::number(polygon->StrokeWidth()));
        dockScene->UndoStack()->undo();
        QApplication::processEvents();
        ctx.Check(qAbs(polygon->StrokeWidth() - polygonWidthBefore) < 0.01,
                  QStringLiteral("Undo restores the polygon stroke width"), QString::number(polygon->StrokeWidth()));

        // 图形与多边形混合选中时，一次填充色修改只占一条撤销记录。
        dockScene->clearSelection();
        selectedShape->setSelected(true);
        polygon->setSelected(true);
        QApplication::processEvents();
        const QColor mixedShapeFillBefore = selectedShape->FillColor();
        const QColor mixedPolygonFillBefore = polygon->FillColor();
        const int mixedUndoBefore = dockScene->UndoStack()->index();
        if (fillSwatches.size() > 2) {
            fillSwatches.at(2)->click();
            QApplication::processEvents();
        }
        const int mixedUndoAfter = dockScene->UndoStack()->index();
        ctx.Check(selectedShape->FillColor() != mixedShapeFillBefore &&
                      polygon->FillColor() != mixedPolygonFillBefore && mixedUndoAfter == mixedUndoBefore + 1,
                  QStringLiteral("Mixing a shape and a polygon with a fill color lands one undo record"),
                  QStringLiteral("undo=%1->%2 shape=%3->%4 polygon=%5->%6 selected=%7")
                      .arg(mixedUndoBefore)
                      .arg(mixedUndoAfter)
                      .arg(mixedShapeFillBefore.name())
                      .arg(selectedShape->FillColor().name())
                      .arg(mixedPolygonFillBefore.name())
                      .arg(polygon->FillColor().name())
                      .arg(dockScene->SelectedCanvasItems().size()));
        dockScene->UndoStack()->undo();
        QApplication::processEvents();
        ctx.Check(selectedShape->FillColor() == mixedShapeFillBefore && polygon->FillColor() == mixedPolygonFillBefore,
                  QStringLiteral("Undo restores both the shape and the polygon color"));

        // 文字 / 图片内容行与卡片操作按钮：只对相应类型显示，并且写入能撤销。
        auto* cardText = new TextItem();
        cardText->SetTextFormat(QStringLiteral("Card text"), QFont(QStringLiteral("Arial"), 12),
                                QColor(QStringLiteral("#1E293B")));
        cardText->setPos(QPointF(420.0, 430.0));
        dockScene->AddItemsWithUndo({cardText}, QStringLiteral("Add card text"));
        dockScene->clearSelection();
        cardText->setSelected(true);
        QApplication::processEvents();

        QToolButton* smoothButton = propertiesDock->findChild<QToolButton*>(QStringLiteral("ItemSmoothButton"));
        ctx.Check(smoothButton && !smoothButton->isVisible(),
                  QStringLiteral("The simplify-curve button hides while text is selected"));

        // 透明度不仅作用于图形和曲线，文字等所有图元都走同一属性。
        if (opacitySpin) {
            opacitySpin->setValue(40);
            QApplication::processEvents();
        }
        ctx.Check(qAbs(cardText->ItemOpacity() - 0.4) < 0.01,
                  QStringLiteral("The card opacity applies to the text item"),
                  QString::number(cardText->ItemOpacity()));
        dockScene->UndoStack()->undo();
        QApplication::processEvents();
        ctx.Check(qAbs(cardText->ItemOpacity() - 1.0) < 0.01, QStringLiteral("Undo restores the original opacity"),
                  QString::number(cardText->ItemOpacity()));

        auto* textEdit = propertiesDock->findChild<QLineEdit*>(QStringLiteral("ItemTextContentEdit"));
        if (textEdit) {
            textEdit->setText(QStringLiteral("Changed text"));
            QMetaObject::invokeMethod(textEdit, "editingFinished", Qt::DirectConnection);
            QApplication::processEvents();
        }
        ctx.Check(cardText->Text() == QStringLiteral("Changed text"),
                  QStringLiteral("The card body edits the text directly"), cardText->Text());
        dockScene->UndoStack()->undo();
        QApplication::processEvents();
        ctx.Check(cardText->Text() == QStringLiteral("Card text"), QStringLiteral("Undo restores the original text"),
                  cardText->Text());

        auto* fontSizeSpin = propertiesDock->findChild<QSpinBox*>(QStringLiteral("ItemTextFontSizeSpin"));
        if (fontSizeSpin) {
            fontSizeSpin->setValue(20);
            QApplication::processEvents();
        }
        ctx.Check(cardText->TextFont().pointSize() == 20,
                  QStringLiteral("The card font size edits the text font directly"),
                  QString::number(cardText->TextFont().pointSize()));
        dockScene->UndoStack()->undo();
        QApplication::processEvents();
        ctx.Check(cardText->TextFont().pointSize() == 12, QStringLiteral("Undo restores the original font"),
                  QString::number(cardText->TextFont().pointSize()));

        const QList<QToolButton*> textSwatches =
            propertiesDock->findChildren<QToolButton*>(QStringLiteral("ItemTextColorSwatch"));
        if (textSwatches.size() > 1) {
            textSwatches.at(1)->click();
            QApplication::processEvents();
        }
        ctx.Check(cardText->TextColor() == QColor(QStringLiteral("#EF4444")),
                  QStringLiteral("The card text color edits the text directly"), cardText->TextColor().name());
        dockScene->UndoStack()->undo();
        QApplication::processEvents();
        ctx.Check(cardText->TextColor() == QColor(QStringLiteral("#1E293B")),
                  QStringLiteral("Undo restores the original color"), cardText->TextColor().name());

        auto* cardImage = ShapeFactory::Create(ShapeType::RECTANGLE);
        QPixmap imagePixmap(32, 24);
        imagePixmap.fill(QColor(QStringLiteral("#2563EB")));
        cardImage->SetFillImage(imagePixmap, ImageFill::Mode::STRETCH);
        cardImage->SetContentSize(QSizeF(32, 24));
        cardImage->setPos(QPointF(620.0, 430.0));
        dockScene->AddItemsWithUndo({cardImage}, QStringLiteral("Add card image"));
        dockScene->clearSelection();
        cardImage->setSelected(true);
        QApplication::processEvents();
        QComboBox* fillImageModeCombo = propertiesDock->findChild<QComboBox*>(QStringLiteral("ItemFillImageMode"));
        if (fillImageModeCombo) {
            const int tileIndex = fillImageModeCombo->findData(static_cast<int>(ImageFill::Mode::TILE));
            if (tileIndex >= 0) {
                fillImageModeCombo->setCurrentIndex(tileIndex);
                QApplication::processEvents();
            }
            ctx.Check(cardImage->PropertyValue(ItemProperty::FILL_IMAGE_MODE).toInt() ==
                          static_cast<int>(ImageFill::Mode::TILE),
                      QStringLiteral("The card switches the background image placement"),
                      QString::number(static_cast<int>(cardImage->FillImageMode())));
            dockScene->UndoStack()->undo();
            QApplication::processEvents();
            ctx.Check(cardImage->FillImageMode() == ImageFill::Mode::STRETCH,
                      QStringLiteral("Undo restores the stretch placement"),
                      QString::number(static_cast<int>(cardImage->FillImageMode())));
        }

        // 线条类图元不参与合并：选中直线时合并图元入口隐藏。
        auto* cardLine = new StraightLineItem();
        cardLine->SetEndpoints(QPointF(620.0, 470.0), QPointF(710.0, 480.0), QColor(QStringLiteral("#334155")), 3.0);
        dockScene->AddItemsWithUndo({cardLine}, QStringLiteral("Add card line"));
        dockScene->clearSelection();
        cardLine->setSelected(true);
        QApplication::processEvents();
        ctx.Check(!morphButtons.isEmpty() && !morphButtons.first()->isVisible(),
                  QStringLiteral("The merge entry hides while a line is selected"));

        // 只选曲线时显示简化曲线按钮，点击后平滑结果进入撤销栈。
        auto* smoothStroke = new CurveItem();
        QVector<QPointF> jitterPoints;
        for (int i = 0; i <= 8; ++i) {
            jitterPoints.append(QPointF(520.0 + i * 6.0, 470.0 + (i % 2) * 3.0));
        }
        smoothStroke->SetStrokePoints(jitterPoints, QColor(QStringLiteral("#334155")), 5.0);
        dockScene->AddItemsWithUndo({smoothStroke}, QStringLiteral("Add smooth stroke"));
        dockScene->clearSelection();
        QApplication::processEvents();
        QWidget* fillStyleRowWhenEmpty = propertiesDock->findChild<QWidget*>(QStringLiteral("ItemFillStyleRow"));
        QWidget* borderWidthRowWhenEmpty = propertiesDock->findChild<QWidget*>(QStringLiteral("ItemBorderWidthRow"));
        ctx.Check(fillStyleRowWhenEmpty && fillStyleRowWhenEmpty->isHidden() && borderWidthRowWhenEmpty &&
                      borderWidthRowWhenEmpty->isHidden(),
                  QStringLiteral("Item edit options hide when nothing is selected"));
        smoothStroke->setSelected(true);
        QApplication::processEvents();
        auto* smoothingSpin = propertiesDock->window()->findChild<QSpinBox*>(QStringLiteral("BrushSmoothingSpin"));
        if (smoothingSpin) {
            smoothingSpin->setValue(10.0);
            QApplication::processEvents();
        }
        ctx.Check(smoothButton && smoothButton->isVisible(),
                  QStringLiteral("The simplify-curve button shows while a curve is selected"));
        const int undoIndexBeforeSmooth = dockScene->UndoStack()->index();
        if (smoothButton) {
            smoothButton->click();
            QApplication::processEvents();
        }
        ctx.Check(dockScene->UndoStack()->index() > undoIndexBeforeSmooth,
                  QStringLiteral("The card simplify-curve button really simplifies and can be undone"),
                  QStringLiteral("index=%1->%2").arg(undoIndexBeforeSmooth).arg(dockScene->UndoStack()->index()));

        // 容器文字：编辑面板出现所属图形行，点解绑按钮清空归属且可撤销。
        auto* containerShape = ShapeFactory::Create(ShapeType::RECTANGLE);
        containerShape->setPos(QPointF(760.0, 300.0));
        containerShape->SetContentSize(QSizeF(180.0, 110.0));
        auto* containerText = new TextItem();
        containerText->SetTextFormat(QStringLiteral("Container label"), containerText->TextFont(),
                                     QColor(QStringLiteral("#1E293B")));
        containerText->SetContainerUid(containerShape->Uid());
        dockScene->AddItemsWithUndo({containerShape, containerText}, QStringLiteral("Add container text case"));
        dockScene->clearSelection();
        containerText->setSelected(true);
        QApplication::processEvents();
        QToolButton* containerUnbind = propertiesDock->findChild<QToolButton*>(QStringLiteral("ItemContainerUnbind"));
        ctx.Check(containerUnbind && containerUnbind->isVisible(),
                  QStringLiteral("The unbind button shows while container text is selected"));
        const QString containerUidBeforeUnbind = containerText->ContainerUid();
        if (containerUnbind) {
            containerUnbind->click();
            QApplication::processEvents();
        }
        ctx.Check(containerText->ContainerUid().isEmpty(), QStringLiteral("Clicking unbind detaches the text"),
                  QStringLiteral("uid=%1").arg(containerText->ContainerUid()));
        dockScene->UndoStack()->undo();
        QApplication::processEvents();
        ctx.Check(containerText->ContainerUid() == containerUidBeforeUnbind,
                  QStringLiteral("Undo restores the container text ownership"));

        // 位置预设：选“上边”把文字贴到容器上缘外 4px，撤销回容器中心排版。
        QComboBox* placementCombo = propertiesDock->findChild<QComboBox*>(QStringLiteral("ItemContainerPlacement"));
        ctx.Check(placementCombo && placementCombo->isVisible(),
                  QStringLiteral("The placement combo shows while container text is selected"));
        const QPointF centeredPos = containerText->pos();
        if (placementCombo) {
            // 第 1 项是“上边”（0 为占位）；activated 只由用户触发，测试里手动补发。
            placementCombo->setCurrentIndex(1);
            emit placementCombo->activated(1);
            QApplication::processEvents();
        }
        const QRectF containerRect2 = containerShape->mapRectToScene(containerShape->ContentRect());
        const qreal textBottom = containerText->mapRectToScene(containerText->ContentRect()).bottom();
        ctx.Check(qAbs(textBottom - (containerRect2.top() - 4.0)) < 1.0,
                  QStringLiteral("Choosing Top pins the text above the container with the 4px gap"),
                  QStringLiteral("bottom=%1 top=%2").arg(textBottom).arg(containerRect2.top()));
        const int indexAfterPlace = dockScene->UndoStack()->index();
        dockScene->UndoStack()->undo();
        QApplication::processEvents();
        ctx.Check(dockScene->UndoStack()->index() == indexAfterPlace - 1 &&
                      qAbs(containerText->pos().x() - centeredPos.x()) < 0.5 &&
                      qAbs(containerText->pos().y() - centeredPos.y()) < 0.5,
                  QStringLiteral("Placing the text is one undo entry back to centre"),
                  QStringLiteral("index=%1->%2").arg(indexAfterPlace).arg(dockScene->UndoStack()->index()));
    }
    qunsetenv("STORYBOARD_CONFIG");
}
