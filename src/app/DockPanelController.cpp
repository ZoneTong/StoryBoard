#include "app/DockPanelController.h"

#include "canvas/CanvasView.h"
#include "items/CanvasTypes.h"
#include "scene/CanvasScene.h"
#include "ui/mainwindow/MainWindow.h"
#include "ui/panels/layers/LayerPanel.h"
#include "ui/panels/properties/PropertiesPanel.h"
#include "ui/widgets/LayoutMetrics.h"

#include <QColor>
#include <QDockWidget>
#include <QEvent>
#include <QStatusBar>
#include <QTimer>
#include <QToolBar>

namespace {

// 全屏期两张悬浮卡与窗口边缘的距离、编辑面板顶部留白等度量统一在 LayoutMetrics 维护。
using LayoutMetrics::FULLSCREEN_LAYER_MIN_HEIGHT;
using LayoutMetrics::FULLSCREEN_LAYER_WIDTH;
using LayoutMetrics::FULLSCREEN_MARGIN;
using LayoutMetrics::FULLSCREEN_TOP_INSET;

// 悬浮卡是独立顶层窗口，move 设置的是客户区原点，这里按帧几何的差值挪两次收敛，
// 免得标题栏与边框宽高在不同平台下算法不同。
void AlignDockFrame(QDockWidget* dock, QPoint target)
{
    for (int pass = 0; pass < 2; ++pass) {
        const QPoint delta = target - dock->frameGeometry().topLeft();
        if (delta.isNull()) {
            break;
        }
        dock->move(dock->pos() + delta);
    }
}

} // namespace

DockPanelController::DockPanelController(MainWindow* window) : m_window(window)
{
    m_propertiesDockStateTimer = new QTimer(window);
    m_propertiesDockStateTimer->setSingleShot(true);
    m_propertiesDockStateTimer->setInterval(300);
    QObject::connect(m_propertiesDockStateTimer, &QTimer::timeout, window,
                     [this]() { RememberPropertiesPanelDockState(); });
}

void DockPanelController::CreateLayerDock()
{
    m_layerDock = new QDockWidget(MainWindow::tr("Layers"), m_window);
    m_layerDock->setObjectName(QStringLiteral("LayerDock"));
    m_layerDock->setAllowedAreas(Qt::LeftDockWidgetArea | Qt::RightDockWidgetArea);
    m_layerDock->setFeatures(QDockWidget::DockWidgetMovable | QDockWidget::DockWidgetFloatable |
                             QDockWidget::DockWidgetClosable);

    m_layerPanel = new LayerPanel(m_window->Scene(), m_layerDock);
    m_layerDock->setWidget(m_layerPanel);
    m_window->addDockWidget(Qt::RightDockWidgetArea, m_layerDock);
    // 图层卡放在右侧顶部，吃掉右侧剩余高度（不设上限），模式卡压在其下。
    m_layerDock->setMinimumHeight(LayoutMetrics::LAYER_DOCK_MIN_HEIGHT);

    QObject::connect(m_layerPanel, &LayerPanel::statusMessage, m_window,
                     [this](const QString& message) { m_window->statusBar()->showMessage(message, 3000); });
}

