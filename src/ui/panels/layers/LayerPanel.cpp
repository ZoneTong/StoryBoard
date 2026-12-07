#include "ui/panels/layers/LayerPanel.h"

#include "app/I18n.h"
#include "items/CanvasItem.h"
#include "scene/CanvasScene.h"
#include "ui/panels/layers/LayerActions.h"
#include "ui/panels/layers/LayerGroupRow.h"
#include "ui/panels/layers/LayerPanelView.h"
#include "ui/panels/layers/LayerRow.h"

#include <QCheckBox>
#include <QDropEvent>
#include <QEvent>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QScrollBar>
#include <QSignalBlocker>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

namespace {

QToolButton* MakeLayerButton(QWidget* parent, const QString& text, const QString& tip)
{
    auto* button = new QToolButton(parent);
    button->setObjectName(QStringLiteral("LayerToolButton"));
    button->setText(text);
    button->setToolTip(tip);
    button->setFixedSize(32, 27);
    return button;
}

} // namespace

LayerPanel::LayerPanel(CanvasScene* scene, QWidget* parent) : QWidget(parent), m_scene(scene)
{
    setObjectName(QStringLiteral("LayerPanel"));
    setMinimumWidth(228);

    m_actions = new LayerActions(m_scene, this);
    connect(m_actions, &LayerActions::statusMessage, this, &LayerPanel::statusMessage);
    connect(m_actions, &LayerActions::refreshRequested, this, &LayerPanel::ScheduleRefresh);

    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(10, 10, 10, 10);
    layout->setSpacing(7);

    auto* caption = new QLabel(tr("Top layer first · multi-select"), this);
    caption->setObjectName(QStringLiteral("LayerCaption"));
    layout->addWidget(caption);

    auto* header = new QWidget(this);
    header->setObjectName(QStringLiteral("LayerHeader"));
    auto* headerLayout = new QHBoxLayout(header);
    headerLayout->setContentsMargins(4, 0, 4, 0);
    headerLayout->setSpacing(5);

    m_allVisibleBox = new QCheckBox(header);
    m_allVisibleBox->setObjectName(QStringLiteral("LayerVisibleAllBox"));
    m_allVisibleBox->setTristate(true);
    m_allVisibleBox->setFocusPolicy(Qt::NoFocus);
    m_allVisibleBox->setToolTip(tr("Show or hide all layers"));
    headerLayout->addWidget(m_allVisibleBox);

    auto* nameHeader = new QLabel(tr("Layer"), header);
    nameHeader->setObjectName(QStringLiteral("LayerNameHeader"));
    headerLayout->addWidget(nameHeader, 1);

    auto* lockHeader = new QLabel(tr("Lock"), header);
    lockHeader->setObjectName(QStringLiteral("LayerLockHeader"));
    lockHeader->setFixedWidth(30);
    lockHeader->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    headerLayout->addWidget(lockHeader);
    header->setFixedHeight(22);
    layout->addWidget(header);

    m_list = new QListWidget(this);
    m_list->setObjectName(QStringLiteral("LayerList"));
    m_list->setSelectionMode(QAbstractItemView::ExtendedSelection);
    m_list->setFocusPolicy(Qt::StrongFocus);
    m_list->setVerticalScrollMode(QAbstractItemView::ScrollPerPixel);
    // 图层行内部拖拽排序；组行 / 背景行不可拖动，拖拽由场景命令落撤销（§8.1）。
    m_list->setDragDropMode(QAbstractItemView::InternalMove);
    m_list->viewport()->installEventFilter(this);
    layout->addWidget(m_list, 1);

    auto* buttonRow = new QHBoxLayout;
    buttonRow->setSpacing(5);
    m_addButton = MakeLayerButton(this, QStringLiteral("+"), tr("New layer (placed on top)"));
    m_removeButton = MakeLayerButton(this, QStringLiteral("−"), tr("Delete the selected empty layers (multi-select)"));
    m_upButton = MakeLayerButton(this, QStringLiteral("↑"), tr("Move the current layer up one step"));
    m_downButton = MakeLayerButton(this, QStringLiteral("↓"), tr("Move the current layer down one step"));
    buttonRow->addWidget(m_addButton);
    buttonRow->addWidget(m_removeButton);
    buttonRow->addStretch(1);
    buttonRow->addWidget(m_upButton);
    buttonRow->addWidget(m_downButton);
    layout->addLayout(buttonRow);

    // 按组显示：默认关，图层下平铺整层图元（按层内高度降序）；勾选后才出组行。
    m_groupByGroupBox = new QCheckBox(tr("Show by group"), this);
    m_groupByGroupBox->setObjectName(QStringLiteral("LayerGroupModeBox"));
    m_groupByGroupBox->setToolTip(tr("Show group names first, then ungrouped items"));
    layout->addWidget(m_groupByGroupBox);

    m_summaryLabel = new QLabel(this);
    m_summaryLabel->setObjectName(QStringLiteral("LayerHint"));
    m_summaryLabel->setWordWrap(true);
    layout->addWidget(m_summaryLabel);

    m_view = new LayerPanelView(m_scene, m_list, m_allVisibleBox, m_addButton, m_removeButton, m_upButton, m_downButton,
                                m_summaryLabel);

    connect(m_list, &QListWidget::itemSelectionChanged, this, &LayerPanel::ActivateCurrentLayer);
    connect(m_list, &QListWidget::itemSelectionChanged, this, [this]() { m_view->RefreshRowStyles(); });
    // 放在 ActivateCurrentLayer 之后：图元行点击时前者只会清 preferred，最终口径由这里统一落。
    connect(m_list, &QListWidget::itemSelectionChanged, this, &LayerPanel::OnSelectionChanged);
    connect(m_list, &QListWidget::itemClicked, this, &LayerPanel::OnRowClicked);
    connect(m_groupByGroupBox, &QCheckBox::toggled, this, &LayerPanel::ScheduleRefresh);
    connect(m_allVisibleBox, &QCheckBox::clicked, this, [this]() {
        bool allVisible = true;
        const QList<CanvasLayer> layers = m_scene->Layers();
        for (const CanvasLayer& layer : layers) {
            if (!layer.visible) {
                allVisible = false;
                break;
            }
        }
        m_actions->SetAllLayersVisible(!allVisible);
    });
    connect(m_addButton, &QToolButton::clicked, this, [this]() { m_actions->AddLayer(); });
    connect(m_removeButton, &QToolButton::clicked, this, &LayerPanel::RemoveSelectedLayers);
    connect(m_upButton, &QToolButton::clicked, this, [this]() { m_actions->MoveLayer(1); });
    connect(m_downButton, &QToolButton::clicked, this, [this]() { m_actions->MoveLayer(-1); });

    ConnectScene();
    Refresh();
}

