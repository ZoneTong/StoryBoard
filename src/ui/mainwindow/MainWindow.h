#pragma once

#include "app/Settings.h"
#include "items/CanvasTypes.h"
#include "items/geometry/LineGlyph.h"
#include "items/shapes/ShapeAbstractItem.h"
#include "lineart/LineArtConverter.h"
#include "ops/Alignment.h"
#include "ops/BoolOps.h"
#include "ui/widgets/LayoutMetrics.h"

#include <QColor>
#include <QHash>
#include <QKeySequence>
#include <QList>
#include <QMainWindow>
#include <QPointF>
#include <QPointer>
#include <QString>
#include <QStringList>
#include <functional>
#include <memory>

class CanvasScene;
class CanvasSession;
class CanvasTabsController;
class AutoSaveService;
class AnimationPlaybackService;
class CanvasView;
class CanvasItem;
class CustomShapePanel;
class QKeyEvent;

namespace selftest {
class Context;
void RunFillStyleBasicTests(Context& ctx);
void RunMainWindowShapeMenuTests(Context& ctx);
void RunDockPanelMainWindowTests(Context& ctx);
void RunRecentCanvasTests(Context& ctx);
void RunToolStylePersistenceTests(Context& ctx);
void RunInteractionRegressionTests(Context& ctx);
} // namespace selftest
class PropertiesPanel;
class LayerPanel;
class CanvasBackgroundController;
class DockPanelController;
class ShortcutController;
class DocumentController;
class ImportExportController;
class StyleController;
class ViewStatusController;
class UiBuilderController;
class UiActionFactory;
class UiMenuBuilder;
class UiToolBarBuilder;
class UiStatusBarBuilder;
class MainWindowEditActionsController;
class MainWindowInsertController;
class MainWindowAppController;
class FullScreenController;
class FullScreenBar;
class QAction;
class QActionGroup;
class QDockWidget;
class QDoubleSpinBox;
class QLabel;
class QMenu;
class QSpinBox;
class QToolButton;
class QUndoStack;
enum class ShapeType;

class MainWindow : public QMainWindow {
    Q_OBJECT
    // 需求 7：自定义图形面板负责插入模板，需要访问 insertCustomShape。
    friend class CustomShapePanel;

  public:
    explicit MainWindow(QWidget* parent = nullptr);
    ~MainWindow() override;

    // 工具栏的统一尺寸：图标 20px，图标按钮 30×30，下拉框/数字框高 30px，
    // 三者对齐同一条 30px 基线。自检按这些值校验，QSS 与代码的尺寸偏差会直接失败。
    // 取值在 LayoutMetrics 统一维护；这里保留 MainWindow:: 别名供既有调用点使用。
    static constexpr int TOOL_BAR_ICON_SIZE = LayoutMetrics::TOOL_BAR_ICON_SIZE;
    static constexpr int TOOL_BAR_BUTTON_SIZE = LayoutMetrics::TOOL_BAR_BUTTON_SIZE;
    static constexpr int TOOL_BAR_CONTROL_HEIGHT = LayoutMetrics::TOOL_BAR_CONTROL_HEIGHT;
    // 画笔颜色是带下拉的分裂按钮（点色块直接调色、点箭头选预设），比纯图标按钮
    // 宽出一条箭头区，高度保持一致。
    static constexpr int TOOL_BAR_SPLIT_BUTTON_WIDTH = LayoutMetrics::TOOL_BAR_SPLIT_BUTTON_WIDTH;