void DockPanelController::CreatePropertiesPanelDock()
{
    m_propertiesDock = new QDockWidget(MainWindow::tr("Edit panel"), m_window);
    m_propertiesDock->setObjectName(QStringLiteral("PropertiesPanelDock"));
    m_propertiesDock->setAllowedAreas(Qt::LeftDockWidgetArea | Qt::RightDockWidgetArea);
    m_propertiesDock->setFeatures(QDockWidget::DockWidgetMovable | QDockWidget::DockWidgetFloatable |
                                  QDockWidget::DockWidgetClosable);

    m_propertiesPanel = new PropertiesPanel(m_window->Scene(), m_propertiesDock);
    m_propertiesDock->setWidget(m_propertiesPanel);
    m_window->addDockWidget(Qt::LeftDockWidgetArea, m_propertiesDock);
    // 编辑面板固定在左侧，默认跟着主窗口可用高度伸展；只有窗口高度不足、
    // 内容放不下时才由面板内部的滚动区出现卷动轴，不再预先砍掉上限。
    m_propertiesDock->setMinimumHeight(240);
    // 宽度按内容算一次作为启动宽度；之后不随选中项增减自动变化，用户可手动拖拽调整。
    ApplyPropertiesPanelDockWidth(m_propertiesPanel->PreferredWidth(), true);

    QObject::connect(m_propertiesPanel, &PropertiesPanel::statusMessage, m_window,
                     [this](const QString& message) { m_window->statusBar()->showMessage(message, 3000); });
    // 卡片宽度只在启动时确定一次，选中变化不再联动，避免卡片来回跳动。
    // 画笔与描边共用同一套颜色 / 宽度：卡片里改描边后，之后画出的笔画立即沿用新值。
    QObject::connect(m_propertiesPanel, &PropertiesPanel::strokeColorPicked, m_window,
                     [this](const QColor& color) { m_window->SetBrushColor(color, true); });
    QObject::connect(m_propertiesPanel, &PropertiesPanel::borderWidthPicked, m_window,
                     [this](qreal width) { m_window->SetBrushWidthUi(qBound(1, qRound(width), 64)); });

    // 编辑面板默认停靠左侧并常驻显示；首次启动没有保存位置时由 applyDockLayout 固定到左侧。
    m_propertiesDock->setVisible(true);
    m_propertiesDock->installEventFilter(m_window);
    QObject::connect(m_propertiesDock, &QDockWidget::topLevelChanged, m_window, [this](bool floating) {
        if (!floating) {
            // 悬浮卡拖回主窗口后重新固定，恢复常驻显示。
            m_propertiesDock->setVisible(true);
        }
        // 停靠 / 悬浮切换后只约束宽度范围，保持用户当前宽度。
        ApplyPropertiesPanelDockWidth(
            m_propertiesPanel ? m_propertiesPanel->PreferredWidth() : m_propertiesDock->minimumWidth(), false);
        SchedulePropertiesPanelDockStateSave();
    });
    QObject::connect(m_propertiesDock, &QDockWidget::dockLocationChanged, m_window,
                     [this](Qt::DockWidgetArea) { SchedulePropertiesPanelDockStateSave(); });
}

void DockPanelController::SetScene(CanvasScene* scene)
{
    if (m_layerPanel) {
        m_layerPanel->SetScene(scene);
    }
    if (m_propertiesPanel) {
        m_propertiesPanel->SetScene(scene);
    }
}

void DockPanelController::UpdateViewModeTitle()
{
    if (!m_viewModeDock) {
        return;
    }
    const ToolMode mode = m_window->View() ? m_window->View()->mode() : ToolMode::VIEW;
    m_viewModeDock->setWindowTitle(ToolModeName(mode));
}

void DockPanelController::CreateViewModeDock()
{
    // 卡片标题在构造时取当前模式，之后随模式切换刷新，不再固定写死「查看模式」。
    const ToolMode initialMode = m_window->View() ? m_window->View()->mode() : ToolMode::VIEW;
    m_viewModeDock = new QDockWidget(ToolModeName(initialMode), m_window);
    m_viewModeDock->setObjectName(QStringLiteral("ViewModeDock"));
    m_viewModeDock->setAllowedAreas(Qt::LeftDockWidgetArea | Qt::RightDockWidgetArea);
    // 不提供关闭按钮，避免用户误关后没有入口重新打开模式卡。
    m_viewModeDock->setFeatures(QDockWidget::DockWidgetMovable | QDockWidget::DockWidgetFloatable);
    m_window->addDockWidget(Qt::RightDockWidgetArea, m_viewModeDock);
    m_viewModeDock->setMinimumHeight(90);
    m_viewModeDock->setMaximumHeight(130);
}

void DockPanelController::AttachViewModeToolBar()
{
    if (!m_viewModeDock) {
        return;
    }
    auto* modeBar = m_window->findChild<QToolBar*>(QStringLiteral("ModeToolBar"));
    if (!modeBar) {
        return;
    }
    // 模式栏原先由 UiBuilderController 建在左侧工具条；这里把它从工具条区域摘下，
    // 作为右上卡片的唯一内容，保留原动作、图标和翻译，不改动大文件的构建。
    m_window->removeToolBar(modeBar);
    modeBar->setOrientation(Qt::Horizontal);
    m_viewModeDock->setWidget(modeBar);
}

