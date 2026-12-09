#include "ui/builder/UiActionFactory.h"

#include "app/AnimationPlaybackService.h"
#include "app/CanvasSession.h"
#include "app/CanvasTabsController.h"
#include "canvas/CanvasView.h"
#include "items/properties/FillStyleMeta.h"
#include "items/properties/ItemStyleVisuals.h"
#include "scene/CanvasScene.h"
#include "ui/icons/IconFactory.h"
#include "ui/mainwindow/MainWindow.h"
#include "ui/mainwindow/MainWindowEditActionsController.h"
#include "ui/widgets/StyleController.h"

#include <QAction>
#include <QActionGroup>
#include <QApplication>
#include <QRegularExpression>
#include <QStatusBar>
#include <QUndoStack>
#include <QWidget>

QString StripShortcutTail(const QString& tip)
{
    static const QRegularExpression TAIL(QStringLiteral("(?:\\s*[（(][^（）()]*[）)])$"));
    QString result = tip;
    result.remove(TAIL);
    return result;
}

namespace {

QAction* MakeAction(QObject* parent, IconId icon, const QString& text, const QKeySequence& shortcut = QKeySequence(),
                    QString tip = QString())
{
    // 工具栏按钮与菜单项共用一份图标，按工具栏图标尺寸生成；菜单再缩放到 16px。
    auto* action =
        new QAction(IconFactory::Make(icon, QColor(58, 64, 80), MainWindow::TOOL_BAR_ICON_SIZE), text, parent);
    if (!shortcut.isEmpty()) {
        action->setShortcut(shortcut);
    }
    // 提示里统一带上快捷键，省得逐个动作手写。基串是「不带键位的纯描述」：
    // 作者手写的 “(Ctrl+N)” 在入库前剥掉，改键后 refreshShortcutTips 重拼
    // 只会拼一次，不会再出现双份括号。
    tip = StripShortcutTail(tip);
    action->setProperty("storyBoardBaseTip", tip);
    if (!tip.isEmpty() && !shortcut.isEmpty()) {
        const QString keys = shortcut.toString(QKeySequence::NativeText);
        if (!tip.contains(keys, Qt::CaseInsensitive)) {
            tip = tip + QStringLiteral(" (") + keys + QStringLiteral(")");
        }
    }
    action->setToolTip(tip.isEmpty() ? text : tip);
    action->setStatusTip(tip.isEmpty() ? text : tip);
    return action;
}

} // namespace

UiActionFactory::UiActionFactory(MainWindow* window) : m_window(window) {}