void LayerPanel::SetScene(CanvasScene* scene)
{
    if (scene == m_scene) {
        return;
    }
    if (m_scene) {
        disconnect(m_scene, nullptr, this, nullptr);
    }
    // 图元级连接不属于场景信号，得按图元逐个断开：否则旧会话的图元会一直回调本面板。
    for (const QPointer<CanvasItem>& item : std::as_const(m_connectedItems)) {
        if (item) {
            disconnect(item, &CanvasItem::PresentationChanged, this, &LayerPanel::ScheduleRefresh);
        }
    }
    m_connectedItems.clear();
    m_scene = scene;
    if (m_actions) {
        m_actions->SetScene(scene);
    }
    if (m_view) {
        m_view->SetScene(scene);
    }
    ConnectScene();
    Refresh();
    SyncActiveLayer();
    SyncSceneSelection();
}

void LayerPanel::ConnectScene()
{
    if (!m_scene) {
        return;
    }
    // 场景信号可能来自行内控件自己的信号栈（勾选框、锁定按钮），直接 refresh
    // 会在 emit 者还被使用时销毁它，所以统一延后到下一个事件循环。
    connect(m_scene, &CanvasScene::layersChanged, this, &LayerPanel::ScheduleRefresh);
    connect(m_scene, &CanvasScene::contentChanged, this, &LayerPanel::ScheduleRefresh);
    connect(m_scene, &CanvasScene::activeLayerChanged, this, &LayerPanel::SyncActiveLayer);
    // 模式决定图元行能否选中（只有编辑模式），切换后重建行标志。
    connect(m_scene, &CanvasScene::modeChanged, this, &LayerPanel::ScheduleRefresh);
    // 全选 / 框选一次动上千件时，逐次 selectionChanged 都重排一次行状态是平方级；
    // 场景处于批量刷新时就只记一笔，等批量收尾再同步一次。
    connect(m_scene, &QGraphicsScene::selectionChanged, this, [this]() {
        if (m_scene && m_scene->IsDeferringUpdates()) {
            m_selectionSyncPending = true;
            return;
        }
        m_selectionSyncPending = false;
        SyncSceneSelection();
    });
    connect(m_scene, &CanvasScene::DeferredUpdatesFinished, this, [this]() {
        if (!m_selectionSyncPending) {
            return;
        }
        m_selectionSyncPending = false;
        SyncSceneSelection();
    });
}