QStringList DockPanelController::CurrentDockOrder() const
{
    if (!m_viewModeDock || !m_layerDock) {
        return {};
    }
    // 右侧两张卡都显示时按实际上下位置排序；否则沿用上一次记录，
    // 避免其中一张被隐藏时无法判断位置而把顺序写丢。
    if (m_window->dockWidgetArea(m_viewModeDock) != Qt::RightDockWidgetArea ||
        m_window->dockWidgetArea(m_layerDock) != Qt::RightDockWidgetArea || !m_viewModeDock->isVisible() ||
        !m_layerDock->isVisible()) {
        return m_dockOrder;
    }
    const int viewTop = m_viewModeDock->mapTo(m_window, QPoint(0, 0)).y();
    const int layerTop = m_layerDock->mapTo(m_window, QPoint(0, 0)).y();
    if (viewTop == layerTop) {
        return m_dockOrder;
    }
    QStringList order;
    if (viewTop < layerTop) {
        order << QStringLiteral("ViewModeDock") << QStringLiteral("LayerDock");
    } else {
        order << QStringLiteral("LayerDock") << QStringLiteral("ViewModeDock");
    }
    return order;
}

void DockPanelController::ApplyDockLayout()
{
    if (!m_viewModeDock || !m_layerDock || !m_propertiesDock) {
        return;
    }
    m_applyingDockLayout = true;

    // 默认图层卡在上、视图模式卡在下；用户拖拽调整过则按设置文件恢复右侧顺序。
    QStringList order;
    for (const QString& name : m_window->Settings().dockOrder) {
        if ((name == QStringLiteral("ViewModeDock") || name == QStringLiteral("LayerDock")) && !order.contains(name)) {
            order.append(name);
        }
    }
    // 图层卡固定在右上，模式卡压在它下面。老默认顺序（模式卡在上）视为未设置，
    // 直接迁到新顺序，否则旧设置会让用户永远看不到这次调整。
    if (order == QStringList{QStringLiteral("ViewModeDock"), QStringLiteral("LayerDock")}) {
        order = {QStringLiteral("LayerDock"), QStringLiteral("ViewModeDock")};
    }
    if (order.size() != 2) {
        order = {QStringLiteral("LayerDock"), QStringLiteral("ViewModeDock")};
    }
    m_dockOrder = order;
    m_window->Settings().dockOrder = order;

    QDockWidget* first = order.first() == QStringLiteral("ViewModeDock") ? m_viewModeDock : m_layerDock;
    QDockWidget* second = first == m_viewModeDock ? m_layerDock : m_viewModeDock;

    // 编辑面板由 restorePropertiesPanelDockState 按设置恢复：首次启动没有保存位置时停靠左侧。
    m_window->removeDockWidget(m_propertiesDock);
    m_window->removeDockWidget(m_viewModeDock);
    m_window->removeDockWidget(m_layerDock);
    m_window->addDockWidget(Qt::RightDockWidgetArea, first);
    m_window->addDockWidget(Qt::RightDockWidgetArea, second);
    SplitRightDocks(order);
    QTimer::singleShot(0, m_window, [this]() {
        // 窗口显示后再定一次初始高度：构造阶段窗口还没有实际尺寸，切分比例会失真。
        // 图层卡在右上吃掉剩余高度，模式卡在下面保持紧凑。
        m_window->resizeDocks({m_layerDock, m_viewModeDock}, {1000, 100}, Qt::Vertical);
    });

    // 拖动标题栏调整右侧卡片相对顺序时记录新顺序（同一区域内换位不会有位置信号，
    // 用移动事件兜底，延迟到本轮布局结束后再读实际坐标）。
    m_viewModeDock->installEventFilter(m_window);
    m_layerDock->installEventFilter(m_window);
    QObject::connect(m_viewModeDock, &QDockWidget::dockLocationChanged, m_window, [this](Qt::DockWidgetArea) {
        QTimer::singleShot(0, m_window, [this]() { RememberDockOrder(); });
    });
    QObject::connect(m_layerDock, &QDockWidget::dockLocationChanged, m_window, [this](Qt::DockWidgetArea) {
        QTimer::singleShot(0, m_window, [this]() { RememberDockOrder(); });
    });

    m_viewModeDock->setVisible(true);
    m_layerDock->setVisible(true);

    // 编辑面板：首次启动固定左侧；之后按设置恢复停靠侧或悬浮位置。
    RestorePropertiesPanelDockState();

    m_applyingDockLayout = false;
}

