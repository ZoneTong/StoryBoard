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
#include "ui/widgets/StyleController.h"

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

namespace {

QString MWText(const char* source)
{
    return QCoreApplication::translate("MainWindow", source);
}

} // namespace


void selftest::RunMainWindowShapeMenuTests(Context& ctx)
{
    const QList<ShapeType> shapeTypes = AllShapeTypes();

    const QString shapeCanvasPath = QDir(ctx.workDirectory).filePath(QStringLiteral("shapes.sbcanvas"));
    {
        QFile shapeCanvasFile(shapeCanvasPath);
        ctx.Check(shapeCanvasFile.open(QIODevice::WriteOnly), QStringLiteral("create the shape menu test canvas"));
        shapeCanvasFile.write(QJsonDocument(ctx.shapeRoot).toJson(QJsonDocument::Indented));
    }

    {
        MainWindow shapeWindow;
        shapeWindow.resize(1082, 800);
        shapeWindow.show();
        QApplication::processEvents();

        QMenu* shapeMenu = shapeWindow.findChild<QMenu*>(QStringLiteral("ShapeMenu"));
        int builtInShapeActions = 0;
        if (shapeMenu) {
            for (QAction* action : shapeMenu->actions()) {
                if (action->objectName().startsWith(QStringLiteral("ShapeAction_"))) {
                    ++builtInShapeActions;
                }
            }
        }
        // 直角矩形与直角三角形预置项已从菜单撤掉：圆角矩形紧跟三角形，直线箭头紧随「直线」。
        QAction* lineAction = shapeWindow.findChild<QAction*>(QStringLiteral("ShapeAction_line"));
        QAction* roundedPreset = shapeWindow.findChild<QAction*>(QStringLiteral("ShapePreset_roundedRect"));
        QAction* lineArrowPreset = shapeWindow.findChild<QAction*>(QStringLiteral("ShapePreset_lineArrow"));
        QAction* triangleAction = shapeWindow.findChild<QAction*>(QStringLiteral("ShapeAction_triangle"));
        bool presetOrderOk = shapeMenu && roundedPreset && lineAction && lineArrowPreset && triangleAction;
        if (presetOrderOk) {
            const QList<QAction*> menuActions = shapeMenu->actions();
            const int triangleIndex = menuActions.indexOf(triangleAction);
            presetOrderOk = triangleIndex >= 0 && menuActions.indexOf(roundedPreset) == triangleIndex + 1 &&
                            menuActions.indexOf(lineArrowPreset) == menuActions.indexOf(lineAction) + 1;
        }
        ctx.Check(presetOrderOk,
                  QStringLiteral("The rounded rectangle follows the triangle and the straight arrow follows the line"));

        QMenu* customShapeMenu = shapeWindow.findChild<QMenu*>(QStringLiteral("CustomShapeMenu"));
        QAction* customTrigger = shapeWindow.findChild<QAction*>(QStringLiteral("CustomShapePanelTrigger"));
        // 自定义图形不再是二级子菜单：入口直接平铺在「常见图形」末尾。
        // 内建图形动作 = 15 种进菜单的有面积图形 + 曲线族四入口（直线 / 弧线 / 角度线 / 正弦）。
        ctx.Check(
            shapeMenu && builtInShapeActions == shapeTypes.size() + 4 && customShapeMenu && customTrigger &&
                shapeMenu->actions().contains(customTrigger) &&
                !shapeMenu->actions().contains(customShapeMenu->menuAction()),
            QStringLiteral("The shape menu holds every shape and the custom shape entry sits beside the common ones"),
            QStringLiteral("actions=%1 builtIn=%2 custom=%3")
                .arg(shapeMenu ? shapeMenu->actions().size() : 0)
                .arg(builtInShapeActions)
                .arg(customTrigger ? 1 : 0));
        // 工具栏在原「图形」入口处把常见图形与预置项直接平铺成一排，复用菜单里的同一批动作。
        // 预置项：圆角矩形、直线箭头、左花括号（直角矩形、45° 三角与右括号已从菜单移除）。
        // 菱形已是独立图形，预置项由 7 枚减为 3 枚。
        const int toolbarExpected = builtInShapeActions + 3;
        QToolButton* shapeButton = shapeWindow.findChild<QToolButton*>(QStringLiteral("ShapeButton"));
        QList<QToolButton*> toolbarShapeButtons =
            shapeWindow.findChildren<QToolButton*>(QStringLiteral("ToolBarShapeButton"));
        bool shapeButtonsShareMenu = toolbarShapeButtons.size() == toolbarExpected && shapeMenu;
        for (QToolButton* button : std::as_const(toolbarShapeButtons)) {
            const QString actionName = button->property("shapeActionName").toString();
            QAction* boundAction = actionName.isEmpty() ? nullptr : shapeWindow.findChild<QAction*>(actionName);
            if (!boundAction || !shapeMenu || !shapeMenu->actions().contains(boundAction)) {
                shapeButtonsShareMenu = false;
                break;
            }
        }
        ctx.Check(shapeButtonsShareMenu && !shapeButton,
                  QStringLiteral("The main toolbar lays out common shapes and presets as one row of buttons"),
                  QStringLiteral("buttons=%1 expected=%2").arg(toolbarShapeButtons.size()).arg(toolbarExpected));

        QToolButton* customShapeButton =
            shapeWindow.findChild<QToolButton*>(QStringLiteral("ToolBarCustomShapeButton"));
        ctx.Check(customShapeButton && customShapeButton->menu() == customShapeMenu && customShapeButton->isVisible(),
                  QStringLiteral("A custom shape drop-down follows the common shapes"),
                  QStringLiteral("button=%1 menu=%2 visible=%3")
                      .arg(customShapeButton ? 1 : 0)
                      .arg(customShapeButton && customShapeButton->menu() == customShapeMenu ? 1 : 0)
                      .arg(customShapeButton && customShapeButton->isVisible() ? 1 : 0));

        QAction* gridAction = shapeWindow.findChild<QAction*>(QStringLiteral("GridToggleAction"));
        CanvasScene* gridScene = shapeWindow.Scene();
        ctx.Check(gridAction && gridAction->isCheckable() && gridScene &&
                      gridAction->isChecked() == gridScene->ShowGrid(),
                  QStringLiteral("The view menu offers the helper grid toggle"),
                  QStringLiteral("checked=%1 scene=%2")
                      .arg(gridAction && gridAction->isChecked() ? 1 : 0)
                      .arg(gridScene && gridScene->ShowGrid() ? 1 : 0));
        if (gridAction) {
            // 菜单项文案必须是中文，不能因为上下文/译文缺失而露出英文。
            ctx.Check(gridAction->text() == MWText("Helper grid"),
                      QStringLiteral("The helper grid entry shows Chinese"), gridAction->text());
        }
        if (gridAction && gridScene) {
            const bool gridBefore = gridScene->ShowGrid();
            gridAction->setChecked(!gridBefore);
            ctx.Check(gridScene->ShowGrid() == !gridBefore,
                      QStringLiteral("The helper grid toggle takes effect at once"),
                      QStringLiteral("scene=%1").arg(gridScene->ShowGrid() ? 1 : 0));
            gridAction->setChecked(gridBefore);
        }

        QAction* shortcutsAction = nullptr;
        for (QAction* action : shapeWindow.findChildren<QAction*>()) {
            if (action->text() == MWText("Keyboard shortcuts…")) {
                shortcutsAction = action;
            }
        }
        ctx.Check(shortcutsAction != nullptr, QStringLiteral("The help menu offers the keyboard shortcut overview"));

        QToolButton* fillButton = shapeWindow.findChild<QToolButton*>(QStringLiteral("FillButton"));
        QStringList fillActionTexts;
        if (fillButton && fillButton->menu()) {
            for (QAction* action : fillButton->menu()->actions()) {
                if (!action->isSeparator()) {
                    fillActionTexts.append(action->text());
                }
            }
        }

        QDoubleSpinBox* toolbarSmoothing = shapeWindow.findChild<QDoubleSpinBox*>(QStringLiteral("BrushSmoothingSpin"));
        CanvasView* canvasView = shapeWindow.findChild<CanvasView*>();
        if (toolbarSmoothing) {
            toolbarSmoothing->setValue(0.0);
            ctx.Check(canvasView && canvasView->StrokeSmoothing() == 0,
                      QStringLiteral("The toolbar tolerance takes effect at once"),
                      QStringLiteral("view=%1").arg(canvasView ? canvasView->StrokeSmoothing() : -1));
            toolbarSmoothing->setValue(2.0);
        }
        QToolButton* smoothButton = shapeWindow.findChild<QToolButton*>(QStringLiteral("SmoothStrokeButton"));
        ctx.Check(!smoothButton, QStringLiteral("The toolbar offers no manual smoothing button"),
                  QStringLiteral("button=%1").arg(smoothButton ? 1 : 0));
        QAction* smoothAction = nullptr;
        for (QAction* action : shapeWindow.findChildren<QAction*>()) {
            if (action->text() == MWText("Simplify curve")) {
                smoothAction = action;
            }
        }
        ctx.Check(smoothAction && smoothAction->shortcut() == QKeySequence(QStringLiteral("Ctrl+Shift+B")),
                  QStringLiteral("The menu offers the simplify-curve entry and shortcut"));
        QToolButton* iconStrokeColorButton = shapeWindow.findChild<QToolButton*>(QStringLiteral("StrokeColorButton"));

        // 画笔颜色按钮与画笔宽度按钮已从工具栏移除；描线宽度改为描线颜色按钮后的 SpinBox。
        QToolButton* removedBrushColorButton = shapeWindow.findChild<QToolButton*>(QStringLiteral("ColorButton"));
        QAction* removedBrushColorAction = shapeWindow.findChild<QAction*>(QStringLiteral("BrushColorAction"));
        QSpinBox* strokeWidthSpin = shapeWindow.findChild<QSpinBox*>(QStringLiteral("StrokeWidthSpin"));
        ctx.Check(!removedBrushColorButton && !removedBrushColorAction && strokeWidthSpin && iconStrokeColorButton &&
                      strokeWidthSpin->singleStep() == 1,
                  QStringLiteral("The toolbar drops the brush color button and keeps the stroke width spin box"),
                  QStringLiteral("color=%1 action=%2 step=%3")
                      .arg(removedBrushColorButton ? 1 : 0)
                      .arg(removedBrushColorAction ? 1 : 0)
                      .arg(strokeWidthSpin ? strokeWidthSpin->singleStep() : 0));

        // 需求 1：菜单里的“描线宽度”改为普通菜单项，触发后把焦点放到工具栏宽度输入框末尾。
        QAction* widthFocusAction = shapeWindow.findChild<QAction*>(QStringLiteral("StrokeWidthFocusAction"));
        if (widthFocusAction && strokeWidthSpin) {
            shapeWindow.activateWindow();
            QApplication::processEvents();
            widthFocusAction->trigger();
            QApplication::processEvents();
        }

        // 一级「画笔」菜单已删除，样式菜单与画笔样式子菜单也不再存在。
        bool styleMenuGone = shapeWindow.findChild<QMenu*>(QStringLiteral("StyleMenu")) == nullptr &&
                             shapeWindow.findChild<QMenu*>(QStringLiteral("BrushStyleMenu")) == nullptr;
        ctx.Check(styleMenuGone, QStringLiteral("The style menu and its brush style submenu are gone"));

        QMenu* fillStyleMenu = shapeWindow.findChild<QMenu*>(QStringLiteral("FillStyleMenu"));
        QList<QAction*> fillActions;
        if (fillStyleMenu) {
            fillActions = fillStyleMenu->actions();
        }
        bool fillHasColor = false;
        int fillMenuItemCount = 0;
        for (QAction* action : fillActions) {
            if (action->isSeparator()) {
                continue;
            }
            ++fillMenuItemCount;
            if (action->objectName() == QStringLiteral("FillColorAction")) {
                fillHasColor = true;
            }
        }
        ctx.Check(fillStyleMenu && fillMenuItemCount == 9 && !fillHasColor,
                  QStringLiteral("The fill style submenu keeps exactly 9 fill styles"),
                  QStringLiteral("actions=%1").arg(fillMenuItemCount));

        QMenu* insertMenu = nullptr;
        for (QAction* action : shapeWindow.menuBar()->actions()) {
            QMenu* menu = action ? action->menu() : nullptr;
            if (menu && menu->objectName() == QStringLiteral("InsertMenu")) {
                insertMenu = menu;
            }
        }
        QList<QAction*> insertActions;
        if (insertMenu) {
            insertActions = insertMenu->actions();
        }
        {
            // 需求：插入图片只归插入菜单，菜单栏里不再重复。
            QStringList insertEntries;
            for (QAction* action : insertActions) {
                if (action && !action->isSeparator()) {
                    insertEntries.append(action->text());
                }
            }
            ctx.Check(insertEntries.contains(MWText("Insert images…")),
                      QStringLiteral("The insert menu offers insert images"),
                      insertEntries.join(QStringLiteral(" / ")));
            // 需求：原画布菜单的背景项已并入插入菜单。
            ctx.Check(insertEntries.contains(MWText("Replace canvas background image…")) &&
                          insertEntries.contains(MWText("Set background color…")) &&
                          insertEntries.contains(MWText("Clear canvas background")) &&
                          insertEntries.contains(MWText("Background fill mode")),
                      QStringLiteral("The insert menu holds the former canvas menu background entries"),
                      insertEntries.join(QStringLiteral(" / ")));
        }
        int fillStyleMenuIndex = insertActions.indexOf(fillStyleMenu ? fillStyleMenu->menuAction() : nullptr);
        int shapeMenuIndex = insertActions.indexOf(shapeMenu ? shapeMenu->menuAction() : nullptr);
        ctx.Check(fillStyleMenuIndex >= 0 && shapeMenuIndex >= 0,
                  QStringLiteral("The insert menu holds the common shapes and fill style submenus"),
                  QStringLiteral("shape=%1 fillStyle=%2").arg(shapeMenuIndex).arg(fillStyleMenuIndex));

        // 函数入口：插入菜单里排在填充样式之前，主工具栏上排在填充按钮之前，并带 Ctrl+F。
        QAction* functionAct = shapeWindow.findChild<QAction*>(QStringLiteral("InsertFunctionPlotAction"));
        const int functionIndex = insertActions.indexOf(functionAct);
        ctx.Check(functionAct && functionIndex >= 0 && functionIndex < fillStyleMenuIndex &&
                      functionAct->shortcut() == QKeySequence(QStringLiteral("Ctrl+F")),
                  QStringLiteral("The function entry sits before fill style and carries Ctrl+F"),
                  QStringLiteral("index=%1 fill=%2 key=%3")
                      .arg(functionIndex)
                      .arg(fillStyleMenuIndex)
                      .arg(functionAct ? functionAct->shortcut().toString() : QString()));
        QToolBar* mainBar = shapeWindow.findChild<QToolBar*>(QStringLiteral("MainToolBar"));
        QToolButton* functionButton = shapeWindow.findChild<QToolButton*>(QStringLiteral("ToolBarFunctionButton"));
        int functionButtonIndex = -1;
        int fillButtonIndex = -1;
        if (mainBar) {
            const QList<QAction*> barActions = mainBar->actions();
            for (int i = 0; i < barActions.size(); ++i) {
                auto* widgetAction = qobject_cast<QWidgetAction*>(barActions.at(i));
                QWidget* widget = widgetAction ? widgetAction->defaultWidget() : nullptr;
                if (widget == functionButton) {
                    functionButtonIndex = i;
                }
                if (widget == fillButton) {
                    fillButtonIndex = i;
                }
            }
        }
        ctx.Check(functionButton && functionButtonIndex >= 0 && fillButtonIndex > functionButtonIndex,
                  QStringLiteral("The toolbar puts the function button before the fill button"),
                  QStringLiteral("function=%1 fill=%2").arg(functionButtonIndex).arg(fillButtonIndex));

        QAction* outlineAction = shapeWindow.findChild<QAction*>(QStringLiteral("BorderColorAction"));
        ctx.Check(outlineAction && outlineAction->text() == MWText("Border color…"),
                  QStringLiteral("The main window offers the border color action"));

        QAction* ellipseAction =
            shapeMenu ? shapeMenu->findChild<QAction*>(QStringLiteral("ShapeAction_ellipse")) : nullptr;
        if (ellipseAction) {
            // 描线色/宽度会按上次运行记忆（需求 16 的“仅首次生效”语义），
            // 这里显式把工具栏置成默认初值，避免断言受用户配置文件影响。
            shapeWindow.SetFillStyle(FillStyle::NONE);
            shapeWindow.SetBrushColor(QColor(Qt::black), false);
            if (auto* widthControl = shapeWindow.findChild<QSpinBox*>(QStringLiteral("StrokeWidthSpin"))) {
                widthControl->setValue(1);
            }
            shapeWindow.SetBrushWidthUi(1);
            ellipseAction->trigger();
            QApplication::processEvents();

            ctx.Check(shapeWindow.Scene()->CanvasItemCount() == 1,
                      QStringLiteral("quick insert a shape onto the current board"));
            ShapeAbstractItem* inserted =
                shapeWindow.Scene()->CanvasItemCount() == 1
                    ? dynamic_cast<ShapeAbstractItem*>(shapeWindow.Scene()->CanvasItems().constFirst())
                    : nullptr;
            ctx.Check(inserted && inserted->shapeType() == ShapeType::ELLIPSE,
                      QStringLiteral("The quick-inserted item is a circle"));
            ctx.Check(inserted && inserted->isSelected() && shapeWindow.View()->mode() == ToolMode::EDIT,
                      QStringLiteral("Quick insert switches to edit mode with the shape selected"));
            ctx.Check(inserted && inserted->LayerId() == shapeWindow.Scene()->ActiveLayerId() &&
                          shapeWindow.Scene()->LayerHeightsUnique(inserted->LayerId()),
                      QStringLiteral("The quick-inserted shape joins the active layer at a unique height"));
            ctx.Check(inserted && shapeWindow.Scene()->CanvasRect().contains(inserted->SceneContentRect()),
                      QStringLiteral("The quick-inserted shape stays inside the board"),
                      inserted ? GeometryText(inserted->pos(), inserted->ContentSize()) : QString());
            // 需求 16：新图元按工具栏当前样式生成——默认无填充（填充槽透明）、
            // 描线黑色 1px。
            ctx.Check(inserted && inserted->fillStyle() == FillStyle::NONE && inserted->FillColor().alpha() == 0 &&
                          inserted->StrokeColor() == QColor(Qt::black) && qAbs(inserted->StrokeWidth() - 1.0) < 0.01,
                      QStringLiteral("The quick-inserted shape takes the toolbar defaults (no fill, black 1px border)"),
                      inserted ? QStringLiteral("fill=%1/%2 stroke=%3 width=%4 brush=%5 w=%6 fillMain=%7")
                                     .arg(static_cast<int>(inserted->fillStyle()))
                                     .arg(inserted->FillColor().name())
                                     .arg(inserted->StrokeColor().name())
                                     .arg(inserted->StrokeWidth())
                                     .arg(shapeWindow.m_brushColor.name())
                                     .arg(shapeWindow.m_brushWidth)
                                     .arg(shapeWindow.m_fillColor.name())
                               : QString());
        }

        // 空心箭头类型已撤除，「新插入箭头按工具栏默认样式」这条覆盖改由双向箭头承担。
        shapeWindow.InsertShape(ShapeType::DOUBLE_ARROW);
        QApplication::processEvents();
        ShapeAbstractItem* insertedArrow = nullptr;
        for (CanvasItem* item : shapeWindow.Scene()->CanvasItems()) {
            if (auto* shape = dynamic_cast<ShapeAbstractItem*>(item)) {
                if (shape->shapeType() == ShapeType::DOUBLE_ARROW) {
                    insertedArrow = shape;
                }
            }
        }
        ctx.Check(insertedArrow != nullptr, QStringLiteral("The quick-inserted item is an arrow"));
        // 需求 16：箭头同样按工具栏默认样式生成（无填充、黑色描线）。
        ctx.Check(insertedArrow && insertedArrow->fillStyle() == FillStyle::NONE &&
                      insertedArrow->StrokeColor() == QColor(Qt::black),
                  QStringLiteral("The new arrow takes the toolbar defaults"),
                  insertedArrow ? QStringLiteral("fill=%1/%2 stroke=%3")
                                      .arg(static_cast<int>(insertedArrow->fillStyle()))
                                      .arg(insertedArrow->FillColor().name())
                                      .arg(insertedArrow->StrokeColor().name())
                                : QString());
    }

    {
        MainWindow strokeWindow;
        strokeWindow.show();
        QApplication::processEvents();

        auto* stroke = new CurveItem();
        const QColor initialColor(QStringLiteral("#1E293B"));
        stroke->SetStrokePoints({QPointF(40, 40), QPointF(160, 120)}, initialColor, 4.0);
        strokeWindow.Scene()->AddItemsWithUndo({stroke}, QStringLiteral("Add width stroke"));
        strokeWindow.View()->SetMode(ToolMode::EDIT);
        strokeWindow.Scene()->clearSelection();
        stroke->setSelected(true);
        QApplication::processEvents();

        QSpinBox* widthSpin = strokeWindow.findChild<QSpinBox*>(QStringLiteral("StrokeWidthSpin"));
        QAction* widthFocusAction = strokeWindow.findChild<QAction*>(QStringLiteral("StrokeWidthFocusAction"));
        ctx.Check(widthSpin && widthFocusAction, QStringLiteral("Toolbar and menu both expose the stroke width entry"),
                  QStringLiteral("toolbar=%1 menu=%2").arg(widthSpin ? 1 : 0).arg(widthFocusAction ? 1 : 0));
        if (widthSpin) {
            widthSpin->setValue(2);
            QApplication::processEvents();
            ctx.Check(qAbs(stroke->StrokeWidth() - 2.0) < 0.01,
                      QStringLiteral("A 2px stroke width syncs to the selected curve"),
                      QStringLiteral("stroke=%1 toolbar=%2").arg(stroke->StrokeWidth()).arg(widthSpin->value()));

            widthSpin->setValue(7);
            QApplication::processEvents();
        }

        StyleController styleController(&strokeWindow);
        const QColor changedColor(QStringLiteral("#20C997"));
        styleController.ApplyStrokeColorToSelection(changedColor);
        ctx.Check(stroke->StrokeColor() == changedColor, QStringLiteral("The border color recolors the selected curve"),
                  stroke->StrokeColor().name());
        strokeWindow.Scene()->UndoStack()->undo();
        QApplication::processEvents();
        ctx.Check(stroke->StrokeColor() == initialColor, QStringLiteral("Undo restores the curve color"),
                  stroke->StrokeColor().name());
    }

    {
        MainWindow polygonWindow;
        polygonWindow.show();
        QApplication::processEvents();

        PolygonItem::Layer layer;
        layer.path.addRect(0.0, 0.0, 120.0, 80.0);
        layer.fill = QColor(QStringLiteral("#3B82F6"));
        layer.stroke = QColor(QStringLiteral("#1E293B"));
        layer.strokeWidth = 4.0;
        layer.role = PolygonItem::LayerRole::FILLED_AREA;
        auto* polygon = new PolygonItem({layer});
        polygonWindow.Scene()->AddItemsWithUndo({polygon}, QStringLiteral("Add toolbar polygon"));
        polygonWindow.View()->SetMode(ToolMode::EDIT);
        polygonWindow.Scene()->clearSelection();
        polygon->setSelected(true);
        QApplication::processEvents();

        QToolButton* fillButton = polygonWindow.findChild<QToolButton*>(QStringLiteral("FillButton"));
        QAction* hachureAction = nullptr;
        if (fillButton && fillButton->menu()) {
            for (QAction* action : fillButton->menu()->actions()) {
                if (action->text() == MWText("Reverse hatch fill")) {
                    hachureAction = action;
                }
            }
        }
        const FillStyle fillBefore = polygon->fillStyle();
        if (hachureAction) {
            hachureAction->trigger();
            QApplication::processEvents();
        }
        ctx.Check(polygon->fillStyle() == FillStyle::REVERSE_HACHURE,
                  QStringLiteral("The toolbar fill style applies to the polygon"),
                  QString::number(static_cast<int>(polygon->fillStyle())));
        polygonWindow.Scene()->UndoStack()->undo();
        QApplication::processEvents();
        ctx.Check(polygon->fillStyle() == fillBefore, QStringLiteral("Undo restores the polygon fill style"));

        StyleController styleController(&polygonWindow);
        const QColor changedStroke(QStringLiteral("#20C997"));
        const QColor strokeBefore = polygon->StrokeColor();
        styleController.ApplyStrokeColorToSelection(changedStroke);
        ctx.Check(polygon->StrokeColor() == changedStroke,
                  QStringLiteral("The toolbar border color applies to the polygon"), polygon->StrokeColor().name());
        polygonWindow.Scene()->UndoStack()->undo();
        QApplication::processEvents();
        ctx.Check(polygon->StrokeColor() == strokeBefore, QStringLiteral("Undo restores the polygon color"));

        QSpinBox* polygonWidthSpin = polygonWindow.findChild<QSpinBox*>(QStringLiteral("StrokeWidthSpin"));
        const qreal widthBefore = polygon->StrokeWidth();
        if (polygonWidthSpin) {
            polygonWidthSpin->setValue(9);
            QApplication::processEvents();
        }
        ctx.Check(qAbs(polygon->StrokeWidth() - 9.0) < 0.01,
                  QStringLiteral("The toolbar stroke width applies to the polygon"),
                  QString::number(polygon->StrokeWidth()));
        polygonWindow.Scene()->UndoStack()->undo();
        QApplication::processEvents();
        ctx.Check(qAbs(polygon->StrokeWidth() - widthBefore) < 0.01,
                  QStringLiteral("Undo restores the polygon stroke width"));
    }

    {
        MainWindow shapeCanvasWindow;
        ctx.Check(shapeCanvasWindow.OpenCanvasFile(shapeCanvasPath),
                  QStringLiteral("The main window opens a canvas holding shapes"));
        // 自检画布除菜单里的图形外，还额外画了一个直角矩形（退出菜单但仍是兜底类型）。
        const int canvasShapeCount = shapeTypes.size() + 1;
        ctx.Check(shapeCanvasWindow.Scene()->CanvasItemCount() == canvasShapeCount,
                  QStringLiteral("The main window loads the whole shape canvas"));
        int loadedShapeCount = 0;
        int loadedSineCurves = 0;
        for (CanvasItem* item : shapeCanvasWindow.Scene()->CanvasItems()) {
            if (dynamic_cast<ShapeAbstractItem*>(item)) {
                ++loadedShapeCount;
            } else if (dynamic_cast<CurveItem*>(item)) {
                ++loadedSineCurves;
            }
        }
        // 形状类型只剩有面积图形，直线 / 弧线 / 正弦已并入曲线族，载入后不应出现曲线图元。
        ctx.Check(loadedShapeCount == canvasShapeCount && loadedSineCurves == 0,
                  QStringLiteral("The main window recognises the shape items"),
                  QStringLiteral("shapes=%1 curves=%2").arg(loadedShapeCount).arg(loadedSineCurves));
    }

    {
        QJsonObject fractionalRoot = ctx.shapeRoot;
        QJsonObject fractionalCanvas = fractionalRoot.value(QStringLiteral("canvas")).toObject();
        fractionalCanvas.insert(QStringLiteral("width"), 800.5);
        fractionalCanvas.insert(QStringLiteral("height"), 600.25);
        fractionalRoot.insert(QStringLiteral("canvas"), fractionalCanvas);
        const QString fractionalPath = QDir(ctx.workDirectory).filePath(QStringLiteral("fractional-canvas.sbcanvas"));
        QFile fractionalFile(fractionalPath);
        ctx.Check(fractionalFile.open(QIODevice::WriteOnly), QStringLiteral("create the fractional-size canvas"));
        fractionalFile.write(QJsonDocument(fractionalRoot).toJson(QJsonDocument::Indented));
        fractionalFile.close();

        MainWindow fractionalWindow;
        ctx.Check(fractionalWindow.OpenCanvasFile(fractionalPath),
                  QStringLiteral("The main window opens a canvas with fractional size"));
        ctx.Check(qAbs(fractionalWindow.Scene()->CanvasSize().width() - 800.5) < 0.01 &&
                      qAbs(fractionalWindow.Scene()->CanvasSize().height() - 600.25) < 0.01,
                  QStringLiteral("Fractional canvas sizes load at their exact value"),
                  QStringLiteral("%1 x %2")
                      .arg(fractionalWindow.Scene()->CanvasSize().width())
                      .arg(fractionalWindow.Scene()->CanvasSize().height()));
    }

    const QString demoPath = DemoCanvasPath();
    if (QFileInfo::exists(demoPath)) {
        MainWindow canvasWindow;
        ctx.Check(canvasWindow.OpenCanvasFile(demoPath),
                  QStringLiteral("The main window opens the sample canvas holding text"));
        ctx.Check(canvasWindow.Scene()->CanvasItemCount() == 27 && canvasWindow.Scene()->UserLayerCount() == 3,
                  QStringLiteral("The main window loads the whole sample canvas"));
        bool hasTextItem = false;
        for (CanvasItem* item : canvasWindow.Scene()->CanvasItems()) {
            if (dynamic_cast<TextItem*>(item)) {
                hasTextItem = true;
                break;
            }
        }
        ctx.Check(hasTextItem, QStringLiteral("The main window loads the text items"));
    }
}