    bool OpenCanvasFile(const QString& path);
    // 批量打开：对话框多选 / 多文件拖放共用；返回实际打开（含已打开切页）的数量。
    int OpenCanvasFiles(const QStringList& paths);
    class DocumentController* Document() const;
    CanvasScene* Scene() const { return m_scene; }
    CanvasView* View() const { return m_view; }
    // 全屏 HUD 与窗口标题共用：当前标签页的显示名与未保存状态。
    QString CurrentCanvasName() const;
    bool CurrentCanvasDirty() const;
    CanvasTabsController* Tabs() const { return m_tabs.get(); }
    AutoSaveService* AutoSave() const { return m_autoSave.get(); }
    AnimationPlaybackService* Animation() const { return m_animation.get(); }
    bool IsAnimationMode() const;
    // 进 / 出动画编辑保持态：A 动作与自检共用同一入口。
    void ToggleAnimationMode();
    void ExitAnimationMode();
    // 动画模式 / 推进中 / 预览暂停：创建类与整理类动作要挡（它们会 push 到插值姿态上）。
    bool BlocksCanvasEdit() const;

    // 多画布：会话切换时把四件套重绑到新会话，并刷新依赖当前文档的界面。
    void AttachSession(CanvasSession* session);
    void ActivateSession(CanvasSession* session);
    // 关页 / 关窗的未保存询问与收尾都交给 DocumentController。
    bool CloseCanvasSession(CanvasSession* session);
    // 全局工具状态（画笔色 / 宽度 / 平滑 / 底色 / 网格）要对所有会话生效。
    void ForEachView(const std::function<void(CanvasView*)>& apply);
    void ForEachScene(const std::function<void(CanvasScene*)>& apply);
    // 右键菜单里的「合并图元」「转换为」两组动作：每个新视图都要挂一次。
    void ApplyViewContextMenus(CanvasView* view);
    QColor BrushColor() const { return m_brushColor; }
    int BrushWidth() const { return m_brushWidth; }
    // 快捷键 / 导入导出等控制器经此读写配置，不再靠 friend 穿透私有成员。
    AppSettings& Settings() { return m_settings; }

    // 按当前语言刷新整个界面文字（设置里切换语言时调用）。
    void ApplyUiLanguage();
    // 动作可用态按选择 / 剪贴板 / 撤销栈刷新；编辑控制器与工厂经公开入口触发。
    void UpdateActions();

  protected:
    void closeEvent(QCloseEvent* event) override;
    // 全屏由窗口管理器踢出时同步界面状态（F11 之后的兜底路径）。
    void changeEvent(QEvent* event) override;
    // 窗口尺寸变化时把全屏悬浮工具栏重新摆到顶部居中。
    void resizeEvent(QResizeEvent* event) override;
    // 合并图元和弦：Ctrl+M 之后 1 秒内 U / X / I / S / F 触发对应子命令。
    void keyPressEvent(QKeyEvent* event) override;
    void dragEnterEvent(QDragEnterEvent* event) override;
    void dropEvent(QDropEvent* event) override;
    bool eventFilter(QObject* watched, QEvent* event) override;

  private slots:
    void NewCanvas();
    // 画布复制：当前画布整份进新标签，独立 uid 与撤销栈。
    void DuplicateCanvas();
    void OpenCanvasDialog();
    bool SaveCanvas();
    bool SaveCanvasAs();
    void ExportCanvas();
    void ExportExcalidraw();
    void ExportCustomShape();
    void ImportImagesDialog();
    void ImportOutlineImageDialog();
    void InsertTextAtCursor();
    void ChooseBrushColor();
    void ReplaceCanvasBackgroundImage();
    void SetBackgroundColor();
    void ClearBackground();
    void ShowSettings();
    void ShowAbout();
    void ShowShortcuts();
    void SetToolMode(ToolMode mode);
    // A：进入 / 退出动画编辑保持态（进模式不推进时钟）。
    // 画布视图的 Esc 分层转到这里（视图不持有播放服务）。
    void PausePlaybackIfAny();
    void StopPlaybackIfAny();
    void UpdateTitle();
    void UpdateStatusBar();
    void UpdateModeUi();
    void OpenCanvasesFolder();
    // F11：进入 / 退出全屏（状态机与快照还原由 FullScreenController 负责）。
    void ToggleFullScreen();