LayerRow* LayerPanel::CreateRow(const CanvasLayer& layer, int index, int itemCount)
{
    auto* row = new LayerRow(layer, index, itemCount);
    connect(row, &LayerRow::visibilityToggled, this, [this](int layerId, bool visible) {
        if (!m_refreshing) {
            m_actions->SetLayerVisible(layerId, visible);
        }
    });
    connect(row, &LayerRow::lockToggled, this, [this](int layerId, bool locked) {
        if (!m_refreshing) {
            m_actions->SetLayerLocked(layerId, locked);
        }
    });
    connect(row, &LayerRow::renameRequested, this, [this](int layerId) { m_actions->RenameLayer(this, layerId); });
    return row;
}

QListWidgetItem* LayerPanel::CreateGroupRow(const LayerTreeRow& spec)
{
    const int groupId = spec.groupId;
    const QString name = m_scene->GroupName(groupId);
    auto* row = new QListWidgetItem(m_list);
    row->setData(Qt::UserRole, groupId);
    row->setData(ROLE_ROW_TYPE, ROW_GROUP);
    row->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable);
    row->setSizeHint(QSize(0, 28));
    row->setToolTip(tr("Group “%1” · %2 items").arg(name).arg(spec.memberCount));

    auto* groupRow = new LayerGroupRow(groupId, name, spec.memberCount, spec.depth);
    connect(groupRow, &LayerGroupRow::renameRequested, this, [this](int id) { RenameGroup(id); });
    m_list->setItemWidget(row, groupRow);
    return row;
}

QListWidgetItem* LayerPanel::CreateItemRow(const LayerTreeRow& spec)
{
    CanvasItem* item = spec.item;
    if (!item) {
        return nullptr;
    }

    auto* row = new QListWidgetItem(m_list);
    // 图元行不占 UserRole 的 id 空间：测试与面板都靠 “ROLE_ROW_TYPE + -1” 区分图层 / 组行。
    row->setData(Qt::UserRole, -1);
    row->setData(ROLE_ROW_TYPE, ROW_ITEM);
    const CanvasLayer layer = m_scene->layer(item->LayerId());
    const bool layerReady = layer.visible && !layer.locked;
    Qt::ItemFlags flags = Qt::ItemIsEnabled;
    if (!layerReady) {
        // 隐藏 / 锁定图层里的图元不可编辑，按禁用行显示（QSS 的 item:disabled 灰）。
        flags = Qt::ItemFlags();
    } else if (m_scene->mode() == ToolMode::EDIT) {
        flags |= Qt::ItemIsSelectable;
    }
    row->setFlags(flags);
    row->setSizeHint(QSize(0, 24));
    row->setText(LayerTreeModel::IndentText(spec.depth) + item->Name());
    row->setToolTip(tr("%1 · height %2").arg(item->Name()).arg(item->ZOrder()));

    m_itemRows.insert(row, QPointer<CanvasItem>(item));
    // 名称 / 图层 / 高度改写不走 contentChanged，直接按图元信号合并刷新。
    connect(item, &CanvasItem::PresentationChanged, this, &LayerPanel::ScheduleRefresh, Qt::UniqueConnection);
    if (!m_connectedItems.contains(item)) {
        m_connectedItems.append(item);
    }
    return row;
}