void UiActionFactory::Build()
{
    m_window->m_newAct =
        MakeAction(m_window, IconId::NEW, MainWindow::tr("New canvas"), QKeySequence(QStringLiteral("Ctrl+N")),
                   MainWindow::tr("Create an empty canvas (Ctrl+N)"));
    m_window->m_newAct->setObjectName(QStringLiteral("NewCanvasAction"));
    // 副本是「新画布」的邻近动作，放文件菜单里紧挨着新建；Ctrl+D 已被复制图元占用，改 Shift 档。
    m_window->m_duplicateCanvasAct = new QAction(MainWindow::tr("Duplicate canvas"), m_window);
    m_window->m_duplicateCanvasAct->setObjectName(QStringLiteral("DuplicateCanvasAction"));
    m_window->m_duplicateCanvasAct->setShortcut(QKeySequence(QStringLiteral("Ctrl+Shift+D")));
    m_window->m_duplicateCanvasAct->setStatusTip(
        MainWindow::tr("Copy the current canvas into a new tab (Ctrl+Shift+D)"));
    m_window->m_openAct =
        MakeAction(m_window, IconId::OPEN, MainWindow::tr("Open canvas…"), QKeySequence(QStringLiteral("Ctrl+O")),
                   MainWindow::tr("Open a StoryBoard canvas (Ctrl+O)"));
    m_window->m_saveAct =
        MakeAction(m_window, IconId::SAVE, MainWindow::tr("Save canvas"), QKeySequence(QStringLiteral("Ctrl+S")),
                   MainWindow::tr("Save the current canvas (Ctrl+S)"));
    m_window->m_saveAsAct = MakeAction(m_window, IconId::SAVE, MainWindow::tr("Save canvas as…"),
                                       QKeySequence(QStringLiteral("Ctrl+Shift+S")),
                                       MainWindow::tr("Save the current canvas to a new file (Ctrl+Shift+S)"));
    // 只留一个主键：Ctrl+I 取 I（image / insert）的直觉，Ctrl+P 留给打印这类通用标准键。
    m_window->m_importAct =
        MakeAction(m_window, IconId::IMAGE, MainWindow::tr("Insert images…"), QKeySequence(QStringLiteral("Ctrl+I")),
                   MainWindow::tr("Insert images as movable, resizable items (Ctrl+I)"));
    m_window->m_lineArtAct = MakeAction(
        m_window, IconId::LINE_ART, MainWindow::tr("Import outline image"), QKeySequence(QStringLiteral("Ctrl+L")),
        MainWindow::tr(
            "Trace an image's color-block outlines into strokes (line width 1); a parameter dialog opens first and "
            "only Save to configuration file writes StoryBoard.ini (Ctrl+L)"));
    m_window->m_exportAct =
        MakeAction(m_window, IconId::EXPORT, MainWindow::tr("Export image…"), QKeySequence(QStringLiteral("Ctrl+E")),
                   MainWindow::tr("Export as PNG / JPEG / PDF (Ctrl+E)"));
    m_window->m_exportExcalidrawAct =
        MakeAction(m_window, IconId::EXPORT, MainWindow::tr("Export Excalidraw…"), QKeySequence(),
                   MainWindow::tr("Save this canvas as an .excalidraw scene that excalidraw.com can open"));
    m_window->m_exportCustomShapeAct = MakeAction(
        m_window, IconId::SHAPES, MainWindow::tr("Export custom shape…"), QKeySequence(QStringLiteral("Ctrl+Shift+E")),
        MainWindow::tr("Save the selected items into the shapes folder as a reusable template "
                       "(Ctrl+Shift+E, also works in full screen)"));
    // 主键取 Windows 关闭标准 Alt+F4；副键 Ctrl+Q 是 Linux / macOS 级的退出标准。
    m_window->m_quitAct = new QAction(MainWindow::tr("Quit"), m_window);
    m_window->m_quitAct->setShortcuts({QKeySequence(Qt::ALT | Qt::Key_F4), QKeySequence(QStringLiteral("Ctrl+Q"))});
    m_window->m_quitAct->setStatusTip(MainWindow::tr("Quit StoryBoard (Alt+F4)"));

    m_window->m_undoAct = MakeAction(m_window, IconId::UNDO, MainWindow::tr("Undo"), QKeySequence::Undo,
                                     MainWindow::tr("Undo the last step (Ctrl+Z)"));
    m_window->m_undoAct->setObjectName(QStringLiteral("UndoAction"));
    m_window->m_undoAct->setEnabled(false);
    m_window->m_redoAct = MakeAction(m_window, IconId::REDO, MainWindow::tr("Redo"),
                                     QKeySequence(QStringLiteral("Ctrl+Y")), MainWindow::tr("Redo (Ctrl+Y)"));
    m_window->m_redoAct->setObjectName(QStringLiteral("RedoAction"));
    // 副键 Ctrl+Shift+Z 是 macOS / GNOME 级的重做标准。
    m_window->m_redoAct->setShortcuts(
        {QKeySequence(QStringLiteral("Ctrl+Y")), QKeySequence(QStringLiteral("Ctrl+Shift+Z"))});
    m_window->m_redoAct->setEnabled(false);

    m_window->m_deleteAct = MakeAction(m_window, IconId::TRASH, MainWindow::tr("Delete selected items"),
                                       QKeySequence::Delete, MainWindow::tr("Delete the selected items (Delete)"));
    m_window->m_deleteAct->setObjectName(QStringLiteral("DeleteItemsAction"));
    m_window->m_duplicateAct = new QAction(MainWindow::tr("Duplicate selected items"), m_window);
    m_window->m_duplicateAct->setIcon(
        IconFactory::Make(IconId::COPY, QColor(58, 64, 80), MainWindow::TOOL_BAR_ICON_SIZE));
    m_window->m_duplicateAct->setShortcut(QKeySequence(QStringLiteral("Ctrl+D")));
    m_window->m_duplicateAct->setStatusTip(MainWindow::tr("Duplicate the selected items with a small offset (Ctrl+D)"));
    m_window->m_duplicateAct->setEnabled(false);
    QObject::connect(m_window->m_duplicateAct, &QAction::triggered, m_window, [this]() {
        if (!m_window->m_scene) {
            return;
        }
        if (m_window->BlocksCanvasEdit()) {
            return;
        }
        const int duplicated = m_window->m_scene->DuplicateSelectedItems();
        if (duplicated > 0) {
            m_window->statusBar()->showMessage(MainWindow::tr("Duplicated %n Item(s)", nullptr, duplicated), 3000);
        }
    });
    m_window->m_copyAct = MakeAction(m_window, IconId::COPY, MainWindow::tr("Copy selected items"),
                                     QKeySequence(QStringLiteral("Ctrl+C")),
                                     MainWindow::tr("Copy the selected items to the clipboard (Ctrl+C)"));
    m_window->m_copyAct->setObjectName(QStringLiteral("CopyItemsAction"));
    m_window->m_copyAct->setEnabled(false);
    m_window->m_cutAct = MakeAction(m_window, IconId::TRASH, MainWindow::tr("Cut selected items"),
                                    QKeySequence(QStringLiteral("Ctrl+X")),
                                    MainWindow::tr("Cut the selected items to the clipboard (Ctrl+X)"));
    m_window->m_cutAct->setObjectName(QStringLiteral("CutItemsAction"));
    m_window->m_cutAct->setEnabled(false);
    m_window->m_pasteAct = new QAction(MainWindow::tr("Paste"), m_window);
    m_window->m_pasteAct->setObjectName(QStringLiteral("PasteItemsAction"));
    m_window->m_pasteAct->setShortcut(QKeySequence(QStringLiteral("Ctrl+V")));
    m_window->m_pasteAct->setStatusTip(MainWindow::tr("Paste items from the clipboard (Ctrl+V)"));
    m_window->m_pasteAct->setEnabled(false);

    m_window->m_groupAct = new QAction(MainWindow::tr("Group selected items"), m_window);
    m_window->m_groupAct->setIcon(IconFactory::Make(IconId::GROUP, QColor(58, 64, 80), MainWindow::TOOL_BAR_ICON_SIZE));
    m_window->m_groupAct->setShortcut(QKeySequence(QStringLiteral("Ctrl+G")));
    m_window->m_groupAct->setStatusTip(MainWindow::tr("Group the selected items so they move together (Ctrl+G)"));
    m_window->m_groupAct->setEnabled(false);
    QObject::connect(m_window->m_groupAct, &QAction::triggered, m_window, [this]() {
        if (!m_window->m_scene) {
            return;
        }
        if (m_window->BlocksCanvasEdit()) {
            return;
        }
        const int grouped = m_window->m_scene->GroupSelectedItems();
        if (grouped > 0) {
            m_window->statusBar()->showMessage(MainWindow::tr("Grouped %n Item(s)", nullptr, grouped), 3000);
            // 组合前后“取消组合”的可用状态会变，立即刷新一批动作与卡片。
            m_window->UpdateActions();
        }
    });
    m_window->m_ungroupAct = new QAction(MainWindow::tr("Ungroup selected items"), m_window);
    m_window->m_ungroupAct->setIcon(
        IconFactory::Make(IconId::UNGROUP, QColor(58, 64, 80), MainWindow::TOOL_BAR_ICON_SIZE));
    m_window->m_ungroupAct->setShortcut(QKeySequence(QStringLiteral("Ctrl+Shift+G")));
    m_window->m_ungroupAct->setStatusTip(MainWindow::tr("Ungroup the selected Group(s) (Ctrl+Shift+G)"));
    m_window->m_ungroupAct->setEnabled(false);
    QObject::connect(m_window->m_ungroupAct, &QAction::triggered, m_window, [this]() {
        if (!m_window->m_scene) {
            return;
        }
        if (m_window->BlocksCanvasEdit()) {
            return;
        }
        const int ungrouped = m_window->m_scene->UngroupSelectedItems();
        if (ungrouped > 0) {
            m_window->statusBar()->showMessage(MainWindow::tr("Ungrouped %n Item(s)", nullptr, ungrouped), 3000);
            m_window->UpdateActions();
        }
    });
    m_window->m_smoothAct = MakeAction(
        m_window, IconId::SMOOTH, MainWindow::tr("Simplify curve"), QKeySequence(QStringLiteral("Ctrl+Shift+B")),
        MainWindow::tr("Simplify the selected curve once using the current brush tolerance "
                       "(Ctrl+Shift+B)"));
    m_window->m_smoothAct->setEnabled(false);
    QObject::connect(m_window->m_smoothAct, &QAction::triggered, m_window, [this]() {
        if (!m_window->m_scene || !m_window->m_view) {
            return;
        }
        const int smoothed = m_window->m_scene->SmoothSelectedStrokes(m_window->m_settings.strokeSmoothing);
        if (smoothed > 0) {
            m_window->statusBar()->showMessage(MainWindow::tr("Simplified %1 curve(s)").arg(smoothed), 3000);
        } else {
            m_window->statusBar()->showMessage(MainWindow::tr("No curves need simplifying"), 3000);
        }
    });
    m_window->m_selectAllAct = new QAction(MainWindow::tr("Select all items"), m_window);
    m_window->m_selectAllAct->setObjectName(QStringLiteral("SelectAllItemsAction"));
    m_window->m_selectAllAct->setShortcut(QKeySequence::SelectAll);
    m_window->m_selectAllAct->setStatusTip(MainWindow::tr("Select all items (Ctrl+A)"));
    m_window->m_rotateCwAct = MakeAction(m_window, IconId::ROTATE_CW, MainWindow::tr("Rotate 45° clockwise"),
                                         QKeySequence(QStringLiteral("Ctrl+R")),
                                         MainWindow::tr("Rotate selected items 45° clockwise (Ctrl+R)"));
    m_window->m_rotateCcwAct = MakeAction(m_window, IconId::ROTATE_CCW, MainWindow::tr("Rotate 45° counterclockwise"),
                                          QKeySequence(QStringLiteral("Ctrl+Shift+R")),
                                          MainWindow::tr("Rotate selected items 45° counterclockwise (Ctrl+Shift+R)"));
    // 镜像翻转：PPT 的 flipH / flipV 语义，绕选区并集框中线翻转，参数值不变。
    m_window->m_mirrorHorizontalAct = MakeAction(m_window, IconId::MIRROR_H, MainWindow::tr("Mirror horizontally"),
                                                 QKeySequence(QStringLiteral("Ctrl+Alt+H")),
                                                 MainWindow::tr("Mirror selected items left↔right (Ctrl+Alt+H)"));
    m_window->m_mirrorHorizontalAct->setObjectName(QStringLiteral("MirrorHorizontalAction"));
    m_window->m_mirrorVerticalAct = MakeAction(m_window, IconId::MIRROR_V, MainWindow::tr("Mirror vertically"),
                                               QKeySequence(QStringLiteral("Ctrl+Alt+V")),
                                               MainWindow::tr("Mirror selected items top↕bottom (Ctrl+Alt+V)"));
    m_window->m_mirrorVerticalAct->setObjectName(QStringLiteral("MirrorVerticalAction"));

    m_window->m_viewModeAct =
        MakeAction(m_window, IconId::VIEW, MainWindow::tr("View mode"), QKeySequence(QStringLiteral("H")),
                   MainWindow::tr("View mode: overview, pan and zoom (H)"));
    m_window->m_brushModeAct =
        MakeAction(m_window, IconId::BRUSH, MainWindow::tr("Brush mode"), QKeySequence(QStringLiteral("B")),
                   MainWindow::tr("Brush mode: hold the left button to draw freely (B)"));
    m_window->m_editModeAct =
        MakeAction(m_window, IconId::EDIT, MainWindow::tr("Edit mode"), QKeySequence(QStringLiteral("V")),
                   MainWindow::tr("Edit mode: items on visible, unlocked layers are editable · "
                                  "double-click to select only that item · "
                                  "all item properties live in the edit panel · "
                                  "Space / middle button to pan the view (V)"));
    m_window->m_viewModeAct->setCheckable(true);
    m_window->m_brushModeAct->setCheckable(true);
    m_window->m_editModeAct->setCheckable(true);
    m_window->m_viewModeAct->setChecked(true);

    m_window->m_modeGroup = new QActionGroup(m_window);
    m_window->m_modeGroup->setExclusive(true);
    m_window->m_modeGroup->addAction(m_window->m_viewModeAct);
    m_window->m_modeGroup->addAction(m_window->m_editModeAct);
    m_window->m_modeGroup->addAction(m_window->m_brushModeAct);
    // 动画模式与播放/暂停：单字母 A、空格。空格平移已删除，同一物理键不再按画布有无动画变义。
    // 动画模式是第四个模式按钮，进模式条（左栏）和互斥组：模式面板里必须点得到，
    // 而不是只在视图菜单里。进出仍走 ToggleAnimationMode（进入要抓快照、退出要结算）。
    m_window->m_animationModeAct =
        MakeAction(m_window, IconId::KEYFRAME, MainWindow::tr("Animation mode"), QKeySequence(QStringLiteral("A")),
                   MainWindow::tr("Animation mode: keyframe the selected item's position, rotation and opacity (A)"));
    m_window->m_animationModeAct->setObjectName(QStringLiteral("AnimationModeAction"));
    m_window->m_animationModeAct->setCheckable(true);
    m_window->m_modeGroup->addAction(m_window->m_animationModeAct);
    m_window->m_playPauseAct = new QAction(MainWindow::tr("Play / Pause"), m_window);
    m_window->m_playPauseAct->setObjectName(QStringLiteral("PlayPauseAction"));
    m_window->m_playPauseAct->setShortcut(QKeySequence(Qt::Key_Space));
    m_window->m_playPauseAct->setStatusTip(MainWindow::tr("Play or pause the canvas animation (Space)"));

    // 动画模式不再单独连 ToggleAnimationMode：它已在互斥组里，点击统一走 SetToolMode(ANIMATION)，
    // 由那里转成开关语义（进入抓快照、退出结算姿态），避免两条路径各切一次。
    QObject::connect(m_window->m_playPauseAct, &QAction::triggered, m_window, [this]() {
        if (!m_window->m_view || m_window->m_view->IsTextEditing()) {
            return;
        }
        if (m_window->Animation()) {
            m_window->Animation()->TogglePlayPause();
        }
    });

    // 两个动作必须进窗口的 action 表，快捷键（A / 空格）才会真正生效：
    // 只 new 出来、parent 设成窗口是不够的，QAction 没被 addAction 就没有 shortcut 上下文。
    m_window->addAction(m_window->m_animationModeAct);
    m_window->addAction(m_window->m_playPauseAct);

    m_window->m_viewModeAct->setData(static_cast<int>(ToolMode::VIEW));
    m_window->m_brushModeAct->setData(static_cast<int>(ToolMode::BRUSH));
    m_window->m_editModeAct->setData(static_cast<int>(ToolMode::EDIT));
    m_window->m_animationModeAct->setData(static_cast<int>(ToolMode::ANIMATION));

    // Ctrl+T 插入文字：不是模式，直接在当前光标处开一个内联输入框，输入即建文字图元。
    m_window->m_insertTextAct =
        MakeAction(m_window, IconId::TEXT, MainWindow::tr("Insert text…"), QKeySequence(QStringLiteral("Ctrl+T")),
                   MainWindow::tr("Insert text: type directly on the canvas at the pointer "
                                  "(Ctrl+T)"));
    m_window->m_insertTextAct->setObjectName(QStringLiteral("InsertTextAction"));
    // 作用域放到整个应用：全屏时面板是独立悬浮窗、普通模式也可能把面板拖成浮窗，
    // 这些窗口被激活时窗口级快捷键派的到不了主窗口；应用级才能保证 Ctrl+T 全局可插。
    // 输入框 / 模态框的情形容器里再让位（见 InsertTextAtCursor）。
    m_window->m_insertTextAct->setShortcutContext(Qt::ApplicationShortcut);
    QObject::connect(m_window->m_insertTextAct, &QAction::triggered, m_window,
                     [this]() { m_window->InsertTextAtCursor(); });

    // 函数图元：Ctrl+F 走 Formula 的首字母，插入菜单、主工具栏、全屏浮动条共用这一个动作，
    // 键位在「帮助 → 键盘快捷键」里可改。
    m_window->m_insertFunctionAct = MakeAction(
        m_window, IconId::FUNCTION, MainWindow::tr("Insert function"), QKeySequence(QStringLiteral("Ctrl+F")),
        MainWindow::tr("Insert items from a math formula; 1 unit = 1 grid cell"));
    m_window->m_insertFunctionAct->setObjectName(QStringLiteral("InsertFunctionPlotAction"));
    QObject::connect(m_window->m_insertFunctionAct, &QAction::triggered, m_window,
                     [this]() { m_window->InsertFunctionPlot(); });

    // 画布标签：Ctrl+Tab / Ctrl+Shift+Tab 前后切换，Ctrl+PageDown / Up 同义，Ctrl+F4 关闭当前画布。
    // Ctrl+1 已被“实际尺寸”占用，直跳改用 Ctrl+Shift+1..9。
    m_window->m_nextCanvasAct = new QAction(MainWindow::tr("Next canvas"), m_window);
    m_window->m_nextCanvasAct->setObjectName(QStringLiteral("NextCanvasAction"));
    m_window->m_nextCanvasAct->setShortcuts(
        {QKeySequence(QStringLiteral("Ctrl+Tab")), QKeySequence(QStringLiteral("Ctrl+PageDown"))});
    m_window->m_nextCanvasAct->setStatusTip(MainWindow::tr("Switch to the next canvas tab (Ctrl+Tab)"));
    QObject::connect(m_window->m_nextCanvasAct, &QAction::triggered, m_window,
                     [this]() { m_window->SwitchCanvasNext(); });

    m_window->m_prevCanvasAct = new QAction(MainWindow::tr("Previous canvas"), m_window);
    m_window->m_prevCanvasAct->setObjectName(QStringLiteral("PreviousCanvasAction"));
    m_window->m_prevCanvasAct->setShortcuts(
        {QKeySequence(QStringLiteral("Ctrl+Shift+Tab")), QKeySequence(QStringLiteral("Ctrl+PageUp"))});
    m_window->m_prevCanvasAct->setStatusTip(MainWindow::tr("Switch to the previous canvas tab (Ctrl+Shift+Tab)"));
    QObject::connect(m_window->m_prevCanvasAct, &QAction::triggered, m_window,
                     [this]() { m_window->SwitchCanvasPrevious(); });

    m_window->m_closeCanvasAct = new QAction(MainWindow::tr("Close canvas"), m_window);
    m_window->m_closeCanvasAct->setObjectName(QStringLiteral("CloseCanvasAction"));
    m_window->m_closeCanvasAct->setShortcut(QKeySequence(QStringLiteral("Ctrl+F4")));
    m_window->m_closeCanvasAct->setStatusTip(MainWindow::tr("Close the current canvas tab (Ctrl+F4)"));
    QObject::connect(m_window->m_closeCanvasAct, &QAction::triggered, m_window, [this]() {
        if (m_window->m_tabs && m_window->m_tabs->Current()) {
            m_window->CloseCanvasSession(m_window->m_tabs->Current());
        }
    });

    for (int i = 1; i <= 9; ++i) {
        QAction* action = new QAction(MainWindow::tr("Switch to canvas %1").arg(i), m_window);
        action->setObjectName(QStringLiteral("CanvasNumberAction%1").arg(i));
        action->setShortcut(QKeySequence(QStringLiteral("Ctrl+Shift+%1").arg(i)));
        action->setData(i);
        QObject::connect(action, &QAction::triggered, m_window, [this, i]() { m_window->SwitchCanvasNumber(i); });
        m_window->addAction(action);
        m_window->m_canvasNumberActs.append(action);
    }

    m_window->m_fitAct = MakeAction(m_window, IconId::FIT, MainWindow::tr("Back to overview"),
                                    QKeySequence(QStringLiteral("Ctrl+0")), MainWindow::tr("Fit all items (Ctrl+0)"));
    m_window->m_zoomInAct = MakeAction(m_window, IconId::ZOOM_IN, MainWindow::tr("Zoom in"),
                                       QKeySequence(QStringLiteral("Ctrl+=")), MainWindow::tr("Zoom in (Ctrl+=)"));
    // 副键 Ctrl++（含小键盘加号同码）与 Ctrl+= 同属系统级放大标准绑定。
    m_window->m_zoomInAct->setShortcuts(
        {QKeySequence(QStringLiteral("Ctrl+=")), QKeySequence(QStringLiteral("Ctrl++"))});
    m_window->m_zoomOutAct = MakeAction(m_window, IconId::ZOOM_OUT, MainWindow::tr("Zoom out"),
                                        QKeySequence(QStringLiteral("Ctrl+-")), MainWindow::tr("Zoom out (Ctrl+-)"));
    m_window->m_actualSizeAct =
        MakeAction(m_window, IconId::ZOOM_IN, MainWindow::tr("Actual size"), QKeySequence(QStringLiteral("Ctrl+1")),
                   MainWindow::tr("Show at 100% (Ctrl+1)"));

    m_window->m_gridAct =
        MakeAction(m_window, IconId::GRID, MainWindow::tr("Helper grid"), QKeySequence(QStringLiteral("Ctrl+'")),
                   MainWindow::tr("Show or hide the helper grid on the canvas"));
    m_window->m_gridAct->setObjectName(QStringLiteral("GridToggleAction"));
    m_window->m_gridAct->setCheckable(true);
    m_window->m_gridAct->setChecked(m_window->m_settings.showGrid);
    QObject::connect(m_window->m_gridAct, &QAction::toggled, m_window, [this](bool visible) {
        // 辅助网格是显示偏好：对所有打开的画布一起开关。
        m_window->ForEachScene([visible](CanvasScene* scene) {
            if (scene) {
                scene->SetShowGrid(visible);
            }
        });
        m_window->m_settings.showGrid = visible;
        m_window->m_settings.Save();
        m_window->statusBar()->showMessage(
            visible ? MainWindow::tr("Helper grid shown") : MainWindow::tr("Helper grid hidden"), 2000);
    });

    // F11 全屏：全屏期菜单栏与工具栏都藏起来，键位由 FullScreenController 重新挂到画布视图，
    // 所以这条动作本身也必须能被保活，否则全屏后就退不出来。
    m_window->m_fullScreenAct =
        MakeAction(m_window, IconId::FULLSCREEN, MainWindow::tr("Full screen"), QKeySequence(QStringLiteral("F11")),
                   MainWindow::tr("Canvas only with a floating toolbar (F11)"));
    m_window->m_fullScreenAct->setObjectName(QStringLiteral("FullScreenAction"));
    m_window->m_fullScreenAct->setCheckable(true);
    QObject::connect(m_window->m_fullScreenAct, &QAction::triggered, m_window, &MainWindow::ToggleFullScreen);

    m_window->m_replaceBgAct =
        MakeAction(m_window, IconId::BACKGROUND, MainWindow::tr("Replace canvas background image…"), QKeySequence(),
                   MainWindow::tr("Choose an image as the canvas background"));
    m_window->m_bgColorAct = MakeAction(m_window, IconId::PALETTE, MainWindow::tr("Set background color…"),
                                        QKeySequence(), MainWindow::tr("Use a solid color as the canvas background"));
    m_window->m_clearBgAct = MakeAction(m_window, IconId::TRASH, MainWindow::tr("Clear canvas background"),
                                        QKeySequence(), MainWindow::tr("Restore a transparent background"));

    m_window->m_bgStretchAct = new QAction(MainWindow::tr("Stretch to fill"), m_window);
    m_window->m_bgFitAct = new QAction(MainWindow::tr("Fit entirely"), m_window);
    m_window->m_bgTileAct = new QAction(MainWindow::tr("Tile"), m_window);
    m_window->m_bgStretchAct->setCheckable(true);
    m_window->m_bgFitAct->setCheckable(true);
    m_window->m_bgTileAct->setCheckable(true);
    m_window->m_backgroundModeGroup = new QActionGroup(m_window);
    m_window->m_backgroundModeGroup->setExclusive(true);
    m_window->m_backgroundModeGroup->addAction(m_window->m_bgStretchAct);
    m_window->m_backgroundModeGroup->addAction(m_window->m_bgFitAct);
    m_window->m_backgroundModeGroup->addAction(m_window->m_bgTileAct);

    m_window->m_settingsAct =
        MakeAction(m_window, IconId::SETTINGS, MainWindow::tr("Settings…"), QKeySequence(QStringLiteral("Ctrl+,")),
                   MainWindow::tr("Open board settings (Ctrl+,)"));

    m_window->m_aboutAct =
        new QAction(QIcon(QStringLiteral(":/icons/app.png")), MainWindow::tr("About StoryBoard"), m_window);
    m_window->m_shortcutsAct = new QAction(MainWindow::tr("Keyboard shortcuts…"), m_window);
    m_window->m_shortcutsAct->setShortcut(QKeySequence(QKeySequence::HelpContents));
    m_window->m_shortcutsAct->setStatusTip(MainWindow::tr("List every action that has a shortcut"));
    m_window->m_aboutQtAct = new QAction(MainWindow::tr("About Qt"), m_window);

    QObject::connect(m_window->m_newAct, &QAction::triggered, m_window, &MainWindow::NewCanvas);
    QObject::connect(m_window->m_duplicateCanvasAct, &QAction::triggered, m_window, &MainWindow::DuplicateCanvas);
    QObject::connect(m_window->m_openAct, &QAction::triggered, m_window, &MainWindow::OpenCanvasDialog);
    QObject::connect(m_window->m_saveAct, &QAction::triggered, m_window, [this]() { m_window->SaveCanvas(); });
    QObject::connect(m_window->m_saveAsAct, &QAction::triggered, m_window, [this]() { m_window->SaveCanvasAs(); });
    QObject::connect(m_window->m_importAct, &QAction::triggered, m_window, &MainWindow::ImportImagesDialog);
    QObject::connect(m_window->m_lineArtAct, &QAction::triggered, m_window, &MainWindow::ImportOutlineImageDialog);
    QObject::connect(m_window->m_exportAct, &QAction::triggered, m_window, &MainWindow::ExportCanvas);
    QObject::connect(m_window->m_exportExcalidrawAct, &QAction::triggered, m_window, &MainWindow::ExportExcalidraw);
    QObject::connect(m_window->m_exportCustomShapeAct, &QAction::triggered, m_window, &MainWindow::ExportCustomShape);
    QObject::connect(m_window->m_quitAct, &QAction::triggered, m_window, &QWidget::close);

    // 撤销 / 重做与场景类动作必须按触发时的当前会话取目标：窗口构造期只存在第一个
    // 画布，直接绑定 m_undo / m_scene 会让第二页的 Ctrl+Z、删除、全选都打回第一页。
    QObject::connect(m_window->m_undoAct, &QAction::triggered, m_window, [this]() {
        if (m_window->m_undo) {
            m_window->m_undo->undo();
        }
    });
    QObject::connect(m_window->m_redoAct, &QAction::triggered, m_window, [this]() {
        if (m_window->m_undo) {
            m_window->m_undo->redo();
        }
    });
    QObject::connect(m_window->m_mirrorHorizontalAct, &QAction::triggered, m_window, [this]() {
        if (m_window->m_scene) {
            m_window->m_scene->MirrorSelected(true);
        }
    });
    QObject::connect(m_window->m_mirrorVerticalAct, &QAction::triggered, m_window, [this]() {
        if (m_window->m_scene) {
            m_window->m_scene->MirrorSelected(false);
        }
    });
    QObject::connect(m_window->m_deleteAct, &QAction::triggered, m_window, [this]() {
        if (m_window->m_scene) {
            m_window->m_scene->DeleteSelected();
        }
    });
    QObject::connect(m_window->m_copyAct, &QAction::triggered, m_window,
                     [this]() { m_window->m_editActions->CopySelectedItems(); });
    QObject::connect(m_window->m_cutAct, &QAction::triggered, m_window,
                     [this]() { m_window->m_editActions->CutSelectedItems(); });
    QObject::connect(m_window->m_pasteAct, &QAction::triggered, m_window,
                     [this]() { m_window->m_editActions->PasteItems(); });
    QObject::connect(m_window->m_selectAllAct, &QAction::triggered, m_window, [this]() {
        if (m_window->m_scene) {
            m_window->m_scene->SelectAllItems();
        }
    });
    QObject::connect(m_window->m_rotateCwAct, &QAction::triggered, m_window,
                     [this]() { m_window->RotateSelected(45.0); });
    QObject::connect(m_window->m_rotateCcwAct, &QAction::triggered, m_window,
                     [this]() { m_window->RotateSelected(-45.0); });

    QObject::connect(m_window->m_modeGroup, &QActionGroup::triggered, m_window,
                     [this](QAction* action) { m_window->SetToolMode(static_cast<ToolMode>(action->data().toInt())); });
    // 全屏 / 多标签下当前视图会变，动作不能直连构造期的那一个视图。
    QObject::connect(m_window->m_fitAct, &QAction::triggered, m_window, [this]() {
        if (m_window->View()) {
            m_window->View()->FitAll();
        }
    });
    QObject::connect(m_window->m_zoomInAct, &QAction::triggered, m_window, [this]() {
        if (m_window->View()) {
            m_window->View()->ZoomIn();
        }
    });
    QObject::connect(m_window->m_zoomOutAct, &QAction::triggered, m_window, [this]() {
        if (m_window->View()) {
            m_window->View()->ZoomOut();
        }
    });
    QObject::connect(m_window->m_actualSizeAct, &QAction::triggered, m_window, [this]() {
        if (m_window->View()) {
            m_window->View()->ActualSize();
        }
    });

    QObject::connect(m_window->m_replaceBgAct, &QAction::triggered, m_window,
                     &MainWindow::ReplaceCanvasBackgroundImage);
    QObject::connect(m_window->m_bgColorAct, &QAction::triggered, m_window, &MainWindow::SetBackgroundColor);
    QObject::connect(m_window->m_clearBgAct, &QAction::triggered, m_window, &MainWindow::ClearBackground);
    QObject::connect(m_window->m_settingsAct, &QAction::triggered, m_window, &MainWindow::ShowSettings);

    m_window->m_fillStyleGroup = new QActionGroup(m_window);
    m_window->m_fillStyleGroup->setExclusive(true);
    for (const FillStyleMeta::Entry& entry : FillStyleMeta::Registry()) {
        auto* action = new QAction(MainWindow::tr(entry.actionSource.toLatin1().constData()), m_window);
        action->setCheckable(true);
        m_window->m_fillStyleActions.append(action);
        m_window->m_fillStyleGroup->addAction(action);
        QObject::connect(action, &QAction::triggered, m_window,
                         [this, style = entry.style]() { m_window->SetFillStyle(style); });
    }
    // 需求 16：默认“无填充”，勾选状态必须按当前全局状态刷新，不能写死纯色。
    m_window->UpdateFillActions();
    m_window->m_fillColorAct = new QAction(MainWindow::tr("Fill color…"), m_window);
    m_window->m_fillColorAct->setObjectName(QStringLiteral("FillColorAction"));
    m_window->m_fillColorAct->setIcon(m_window->m_style->FillColorIcon(
        m_window->m_fillColor.isValid() ? m_window->m_fillColor : QColor(30, 41, 59, 36), 16));
    QObject::connect(m_window->m_fillColorAct, &QAction::triggered, m_window, &MainWindow::ChooseFillColor);
    m_window->m_strokeColorAct = new QAction(MainWindow::tr("Border color…"), m_window);
    m_window->m_strokeColorAct->setObjectName(QStringLiteral("BorderColorAction"));
    m_window->m_strokeColorAct->setIcon(m_window->m_style->StrokeColorIcon(m_window->m_brushColor, 16));
    QObject::connect(m_window->m_strokeColorAct, &QAction::triggered, m_window, &MainWindow::ChooseStrokeColor);

    // 需求 1/15：描线样式动作组，候选表与编辑卡、属性窗共用 ItemStyleVisuals::BorderStyles()。
    m_window->m_strokeStyleGroup = new QActionGroup(m_window);
    m_window->m_strokeStyleGroup->setExclusive(true);
    for (Qt::PenStyle penStyle : ItemStyleVisuals::BorderStyles()) {
        QAction* action = new QAction(ItemStyleVisuals::BorderStyleName(penStyle), m_window);
        action->setCheckable(true);
        action->setData(static_cast<int>(penStyle));
        m_window->m_strokeStyleGroup->addAction(action);
        m_window->m_strokeStyleActions.append(action);
        QObject::connect(action, &QAction::triggered, m_window,
                         [this, penStyle]() { m_window->SetStrokeStyle(penStyle); });
    }
    m_window->m_style->UpdateStrokeStyleActions();

    // 需求 1：菜单里的“描线宽度”改成普通菜单项，触发后把焦点放到工具栏宽度输入框末尾。
    m_window->m_strokeWidthFocusAct = new QAction(MainWindow::tr("Border width"), m_window);
    m_window->m_strokeWidthFocusAct->setObjectName(QStringLiteral("StrokeWidthFocusAction"));
    m_window->m_strokeWidthFocusAct->setShortcut(QKeySequence(QStringLiteral("Ctrl+W")));
    m_window->m_strokeWidthFocusAct->setShortcutContext(Qt::ApplicationShortcut);
    QObject::connect(m_window->m_strokeWidthFocusAct, &QAction::triggered, m_window, &MainWindow::FocusStrokeWidthSpin);

    auto setCanvasBackgroundMode = [this](BackgroundMode mode) {
        CanvasBackground background = m_window->m_scene->canvasBackground();
        if (background.type != BackgroundType::IMAGE) {
            return;
        }
        background.mode = mode;
        m_window->m_scene->ReplaceCanvasBackground(background, MainWindow::tr("Adjust background fill mode"));
    };
    QObject::connect(m_window->m_bgStretchAct, &QAction::triggered, m_window,
                     [setCanvasBackgroundMode]() { setCanvasBackgroundMode(BackgroundMode::STRETCH); });
    QObject::connect(m_window->m_bgFitAct, &QAction::triggered, m_window,
                     [setCanvasBackgroundMode]() { setCanvasBackgroundMode(BackgroundMode::FIT); });
    QObject::connect(m_window->m_bgTileAct, &QAction::triggered, m_window,
                     [setCanvasBackgroundMode]() { setCanvasBackgroundMode(BackgroundMode::TILE); });

    QObject::connect(m_window->m_aboutAct, &QAction::triggered, m_window, &MainWindow::ShowAbout);
    QObject::connect(m_window->m_shortcutsAct, &QAction::triggered, m_window, &MainWindow::ShowShortcuts);
    QObject::connect(m_window->m_aboutQtAct, &QAction::triggered, qApp, &QApplication::aboutQt);
}