  public:
    // 需求 7：展开自定义图形浮动面板（按目录分标签页）；anchor 为空时沿用上次位置。
    void OpenCustomShapePanel(QWidget* anchor);
    // 画笔颜色 / 宽度的全局状态入口：面板、工具栏、全屏栏与自检都经此设置。
    void SetBrushColor(const QColor& color, bool remember);
    void SetBrushWidthUi(int width);
    // 插入常见图形；自检需要直接驱动插入流程（含圆柱体的组合面插入）。
    void InsertShape(ShapeType type, qreal triangleAngle1 = -1.0, qreal triangleAngle2 = -1.0, qreal cornerRatio = 0.0);
    // 线条插入入口：直线 / 弧线 / 正弦都不是形状类型，按形态分派。
    void InsertCurve(LineGlyph glyph, ArrowStyle startArrow = ArrowStyle::NONE, ArrowStyle endArrow = ArrowStyle::NONE);
    // 函数生成图元：一段一线，闭合加填充面，多件成组。
    void InsertFunctionPlot();
    // 免对话框版本：文本与缩放已定，供自检驱动成组与撤销。
    void InsertFunctionPlot(const QString& formulaText, qreal scaleFactor);
    // 需求 16：自检需要直接驱动工具栏样式取值（填充样式 / 画笔色 / 描线宽度）验证新图元生成。
    friend void selftest::RunFillStyleBasicTests(selftest::Context&);
    friend void selftest::RunMainWindowShapeMenuTests(selftest::Context&);
    // 自检需要直接驱动自定义图形导入，验证多图元自动成组与插入同一条撤销。
    // 自检要直接改最近画布列表并重建文件菜单，验证排序、剔除与占位。
    friend void selftest::RunRecentCanvasTests(selftest::Context&);
    // 自检要核对工具栏填充 / 描线样式的落盘与“无 → 纯色 / 实线”的自动切换。
    friend void selftest::RunToolStylePersistenceTests(selftest::Context&);
    // 自检要按真实顺序驱动“插入失败不切模式”与双击建文字的 Esc 收回。
    friend void selftest::RunInteractionRegressionTests(selftest::Context&);

  private:
    void CreateActions();
    void CreateShapeMenu();
    void UpdateCustomShapeMenu();
    void CreateMenus();
    void CreateToolBars();
    void CreateStatusBar();
    void ConnectSignals();
    // 动画卡 → 播放服务：必须在编辑面板建好之后调用，否则拿到的是空指针。
    void ConnectAnimationCard();
    // 多图元对齐：菜单与工具栏下拉共用同一组动作，状态按当前选择更新。
    void ApplyAlignment(Alignment::Mode mode);
    // 合并形状：联合 / 组合 / 拆分 / 相交 / 剪除，结果替换为一个多边形，只记一条撤销。
    void ApplyBoolOperation(BoolOps::Operation operation);

    void InsertBrace(bool left);
    void InsertCustomShape(const QString& filePath);
    void OpenShapesFolder();
    void UpdatePropertiesPanelDockVisibility();
    void SetFillStyle(FillStyle style);
    void ChooseFillColor();
    void ChooseStrokeColor();
    // 描线样式（需求 1）：与填充样式同构的全局状态入口。
    void SetStrokeStyle(Qt::PenStyle style);
    // 菜单“描线宽度”普通项触发后聚焦工具栏宽度输入框末尾（需求 1）。
    void FocusStrokeWidthSpin();
    void UpdateFillActions();
    void ApplyBrushWidth(int width);
    void SetStrokeSmoothingUi(qreal tolerance);
    void UpdateCanvasesMenu();
    void UpdateBackgroundModeActions();
    void SwitchCanvasNext();
    void SwitchCanvasPrevious();
    void SwitchCanvasNumber(int oneBasedNumber);
    void RotateSelected(qreal degrees);

  private:
    friend class CanvasBackgroundController;
    friend class DocumentController;
    friend class ImportExportController;
    friend class StyleController;
    friend class ViewStatusController;
    friend class UiBuilderController;
    friend class UiActionFactory;
    friend class UiMenuBuilder;
    friend class UiToolBarBuilder;
    friend class UiStatusBarBuilder;
    friend class MainWindowInsertController;
    friend class MainWindowAppController;
    friend class FullScreenController;
    friend class FullScreenBar;
    friend class CanvasTabsController;
    friend class CanvasSession;