void LayerPanel::OnRowClicked(QListWidgetItem* item)
{
    if (!item || m_refreshing) {
        return;
    }
    if (item->data(ROLE_ROW_TYPE).toInt() != ROW_GROUP) {
        return;
    }
    const int groupId = item->data(Qt::UserRole).toInt();
    // 点组行只选中整组，不切换当前图层（§7.9）。
    m_scene->SelectGroupById(groupId);
}

void LayerPanel::RenameGroup(int groupId)
{
    if (!m_scene || groupId <= 0) {
        return;
    }

    const QString current = m_scene->GroupName(groupId);
    bool ok = false;
    const QString name =
        QInputDialog::getText(this, tr("Rename group"), tr("Group name"), QLineEdit::Normal, current, &ok);
    if (!ok) {
        return;
    }

    const QString trimmed = name.trimmed();
    if (trimmed.isEmpty()) {
        QMessageBox::information(this, tr("Rename group"), tr("Group name cannot be empty."));
        return;
    }
    if (m_scene->RenameGroupWithUndo(groupId, trimmed)) {
        emit statusMessage(tr("Group renamed to “%1”").arg(trimmed));
        ScheduleRefresh();
    } else {
        QMessageBox::information(this, tr("Rename group"), tr("Group name is empty or already in use."));
    }
}

bool LayerPanel::eventFilter(QObject* watched, QEvent* event)
{
    if (watched == m_list->viewport() && event->type() == QEvent::Drop) {
        return HandleLayerDrop(static_cast<QDropEvent*>(event));
    }
    return QWidget::eventFilter(watched, event);
}

int LayerPanel::OwnerLayerRow(int row) const
{
    for (int candidate = row; candidate >= 0; --candidate) {
        QListWidgetItem* entry = m_list->item(candidate);
        if (entry && entry->data(ROLE_ROW_TYPE).toInt() == ROW_LAYER) {
            return candidate;
        }
    }
    return -1;
}

bool LayerPanel::HandleLayerDrop(QDropEvent* event)
{
    if (!m_scene || m_refreshing) {
        return false;
    }

    QListWidgetItem* source = m_list->currentItem();
    if (!source || source->data(ROLE_ROW_TYPE).toInt() != ROW_LAYER) {
        event->ignore();
        return true;
    }
    const int sourceId = source->data(Qt::UserRole).toInt();
    if (sourceId <= CanvasScene::BackgroundLayerId) {
        event->ignore();
        return true;
    }

    int targetRow = m_list->indexAt(event->position().toPoint()).row();
    if (targetRow < 0) {
        event->ignore();
        return true;
    }
    targetRow = OwnerLayerRow(targetRow);
    QListWidgetItem* target = targetRow >= 0 ? m_list->item(targetRow) : nullptr;
    if (!target || target->data(ROLE_ROW_TYPE).toInt() != ROW_LAYER) {
        event->ignore();
        return true;
    }
    const int targetId = target->data(Qt::UserRole).toInt();
    // 背景层不能作为拖拽目标。
    if (targetId <= CanvasScene::BackgroundLayerId) {
        event->ignore();
        return true;
    }

    const int sourceIndex = m_scene->LayerIndex(sourceId);
    const int targetIndex = m_scene->LayerIndex(targetId);
    if (sourceIndex < 0 || targetIndex < 0 || sourceIndex == targetIndex) {
        event->ignore();
        return true;
    }

    if (m_scene->MoveLayerToIndexWithUndo(sourceId, targetIndex)) {
        event->accept();
        return true;
    }
    event->ignore();
    return true;
}