void DockPanelController::SplitRightDocks(const QStringList& order)
{
    if (!m_window || !m_viewModeDock || !m_layerDock) {
        return;
    }
    QStringList resolved = order;
    if (resolved.size() != 2 || !resolved.contains(QStringLiteral("ViewModeDock")) ||
        !resolved.contains(QStringLiteral("LayerDock"))) {
        resolved = {QStringLiteral("LayerDock"), QStringLiteral("ViewModeDock")};
    }
    QDockWidget* first = resolved.first() == QStringLiteral("ViewModeDock") ? m_viewModeDock : m_layerDock;
    QDockWidget* second = first == m_viewModeDock ? m_layerDock : m_viewModeDock;
    m_window->splitDockWidget(first, second, Qt::Vertical);
    // 右上图层卡吃掉剩余高度（不再限高），其下模式卡保持紧凑。
    m_window->resizeDocks({m_layerDock, m_viewModeDock}, {1000, 100}, Qt::Vertical);
}

void DockPanelController::ApplyPropertiesPanelDockWidth(int width, bool resizeNow)
{
    if (!m_propertiesDock || !m_propertiesPanel) {
        return;
    }
    // 宽度只在启动时按内容确定一次；之后保留用户手动拖拽的结果，只约束上下限。
    const int bounded =
        qBound(LayoutMetrics::PROPERTIES_DOCK_MIN_WIDTH, width, LayoutMetrics::PROPERTIES_DOCK_MAX_WIDTH);
    m_propertiesDock->setMinimumWidth(LayoutMetrics::PROPERTIES_DOCK_MIN_WIDTH);
    m_propertiesDock->setMaximumWidth(LayoutMetrics::PROPERTIES_DOCK_MAX_WIDTH);
    if (!resizeNow) {
        return;
    }
    if (m_propertiesDock->isFloating()) {
        if (m_propertiesDock->width() < bounded) {
            m_propertiesDock->resize(bounded, m_propertiesDock->height());
        }
        return;
    }
    if (m_propertiesDock->width() != bounded) {
        m_window->resizeDocks({m_propertiesDock}, {bounded}, Qt::Horizontal);
    }
}

void DockPanelController::RestorePropertiesPanelDockState()
{
    if (!m_propertiesDock) {
        return;
    }
    const AppSettings& settings = m_window->Settings();
    const bool saved = settings.propertiesDockStateSaved;
    const bool floating = saved && settings.propertiesDockFloating;
    const Qt::DockWidgetArea area = saved && settings.propertiesDockArea == QLatin1String("right")
                                        ? Qt::RightDockWidgetArea
                                        : Qt::LeftDockWidgetArea;

    // 先固定回停靠区，再决定是否摘成悬浮窗口；首次没有保存记录时这就是最终状态。
    m_propertiesDock->setFloating(false);
    m_window->addDockWidget(area, m_propertiesDock);

    if (!floating) {
        m_propertiesDock->setVisible(true);
        ApplyPropertiesPanelDockWidth(
            m_propertiesPanel ? m_propertiesPanel->PreferredWidth() : m_propertiesDock->width(), false);
        return;
    }

    m_propertiesDock->setFloating(true);
    const bool geometryRestored = !settings.propertiesDockGeometry.isEmpty() &&
                                  m_propertiesDock->restoreGeometry(settings.propertiesDockGeometry);
    // 恢复的悬浮几何只做宽度范围约束，保留用户上次的宽度。
    ApplyPropertiesPanelDockWidth(m_propertiesPanel ? m_propertiesPanel->PreferredWidth() : m_propertiesDock->width(),
                                  false);
    QTimer::singleShot(0, m_window, [this, geometryRestored]() {
        if (!m_propertiesDock || !m_propertiesDock->isFloating() || geometryRestored) {
            return;
        }
        // 没有可用的悬浮几何时落在画布左上角，尺寸限制在卡片自身区间。
        const QRect frame = m_window->frameGeometry();
        const int width = qBound(LayoutMetrics::PROPERTIES_DOCK_MIN_WIDTH, frame.width() / 4,
                                 LayoutMetrics::PROPERTIES_DOCK_MAX_WIDTH);
        const int height = qBound(LayoutMetrics::PROPERTIES_DOCK_MIN_HEIGHT,
                                  frame.height() - LayoutMetrics::PROPERTIES_DOCK_HEIGHT_CLEARANCE,
                                  LayoutMetrics::PROPERTIES_DOCK_MAX_HEIGHT);
        m_propertiesDock->resize(width, height);
        m_propertiesDock->move(frame.left() + LayoutMetrics::PROPERTIES_DOCK_OFFSET_X,
                               frame.top() + LayoutMetrics::PROPERTIES_DOCK_OFFSET_Y);
    });
    m_propertiesDock->setVisible(true);
    UpdatePropertiesPanelDockVisibility();
}