    CanvasScene* m_scene = nullptr;
    CanvasView* m_view = nullptr;
    QUndoStack* m_undo = nullptr;
    AppSettings m_settings;
    // 图片线稿化参数的进程内副本：初始值取自配置文件，参数对话框改的就是它；
    // 只有用户点“保存到配置文件”时才把它写回 StoryBoard.ini。
    AppSettings m_lineArtSettings;
    QString m_filePath;
    QColor m_brushColor;
    QColor m_fillColor;
    // 需求 16：首次打开默认“无填充 + 灰色填充色”，描线为黑色实线 1px（见 Settings 默认值）。
    FillStyle m_fillStyle = FillStyle::NONE;
    // 描线样式与填充样式一样是全局状态：新插入图元与选中图元都读它。
    Qt::PenStyle m_strokeStyle = Qt::SolidLine;
    int m_brushWidth = 4;
    // 合并图元和弦进行中：Ctrl+M 已按下，等 1 秒内的子命令字母。
    bool m_boolChordPending = false;

    QAction* m_newAct = nullptr;
    QAction* m_duplicateCanvasAct = nullptr;
    QAction* m_openAct = nullptr;
    QAction* m_saveAct = nullptr;
    QAction* m_saveAsAct = nullptr;
    QAction* m_importAct = nullptr;
    QAction* m_lineArtAct = nullptr;
    QAction* m_exportAct = nullptr;
    QAction* m_exportExcalidrawAct = nullptr;
    QAction* m_exportCustomShapeAct = nullptr;
    QAction* m_quitAct = nullptr;

    QAction* m_undoAct = nullptr;
    QAction* m_redoAct = nullptr;
    QAction* m_deleteAct = nullptr;
    QAction* m_copyAct = nullptr;
    QAction* m_cutAct = nullptr;
    QAction* m_pasteAct = nullptr;
    QAction* m_duplicateAct = nullptr;
    QAction* m_groupAct = nullptr;
    QAction* m_ungroupAct = nullptr;
    QAction* m_smoothAct = nullptr;
    QAction* m_selectAllAct = nullptr;
    QAction* m_rotateCwAct = nullptr;
    QAction* m_rotateCcwAct = nullptr;
    QAction* m_mirrorHorizontalAct = nullptr;
    QAction* m_mirrorVerticalAct = nullptr;

    QAction* m_viewModeAct = nullptr;
    QAction* m_brushModeAct = nullptr;
    QAction* m_editModeAct = nullptr;
    // 动画模式与播放/暂停：单字母 A 与空格。
    QAction* m_animationModeAct = nullptr;
    QAction* m_playPauseAct = nullptr;
    // 插入菜单里的“插入文字…”：不占模式位，触发即在光标处开内联输入。
    QAction* m_insertTextAct = nullptr;
    // 函数图元入口：插入菜单、主工具栏与全屏浮动条共用这一份动作（含快捷键）。
    QAction* m_insertFunctionAct = nullptr;
    QAction* m_fitAct = nullptr;
    QAction* m_zoomInAct = nullptr;
    QAction* m_zoomOutAct = nullptr;
    QAction* m_actualSizeAct = nullptr;
    // 视图菜单里的辅助网格开关，和「设置 → 画布」里的同名复选框共用 settings.showGrid。
    QAction* m_gridAct = nullptr;
    // F11 全屏开关：勾选态跟随实际窗口状态。
    QAction* m_fullScreenAct = nullptr;
    // 画布标签切换：视图菜单里的前后切换 / 关闭，以及 Ctrl+Shift+1..9 直跳。
    QAction* m_nextCanvasAct = nullptr;
    QAction* m_prevCanvasAct = nullptr;
    QAction* m_closeCanvasAct = nullptr;
    QList<QAction*> m_canvasNumberActs;