QList<int> LayerPanel::SelectedLayerIds() const
{
    return m_view->SelectedLayerIds();
}

void LayerPanel::ScheduleRefresh()
{
    if (m_refreshPending) {
        return;
    }
    m_refreshPending = true;
    QTimer::singleShot(0, this, [this]() {
        m_refreshPending = false;
        Refresh();
    });
}

void LayerPanel::Refresh()
{
    if (!m_scene || m_refreshing) {
        return;
    }

    m_refreshing = true;
    const QSignalBlocker blocker(m_list);
    const int scroll = m_list->verticalScrollBar()->value();
    const QList<int> previouslySelected = SelectedLayerIds();
    const int activeId = m_scene->ActiveLayerId();
    const int previousCurrent = m_view->CurrentLayerId();

    m_itemRows.clear();
    m_list->clear();

    // 列表顶部是最高层；背景固定在最后一行且不可选中。
    const bool grouped = m_groupByGroupBox && m_groupByGroupBox->isChecked();
    const QHash<int, QList<LayerTreeRow>> rowsByLayer = LayerTreeModel::BuildAll(m_scene, grouped);
    const QList<CanvasLayer> layers = m_scene->Layers();
    for (int i = layers.size() - 1; i >= 1; --i) {
        const CanvasLayer layer = layers.at(i);
        const QList<LayerTreeRow> rows = rowsByLayer.value(layer.id);
        int count = 0;
        for (const LayerTreeRow& entry : rows) {
            if (entry.kind == LayerTreeRow::ITEM) {
                ++count;
            }
        }
        auto* row = new QListWidgetItem(m_list);
        row->setData(Qt::UserRole, layer.id);
        row->setData(ROLE_ROW_TYPE, ROW_LAYER);
        row->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsDragEnabled);
        row->setSizeHint(QSize(0, 30));
        row->setToolTip(
            tr("Layer %1 · %2 items\n%3%4\nIn edit mode, items on visible, unlocked layers can be edited")
                .arg(layer.id)
                .arg(count)
                .arg(layer.visible ? tr("Visible") : tr("Hidden"), layer.locked ? tr(" · Locked") : QString()));
        m_list->setItemWidget(row, CreateRow(layer, layer.id, count));

        // 行序由 LayerTreeModel 给出：默认整层图元按 height 平铺；按组显示时组行在前、组内递归。
        for (const LayerTreeRow& entry : rows) {
            if (entry.kind == LayerTreeRow::GROUP) {
                CreateGroupRow(entry);
            } else {
                CreateItemRow(entry);
            }
        }
    }

    auto* backgroundRow = new QListWidgetItem(m_list);
    backgroundRow->setData(Qt::UserRole, CanvasScene::BackgroundLayerId);
    backgroundRow->setData(ROLE_ROW_TYPE, ROW_LAYER);
    backgroundRow->setFlags(Qt::ItemIsEnabled);
    backgroundRow->setSizeHint(QSize(0, 30));
    backgroundRow->setToolTip(tr("The background is always the bottom layer, cannot hold items, and is locked by "
                                 "default.\nUse the checkbox to show or hide it."));
    m_list->setItemWidget(backgroundRow, CreateRow(m_scene->layer(CanvasScene::BackgroundLayerId), 0, 0));

    // 先恢复当前行（不改变选择），再恢复多选。
    // 只有图层行参与“当前行 / 选中”的恢复：组行与图元行的 UserRole 分别是 groupId 与 -1，
    // 和图层 id 混在一个循环里比，会让与某图层同号的组行、或固定为 -1 的图元行顶掉当前行，
    // 还会把选中打到只读的背景行上。
    int currentRow = -1;
    for (int row = 0; row < m_list->count(); ++row) {
        QListWidgetItem* entry = m_list->item(row);
        if (!entry || entry->data(ROLE_ROW_TYPE).toInt() != ROW_LAYER) {
            continue;
        }
        const int id = entry->data(Qt::UserRole).toInt();
        if (id == activeId) {
            currentRow = row;
        }
        if (id <= CanvasScene::BackgroundLayerId) {
            continue;
        }
        if (previouslySelected.contains(id) || (previouslySelected.isEmpty() && id == previousCurrent)) {
            entry->setSelected(true);
        }
    }
    if (currentRow < 0) {
        for (int row = 0; row < m_list->count(); ++row) {
            QListWidgetItem* entry = m_list->item(row);
            if (entry && entry->data(ROLE_ROW_TYPE).toInt() == ROW_LAYER &&
                entry->data(Qt::UserRole).toInt() == previousCurrent) {
                currentRow = row;
                break;
            }
        }
    }
    if (currentRow >= 0) {
        m_list->setCurrentRow(currentRow, QItemSelectionModel::NoUpdate);
    }

    if (currentRow >= 0 && SelectedLayerIds().isEmpty() && activeId > CanvasScene::BackgroundLayerId) {
        QListWidgetItem* current = m_list->item(currentRow);
        if (current && current->data(ROLE_ROW_TYPE).toInt() == ROW_LAYER &&
            current->data(Qt::UserRole).toInt() == activeId) {
            current->setSelected(true);
        }
    }

    m_list->verticalScrollBar()->setValue(scroll);
    m_refreshing = false;

    m_scene->SetPreferredLayerIds(PreferredLayerIdsFromSelection());
    // 重建后按场景选择重新标记图元行 / 组行，画布选择在此期间没被清过。
    MirrorItemRowsFromScene();
    // 整组选中时面板焦点应停在组行，别被上面的“恢复当前行”带回图层行。
    int completeGroup = 0;
    if (m_scene->SelectionIsCompleteGroup(&completeGroup)) {
        for (int row = 0; row < m_list->count(); ++row) {
            QListWidgetItem* entry = m_list->item(row);
            if (entry && entry->data(ROLE_ROW_TYPE).toInt() == ROW_GROUP &&
                entry->data(Qt::UserRole).toInt() == completeGroup) {
                m_list->setCurrentRow(row, QItemSelectionModel::NoUpdate);
                break;
            }
        }
    }
    m_view->RefreshRowStyles();
    m_view->RefreshSummary();
    m_view->RefreshButtons();
    m_view->RefreshAllVisibleState();
}