void DockPanelController::RememberPropertiesPanelDockState()
{
    if (!m_propertiesDock || m_applyingDockLayout || m_fullScreenLayout) {
        return;
    }
    AppSettings& settings = m_window->Settings();
    settings.propertiesDockStateSaved = true;
    settings.propertiesDockFloating = m_propertiesDock->isFloating();
    settings.propertiesDockArea = m_window->dockWidgetArea(m_propertiesDock) == Qt::RightDockWidgetArea
                                      ? QStringLiteral("right")
                                      : QStringLiteral("left");
    settings.propertiesDockGeometry = m_propertiesDock->saveGeometry();
    settings.Save();
}

void DockPanelController::SchedulePropertiesPanelDockStateSave()
{
    if (!m_propertiesDockStateTimer || m_applyingDockLayout || m_fullScreenLayout) {
        return;
    }
    m_propertiesDockStateTimer->start();
}

void DockPanelController::RememberDockOrder()
{
    if (m_applyingDockLayout || m_fullScreenLayout || !m_layerDock || !m_propertiesDock) {
        return;
    }
    const QStringList order = CurrentDockOrder();
    if (order.isEmpty() || order == m_dockOrder) {
        return;
    }
    m_dockOrder = order;
    m_window->Settings().dockOrder = order;
    m_window->Settings().Save();
}

void DockPanelController::HandleMoveEvent(QObject* watched, QEvent* event)
{
    if (m_fullScreenLayout) {
        // 全屏期两张卡是临时悬浮窗，拖动 / 缩放都不该改写用户的停靠设置。
        return;
    }
    if ((watched == m_viewModeDock || watched == m_layerDock) && event->type() == QEvent::Move) {
        // 卡片被拖到新位置后，等布局稳定再读上下关系并落盘。
        QTimer::singleShot(0, m_window, [this]() { RememberDockOrder(); });
    } else if (watched == m_propertiesDock && (event->type() == QEvent::Move || event->type() == QEvent::Resize) &&
               m_propertiesDock->isFloating()) {
        // 悬浮卡拖动或缩放后延迟保存位置，避免拖动期间反复写文件。
        SchedulePropertiesPanelDockStateSave();
    }
}

void DockPanelController::UpdatePropertiesPanelDockVisibility()
{
    if (!m_propertiesDock || !m_window->Scene() || !m_window->View()) {
        return;
    }
    // 停靠在主窗口里时卡片常驻，选中状态变化不动整张卡片；
    // 只有悬浮窗口才跟随选中状态：有选中显示、清空选中隐藏。
    if (!m_propertiesDock->isFloating()) {
        return;
    }
    // 没选中但有动画（放映前最常见）时动画卡仍要可见；动画模式下必显。
    const bool hasSelection = !m_window->Scene()->SelectedCanvasItems().isEmpty();
    const bool visible = hasSelection || m_window->Scene()->HasAnimation() || m_window->IsAnimationMode();
    if (m_propertiesDock->isVisible() != visible) {
        m_propertiesDock->setVisible(visible);
    }
}

void DockPanelController::EnterFullScreenLayout()
{
    if (m_fullScreenLayout || !m_propertiesDock || !m_layerDock) {
        return;
    }
    m_fullScreenLayout = true;
    // 摘卡过程中会连续触发移动 / 停靠信号；整段布局不落盘，否则全屏几何会被当成
    // 用户布局写进设置文件，退出后反而按错误位置还原。
    m_applyingDockLayout = true;

    m_propertiesFloatingBefore = m_propertiesDock->isFloating();
    m_propertiesAreaBefore = m_window->dockWidgetArea(m_propertiesDock);
    m_propertiesGeometryBefore = m_propertiesDock->isFloating() ? m_propertiesDock->saveGeometry() : QByteArray();
    m_propertiesVisibleBefore = m_propertiesDock->isVisible();
    m_layerFloatingBefore = m_layerDock->isFloating();
    m_layerAreaBefore = m_window->dockWidgetArea(m_layerDock);
    m_layerGeometryBefore = m_layerDock->isFloating() ? m_layerDock->saveGeometry() : QByteArray();
    m_layerVisibleBefore = m_layerDock->isVisible();

    m_propertiesDock->setFloating(true);
    m_layerDock->setFloating(true);
    PlaceFullScreenPanels();
    m_layerDock->setVisible(m_layerVisibleBefore);
    m_propertiesDock->setVisible(m_propertiesVisibleBefore);
    // 编辑面板在全屏里跟随选中显隐；图层卡常驻右上角。
    UpdatePropertiesPanelDockVisibility();
    if (m_layerDock->isVisible()) {
        m_layerDock->raise();
    }
    if (m_propertiesDock->isVisible()) {
        m_propertiesDock->raise();
    }
}