    QAction* m_replaceBgAct = nullptr;
    QAction* m_bgColorAct = nullptr;
    QAction* m_clearBgAct = nullptr;
    QAction* m_bgStretchAct = nullptr;
    QAction* m_bgFitAct = nullptr;
    QAction* m_bgTileAct = nullptr;
    QAction* m_settingsAct = nullptr;
    QAction* m_fillColorAct = nullptr;
    QAction* m_strokeColorAct = nullptr;

    QAction* m_aboutAct = nullptr;
    QAction* m_shortcutsAct = nullptr;
    QAction* m_aboutQtAct = nullptr;
    // 对齐动作（左 / 水平居中 / 右 / 上 / 垂直居中 / 下 / 水平等距 / 垂直等距）。
    QList<QAction*> m_alignActions;
    QToolButton* m_alignButton = nullptr;
    // 布尔运算动作（联合 / 组合 / 拆分 / 相交 / 相减）。
    QList<QAction*> m_boolActions;
    // 右键菜单「转换为」三项：扇形 / 弧线 / 角度线互换。
    QToolButton* m_boolButton = nullptr;

    QActionGroup* m_modeGroup = nullptr;
    QActionGroup* m_backgroundModeGroup = nullptr;
    QMenu* m_fileMenu = nullptr;
    // 插入菜单里的“描线样式”子菜单：样式变化时同步它的图标。
    QMenu* m_strokeStyleMenu = nullptr;
    QAction* m_boardSectionSeparator = nullptr;
    QMenu* m_shapeMenu = nullptr;
    QMenu* m_customShapeMenu = nullptr;
    CustomShapePanel* m_customShapePanel = nullptr;

    QToolButton* m_fillButton = nullptr;
    QToolButton* m_fillColorButton = nullptr;
    // 描线样式按钮（需求 1）：与填充样式按钮同构，弹出菜单列出 BorderStyles()。
    QToolButton* m_strokeStyleButton = nullptr;
    QToolButton* m_strokeColorButton = nullptr;
    QSpinBox* m_widthSpin = nullptr;
    // 菜单里的“描线宽度”是普通菜单项（需求 1）：触发后把焦点放到工具栏宽度输入框末尾。
    QAction* m_strokeWidthFocusAct = nullptr;
    // 描线样式动作与分组（需求 1/15）：卡片、菜单、工具栏、属性窗共用同一候选表。
    QList<QAction*> m_strokeStyleActions;
    QActionGroup* m_strokeStyleGroup = nullptr;
    // 填充样式动作与分组：顺序与 FillStyleMeta 注册表一致。
    QList<QAction*> m_fillStyleActions;
    QActionGroup* m_fillStyleGroup = nullptr;
    QDoubleSpinBox* m_smoothingSpin = nullptr;
    std::unique_ptr<CanvasBackgroundController> m_background;
    std::unique_ptr<DockPanelController> m_docks;
    std::unique_ptr<ShortcutController> m_shortcuts;
    std::unique_ptr<DocumentController> m_document;
    std::unique_ptr<ImportExportController> m_io;
    std::unique_ptr<StyleController> m_style;
    std::unique_ptr<ViewStatusController> m_viewStatus;
    std::unique_ptr<UiBuilderController> m_ui;
    std::unique_ptr<MainWindowEditActionsController> m_editActions;
    std::unique_ptr<MainWindowInsertController> m_insert;
    std::unique_ptr<MainWindowAppController> m_app;
    std::unique_ptr<FullScreenController> m_fullScreen;
    std::unique_ptr<CanvasTabsController> m_tabs;
    std::unique_ptr<AutoSaveService> m_autoSave;
    std::unique_ptr<AnimationPlaybackService> m_animation;
    // 进动画模式前的 ToolMode：退出时回到这里。
    ToolMode m_modeBeforeAnimation = ToolMode::EDIT;

    QLabel* m_hintLabel = nullptr;
    QLabel* m_modeBadge = nullptr;
    QLabel* m_zoomBadge = nullptr;
    QLabel* m_countBadge = nullptr;
};