void LayerPanel::ActivateCurrentLayer()
{
    if (!m_scene || m_refreshing || m_syncingScene) {
        return;
    }
    const int id = m_view->CurrentLayerId();
    if (id > CanvasScene::BackgroundLayerId && m_scene->HasLayer(id)) {
        m_scene->SetActiveLayer(id);
    }
    m_scene->SetPreferredLayerIds(PreferredLayerIdsFromSelection());
    m_view->RefreshButtons();
    m_view->RefreshSummary();
}

void LayerPanel::SyncActiveLayer()
{
    if (!m_scene || m_refreshing) {
        return;
    }

    m_refreshing = true;
    const QSignalBlocker blocker(m_list);
    for (int row = 0; row < m_list->count(); ++row) {
        if (m_list->item(row)->data(Qt::UserRole).toInt() == m_scene->ActiveLayerId()) {
            m_list->setCurrentRow(row);
            break;
        }
    }
    m_refreshing = false;
    m_view->RefreshSummary();
    m_view->RefreshButtons();
}

void LayerPanel::RemoveSelectedLayers()
{
    if (!m_scene) {
        return;
    }

    QList<int> ids = SelectedLayerIds();
    if (ids.isEmpty()) {
        const int fallback = m_view->CurrentLayerId();
        if (fallback > CanvasScene::BackgroundLayerId) {
            ids.append(fallback);
        }
    }
    m_actions->RemoveLayer(this, ids);
}