void DockPanelController::PlaceFullScreenPanels()
{
    if (!m_fullScreenLayout || !m_window || !m_propertiesDock || !m_layerDock) {
        return;
    }
    const QRect frame = m_window->frameGeometry();
    if (!frame.isValid() || frame.width() < LayoutMetrics::DOCK_MIN_FRAME_DIMENSION ||
        frame.height() < LayoutMetrics::DOCK_MIN_FRAME_DIMENSION) {
        return;
    }
    const int margin = FULLSCREEN_MARGIN;

    // 编辑面板贴左侧、顶部让开悬浮工具栏，高度吃到窗口底部留白之前。
    const int propertiesWidth =
        qBound(LayoutMetrics::PROPERTIES_DOCK_MIN_WIDTH,
               m_propertiesPanel ? m_propertiesPanel->PreferredWidth() : m_propertiesDock->width(),
               LayoutMetrics::PROPERTIES_DOCK_MAX_WIDTH);
    const int propertiesTop = frame.top() + FULLSCREEN_TOP_INSET;
    const int propertiesHeight =
        qMax(LayoutMetrics::PROPERTIES_DOCK_MIN_HEIGHT, frame.bottom() - margin - propertiesTop);
    m_propertiesDock->resize(propertiesWidth, propertiesHeight);
    AlignDockFrame(m_propertiesDock, QPoint(frame.left() + margin, propertiesTop));

    // 图层卡贴右上角，与编辑面板同一顶线并吃到窗口底部留白之前；不再压矮。
    const int layerTop = propertiesTop;
    const int layerHeight = qMax(FULLSCREEN_LAYER_MIN_HEIGHT, frame.bottom() - margin - layerTop + 1);
    const int layerWidth = qMax(FULLSCREEN_LAYER_WIDTH, m_layerDock->minimumWidth());
    m_layerDock->resize(layerWidth, layerHeight);
    const QSize layerFrame = m_layerDock->frameGeometry().size();
    AlignDockFrame(m_layerDock, QPoint(frame.right() - margin - layerFrame.width() + 1, layerTop));
}

void DockPanelController::ExitFullScreenLayout()
{
    if (!m_fullScreenLayout || !m_propertiesDock || !m_layerDock) {
        return;
    }
    m_fullScreenLayout = false;

    // 先回停靠形态，再按进入前的快照恢复悬浮几何与可见性。
    m_propertiesDock->setFloating(false);
    m_window->addDockWidget(m_propertiesAreaBefore, m_propertiesDock);
    m_layerDock->setFloating(false);
    m_window->addDockWidget(m_layerAreaBefore, m_layerDock);
    SplitRightDocks(m_dockOrder);

    if (m_propertiesFloatingBefore) {
        m_propertiesDock->setFloating(true);
        if (!m_propertiesGeometryBefore.isEmpty()) {
            m_propertiesDock->restoreGeometry(m_propertiesGeometryBefore);
        }
    }
    if (m_layerFloatingBefore) {
        m_layerDock->setFloating(true);
        if (!m_layerGeometryBefore.isEmpty()) {
            m_layerDock->restoreGeometry(m_layerGeometryBefore);
        }
    }
    m_layerDock->setVisible(m_layerVisibleBefore);
    m_propertiesDock->setVisible(m_propertiesVisibleBefore);
    ApplyPropertiesPanelDockWidth(m_propertiesPanel ? m_propertiesPanel->PreferredWidth() : m_propertiesDock->width(),
                                  false);

    // 布局稳定后再解除抑制：期间的移动 / 停靠信号都不该写进设置文件。
    m_propertiesGeometryBefore.clear();
    m_layerGeometryBefore.clear();
    m_applyingDockLayout = false;
    UpdatePropertiesPanelDockVisibility();
}
