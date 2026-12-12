#include "ui/panels/properties/PropertiesPanelAnimationCard.h"

#include "app/FileOps.h"
#include "app/Settings.h"
#include "items/CanvasItem.h"
#include "items/lines/LineAbstractItem.h"
#include "scene/AnimationDomain.h"
#include "scene/CanvasScene.h"
#include "scene/Commands.h"
#include "ui/icons/IconFactory.h"
#include "ui/widgets/AnimationTimeSlider.h"

#include <QCheckBox>
#include <QDir>
#include <QDoubleSpinBox>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMap>
#include <QMenu>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSlider>
#include <QToolButton>
#include <QUndoStack>
#include <QVBoxLayout>

namespace {

// 帧列表每行携带定位信息：uid + 帧时刻（同刻多轨合并成一行，行内调用自含属性）。
constexpr int FRAME_ROLE = Qt::UserRole + 1;

bool IsBoundLine(const CanvasItem* item)
{
    const auto* line = dynamic_cast<const LineAbstractItem*>(item);
    if (!line) {
        return false;
    }
    return !line->StartBinding().isEmpty() || !line->EndBinding().isEmpty();
}

QString EasingName(animation::Easing easing)
{
    return easing == animation::Easing::SMOOTH ? QStringLiteral("smooth") : QStringLiteral("linear");
}

// 帧的函数调用形态：实参用 JSON 对象写法，键名清晰、键值类型一目了然。
// 帧行与 .sbanim 的 calls 数组共用这三个生成器，保证两边永远长一个样。
// 帧轨道存的都是目标姿态：toX/toY 是目标坐标，toDeg 是目标角，toPercent 是目标不透明度。
QString PosCall(const animation::PosFrame& frame)
{
    return QStringLiteral("move({\"t\": %1, \"toX\": %2, \"toY\": %3, \"easing\": \"%4\"})")
        .arg(frame.t, 0, 'f', 2)
        .arg(frame.v.x(), 0, 'f', 1)
        .arg(frame.v.y(), 0, 'f', 1)
        .arg(EasingName(frame.easing));
}

QString RotationCall(const animation::NumFrame& frame)
{
    return QStringLiteral("rotate({\"t\": %1, \"toDeg\": %2, \"easing\": \"%3\"})")
        .arg(frame.t, 0, 'f', 2)
        .arg(frame.v, 0, 'f', 1)
        .arg(EasingName(frame.easing));
}

QString OpacityCall(const animation::NumFrame& frame)
{
    // 轨道里透明度是 0..1，实参按百分数写，跟属性行的口径一致。
    return QStringLiteral("fade({\"t\": %1, \"toPercent\": %2, \"easing\": \"%3\"})")
        .arg(frame.t, 0, 'f', 2)
        .arg(frame.v * 100.0, 0, 'f', 0)
        .arg(EasingName(frame.easing));
}

// 每个图元每个时刻只出一条：把同一帧号的三轨调用合并成一行"脚本语句"。
QStringList MergedFrameCalls(const animation::Clip& clip)
{
    QMap<int, QStringList> byIndex;
    for (const animation::PosFrame& frame : clip.pos) {
        byIndex[animation::FrameIndex(frame.t)].append(PosCall(frame));
    }
    for (const animation::NumFrame& frame : clip.rotation) {
        byIndex[animation::FrameIndex(frame.t)].append(RotationCall(frame));
    }
    for (const animation::NumFrame& frame : clip.opacity) {
        byIndex[animation::FrameIndex(frame.t)].append(OpacityCall(frame));
    }
    QStringList calls;
    for (auto it = byIndex.constBegin(); it != byIndex.constEnd(); ++it) {
        calls.append(it.value().join(QLatin1Char(' ')));
    }
    return calls;
}

// 与 MergedFrameCalls 一一对应的时刻序列（同帧号去重、按时间升序）。
QList<qreal> MergedFrameTimes(const animation::Clip& clip)
{
    QMap<int, qreal> byIndex;
    for (const animation::PosFrame& frame : clip.pos) {
        byIndex.insert(animation::FrameIndex(frame.t), frame.t);
    }
    for (const animation::NumFrame& frame : clip.rotation) {
        byIndex.insert(animation::FrameIndex(frame.t), frame.t);
    }
    for (const animation::NumFrame& frame : clip.opacity) {
        byIndex.insert(animation::FrameIndex(frame.t), frame.t);
    }
    QList<qreal> times;
    for (auto it = byIndex.constBegin(); it != byIndex.constEnd(); ++it) {
        times.append(animation::FrameTime(it.key()));
    }
    return times;
}

} // namespace

PropertiesPanelAnimationCard::PropertiesPanelAnimationCard(CanvasScene* scene, QWidget* parent)
    : QWidget(parent), m_scene(scene)
{
    setObjectName(QStringLiteral("AnimationCard"));
    auto* layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(4);

    auto* playback = new QHBoxLayout;
    m_playPause = new QToolButton(this);
    m_playPause->setToolButtonStyle(Qt::ToolButtonIconOnly);
    m_playPause->setToolTip(tr("Play or pause the animation (Space)"));
    m_stop = new QToolButton(this);
    m_stop->setToolButtonStyle(Qt::ToolButtonIconOnly);
    m_stop->setToolTip(tr("Stop and put the item back to its resting pose"));
    m_loop = new QCheckBox(tr("Loop"), this);
    m_timeEdit = new QLineEdit(this);
    m_timeEdit->setFixedWidth(56);
    m_timeEdit->setAlignment(Qt::AlignRight);
    m_timeEdit->setToolTip(tr("Current time in seconds: type a value and press Enter to jump there"));
    m_timeTotal = new QLabel(this);
    playback->addWidget(m_playPause);
    playback->addWidget(m_stop);
    playback->addWidget(m_loop);
    playback->addStretch(1);
    playback->addWidget(m_timeEdit);
    playback->addWidget(m_timeTotal);
    layout->addLayout(playback);

    // 滑杆恒为 0–60s：跟随末帧收缩会让"时长为 0"时出不了 0s，第二个关键帧永远打不出来。
    m_slider = new AnimationTimeSlider(this);
    m_slider->setSingleStep(1);
    m_slider->setPageStep(animation::FRAMES_PER_SECOND);
    layout->addWidget(m_slider);

    auto* form = new QFormLayout;
    form->setContentsMargins(0, 0, 0, 0);
    form->setSpacing(3);
    auto makeSpin = [this](qreal minimum, qreal maximum) {
        auto* spin = new QDoubleSpinBox(this);
        spin->setRange(minimum, maximum);
        spin->setDecimals(1);
        return spin;
    };
    m_x = makeSpin(-1000000.0, 1000000.0);
    m_y = makeSpin(-1000000.0, 1000000.0);
    m_rotation = makeSpin(-360.0, 360.0);
    m_opacity = makeSpin(0.0, 100.0);
    m_opacity->setSuffix(QStringLiteral("%"));
    form->addRow(tr("Position X"), m_x);
    form->addRow(tr("Position Y"), m_y);
    form->addRow(tr("Rotation"), m_rotation);
    form->addRow(tr("Opacity"), m_opacity);
    layout->addLayout(form);

    auto* buttons = new QHBoxLayout;
    m_addKey = new QPushButton(tr("Add keyframe"), this);
    m_deleteKey = new QPushButton(tr("Delete keyframe"), this);
    buttons->addWidget(m_addKey);
    buttons->addWidget(m_deleteKey);
    layout->addLayout(buttons);

    m_frames = new QListWidget(this);
    m_frames->setMaximumHeight(96);
    // 单行可选中：方便看清当前要操作的是哪一帧；重复点同一行不会改轨道。
    m_frames->setSelectionMode(QAbstractItemView::SingleSelection);
    // 帧列表标题行：导出/导入让动画变成一个可带走、可复用的 .sbanim 文件。
    auto* frameHeader = new QHBoxLayout;
    m_exportKey = new QPushButton(tr("Export animation"), this);
    m_importKey = new QPushButton(tr("Import animation"), this);
    frameHeader->addWidget(m_exportKey);
    frameHeader->addWidget(m_importKey);
    frameHeader->addStretch(1);
    layout->addLayout(frameHeader);
    layout->addWidget(m_frames);

    connect(m_playPause, &QToolButton::clicked, this, &PropertiesPanelAnimationCard::PlayPauseRequested);
    connect(m_stop, &QToolButton::clicked, this, &PropertiesPanelAnimationCard::StopRequested);
    connect(m_addKey, &QPushButton::clicked, this, &PropertiesPanelAnimationCard::AddKeyframe);
    connect(m_deleteKey, &QPushButton::clicked, this, &PropertiesPanelAnimationCard::DeleteKeyframeAtSlider);
    connect(m_exportKey, &QPushButton::clicked, this, &PropertiesPanelAnimationCard::ExportAnimation);
    connect(m_importKey, &QPushButton::clicked, this, &PropertiesPanelAnimationCard::ImportAnimation);
    connect(m_loop, &QCheckBox::toggled, this, &PropertiesPanelAnimationCard::OnLoopToggled);
    // 双击帧行切换该帧缓动：linear ↔ smooth。缓动只能改已存在的帧，不新建。
    connect(m_frames, &QListWidget::itemDoubleClicked, this, &PropertiesPanelAnimationCard::ToggleEasingAt);
    // 单击帧行 = 跳到该帧；右键 = 最小粒度操作（不必先把滑杆挪过去）。
    connect(m_frames, &QListWidget::itemClicked, this, &PropertiesPanelAnimationCard::SeekToFrameRow);
    m_frames->setContextMenuPolicy(Qt::CustomContextMenu);
    connect(m_frames, &QListWidget::customContextMenuRequested, this, &PropertiesPanelAnimationCard::ShowFrameMenu);
    connect(m_slider, &QSlider::valueChanged, this, [this](int value) {
        if (!m_refreshing) {
            emit SeekRequested(static_cast<qreal>(value) / animation::FRAMES_PER_SECOND);
        }
        UpdateTimeDisplay();
    });
    // 量程自己续长（拖到临近末尾）时也要把总秒数刷过来，不必等下一次 Refresh。
    connect(m_slider, &QSlider::rangeChanged, this, [this](int, int) { UpdateTimeDisplay(); });
    // 读数框回车/失焦 = 用户手输了一个时刻：挪滑杆到该位置（valueChanged 会带出 SeekRequested）。
    connect(m_timeEdit, &QLineEdit::editingFinished, this, [this]() {
        bool ok = false;
        const qreal seconds = m_timeEdit->text().trimmed().toDouble(&ok);
        if (ok) {
            const int frame = qBound(0, animation::FrameIndex(seconds), animation::MAX_FRAME_INDEX);
            SetSliderFrame(frame);
            emit SeekRequested(animation::FrameTime(frame));
        }
        UpdateTimeDisplay();
    });
    // 三个属性行走直改 setter：摆姿势不进撤销，只有打帧才入栈。
    const auto apply = [this]() { ApplyProperties(); };
    connect(m_x, &QDoubleSpinBox::editingFinished, this, apply);
    connect(m_y, &QDoubleSpinBox::editingFinished, this, apply);
    connect(m_rotation, &QDoubleSpinBox::editingFinished, this, apply);
    connect(m_opacity, &QDoubleSpinBox::editingFinished, this, apply);
    Refresh();
}

void PropertiesPanelAnimationCard::SetScene(CanvasScene* scene)
{
    m_scene = scene;
    Refresh();
}

bool PropertiesPanelAnimationCard::IsReadOnly() const
{
    // 预览暂停（非动画模式的暂停）是只读态：卡上三属性行、打帧、循环一并禁用。
    return m_scene && m_scene->IsPreviewPaused();
}

void PropertiesPanelAnimationCard::ApplyProperties()
{
    if (!m_scene || m_refreshing || IsReadOnly() || (m_scene && m_scene->IsPlaying())) {
        return;
    }
    const QList<CanvasItem*> items = m_scene->SelectedCanvasItems();
    for (CanvasItem* item : items) {
        item->setPos(m_x->value(), m_y->value());
        item->SetDisplayRotationAngle(m_rotation->value());
        item->SetItemOpacity(m_opacity->value() / 100.0);
    }
}

void PropertiesPanelAnimationCard::SetSliderFrame(int frame)
{
    // 先让量程容得下：播放、输读数、切页都可能把时间推到旧末尾之外。
    m_slider->EnsureSpanFor(frame);
    // 一律屏蔽信号：程序性挪指针不能回发 SeekRequested。
    const QSignalBlocker blocker(m_slider);
    m_slider->setValue(frame);
}

void PropertiesPanelAnimationCard::FollowPlayback(qreal t)
{
    // 手指在滑杆上时让位给用户拖动，否则每帧都被时钟覆盖回去。
    if (m_slider->isSliderDown()) {
        return;
    }
    // 指针跟着时钟走：SetSliderFrame 自带屏蔽，不会回发 SeekRequested 把播放拽回上一帧。
    SetSliderFrame(animation::FrameIndex(t));
    UpdateTimeDisplay();
}

void PropertiesPanelAnimationCard::UpdateTimeDisplay()
{
    const qreal t = animation::FrameTime(m_slider->value());
    const qreal end = m_scene ? m_scene->AnimationEndTime() : 0.0;
    // 编辑中不抢用户输入：只有没焦点时才把读数刷成滑杆值。
    if (!m_timeEdit->hasFocus()) {
        const QSignalBlocker blocker(m_timeEdit);
        m_timeEdit->setText(QString::number(t, 'f', 2));
    }
    // 总秒数跟着滑杆长度走：量程续长时这里同步变，读数与轨长永远对得上。
    m_timeTotal->setText(QStringLiteral("/ %1s").arg(animation::FrameTime(m_slider->maximum()), 0, 'f', 2));
    // 动画时长不占版面，但别丢掉：悬停就能看到。
    m_timeTotal->setToolTip(tr("Animation length: %1s").arg(end, 0, 'f', 2));
}

void PropertiesPanelAnimationCard::SyncSliderMarkers()
{
    QList<qreal> times;
    if (m_scene) {
        for (const CanvasItem* item : m_scene->SelectedCanvasItems()) {
            const animation::Clip& clip = item->Animation();
            for (const animation::PosFrame& frame : clip.pos) {
                times.append(frame.t);
            }
            for (const animation::NumFrame& frame : clip.rotation) {
                times.append(frame.t);
            }
            for (const animation::NumFrame& frame : clip.opacity) {
                times.append(frame.t);
            }
        }
    }
    m_slider->SetMarkers(times);
}

void PropertiesPanelAnimationCard::AddKeyframe()
{
    if (!m_scene || IsReadOnly() || m_scene->IsPlaying()) {
        return;
    }
    QUndoStack* undo = m_scene->UndoStack();
    const QList<CanvasItem*> items = m_scene->SelectedCanvasItems();
    // 时刻以滑杆为准：它就是用户眼前那个秒数，场景时间万一没同步也不会打错位置。
    const qreal t = animation::FrameTime(m_slider->value());
    m_scene->SetAnimationTime(t);
    if (items.isEmpty()) {
        // 没有选中就没有打帧对象：用 -1 把"点了没反应"变成一句明确的提示。
        emit KeyframeAdded(-1.0);
        return;
    }
    const bool macro = items.size() > 1;
    if (macro && undo) {
        undo->beginMacro(tr("Add keyframe"));
    }
    for (CanvasItem* item : items) {
        const animation::Clip before = item->Animation();
        animation::Clip after = before;
        bool changed = false;
        if (!IsBoundLine(item)) {
            changed |= animation::SetFrame(after.pos, t, item->pos(), animation::Easing::SMOOTH);
        }
        changed |= animation::SetFrame(after.rotation, t, item->DisplayRotationAngle(), animation::Easing::SMOOTH);
        changed |= animation::SetFrame(after.opacity, t, item->ItemOpacity(), animation::Easing::SMOOTH);
        if (!changed || !undo) {
            continue;
        }
        undo->push(new ItemAnimationCommand(m_scene, item, before, after, tr("Add keyframe")));
    }
    if (macro && undo) {
        undo->endMacro();
    }
    // 打帧不动当前时刻：滑杆停在用户选的位置，下一帧从这里继续拖，不会被弹回 0。
    m_scene->SetAnimationTime(t);
    m_scene->ClearPoseEdited();
    Refresh();
    emit KeyframeAdded(t);
}

void PropertiesPanelAnimationCard::DeleteKeyframeAtSlider()
{
    if (!m_scene || IsReadOnly() || m_scene->IsPlaying()) {
        return;
    }
    QUndoStack* undo = m_scene->UndoStack();
    const QList<CanvasItem*> items = m_scene->SelectedCanvasItems();
    // 删帧同样以滑杆为准：和打帧用同一个时刻口径，才不会"打的在 1s、删的是 0s"。
    const qreal t = animation::FrameTime(m_slider->value());
    m_scene->SetAnimationTime(t);
    const bool macro = items.size() > 1;
    if (macro && undo) {
        undo->beginMacro(tr("Delete keyframe"));
    }
    for (CanvasItem* item : items) {
        const animation::Clip before = item->Animation();
        animation::Clip after = before;
        bool changed = animation::RemoveFrame(after.pos, t);
        changed = animation::RemoveFrame(after.rotation, t) || changed;
        changed = animation::RemoveFrame(after.opacity, t) || changed;
        if (!changed || !undo) {
            continue;
        }
        undo->push(new ItemAnimationCommand(m_scene, item, before, after, tr("Delete keyframe")));
    }
    if (macro && undo) {
        undo->endMacro();
    }
    Refresh();
    if (!m_scene->HasAnimation()) {
        emit AnimationCleared();
    }
}

void PropertiesPanelAnimationCard::ExportAnimation()
{
    const QList<CanvasItem*> items = m_scene ? m_scene->SelectedCanvasItems() : QList<CanvasItem*>{};
    if (items.size() != 1) {
        emit StatusMessage(tr("Select exactly one item to export its animation"));
        return;
    }
    const animation::Clip& clip = items.first()->Animation();
    if (clip.IsEmpty()) {
        emit StatusMessage(tr("The selected item has no keyframes to export"));
        return;
    }
    const QString suggestion =
        QDir(AppSettings::CanvasesDir()).filePath(items.first()->Name() + QStringLiteral(".sbanim"));
    QString path =
        QFileDialog::getSaveFileName(this, tr("Export animation"), suggestion, tr("Storyboard animations (*.sbanim)"));
    if (path.isEmpty()) {
        return;
    }
    // Windows 上手敲后缀大小写不一：一律不区分大小写补齐，别导出个没后缀的文件。
    if (!path.endsWith(QStringLiteral(".sbanim"), Qt::CaseInsensitive)) {
        path += QStringLiteral(".sbanim");
    }

    // 文件正文：clip 走 ToJson（roundtrip 已有自检背书），calls 只是给人读的函数调用文本，
    // 与帧列表同一套合并口径：每个时刻一条。
    QJsonObject root;
    root.insert(QStringLiteral("format"), QStringLiteral("StoryBoardAnimation"));
    root.insert(QStringLiteral("version"), 1);
    root.insert(QStringLiteral("clip"), animation::ToJson(clip));
    QJsonArray calls;
    for (const QString& call : MergedFrameCalls(clip)) {
        calls.append(call);
    }
    root.insert(QStringLiteral("calls"), calls);

    const FileOps::WriteOutcome outcome = FileOps::WriteFile(path, QJsonDocument(root).toJson(QJsonDocument::Indented));
    if (outcome != FileOps::WriteOutcome::OK) {
        emit StatusMessage(tr("Could not write the animation file"));
        return;
    }
    emit StatusMessage(tr("Animation exported: %1").arg(QFileInfo(path).fileName()));
}

void PropertiesPanelAnimationCard::ImportAnimation()
{
    const QList<CanvasItem*> items = m_scene ? m_scene->SelectedCanvasItems() : QList<CanvasItem*>{};
    if (items.isEmpty()) {
        emit StatusMessage(tr("Select an item before importing animation"));
        return;
    }
    const QString path = QFileDialog::getOpenFileName(this, tr("Import animation"), AppSettings::CanvasesDir(),
                                                      tr("Storyboard animations (*.sbanim)"));
    if (path.isEmpty()) {
        return;
    }
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        emit StatusMessage(tr("Could not read the animation file"));
        return;
    }
    QJsonParseError parseError{};
    const QJsonDocument doc = QJsonDocument::fromJson(file.readAll(), &parseError);
    // 格式与版本不做宽容：对不上就整份拒绝，免得半新半旧文件悄悄丢帧。
    if (parseError.error != QJsonParseError::NoError || !doc.isObject() ||
        doc.object().value(QStringLiteral("format")).toString() != QLatin1String("StoryBoardAnimation") ||
        doc.object().value(QStringLiteral("version")).toInt() != 1) {
        emit StatusMessage(tr("Not a StoryBoard animation file"));
        return;
    }
    const animation::Clip clip = animation::FromJson(doc.object().value(QStringLiteral("clip")).toObject());
    if (clip.IsEmpty()) {
        emit StatusMessage(tr("The animation file has no usable frames"));
        return;
    }
    QUndoStack* undo = m_scene->UndoStack();
    // 整体替换语义：多选时同一份动画进每个图元，一个宏包住、一步撤销。
    if (undo && items.size() > 1) {
        undo->beginMacro(tr("Import animation"));
    }
    for (CanvasItem* item : items) {
        if (undo) {
            undo->push(new ItemAnimationCommand(m_scene, item, item->Animation(), clip, tr("Import animation")));
        } else {
            item->SetAnimation(clip);
        }
    }
    if (undo && items.size() > 1) {
        undo->endMacro();
    }
    Refresh();
    emit StatusMessage(tr("Animation imported to %1 item(s)").arg(items.size()));
}

CanvasItem* PropertiesPanelAnimationCard::ItemByUid(const QString& uid) const
{
    if (!m_scene) {
        return nullptr;
    }
    const QList<CanvasItem*> items = m_scene->SelectedCanvasItems();
    for (CanvasItem* item : items) {
        if (item->Uid() == uid) {
            return item;
        }
    }
    return nullptr;
}

void PropertiesPanelAnimationCard::SeekToFrameRow(QListWidgetItem* row)
{
    if (!row) {
        return;
    }
    const QVariantList key = row->data(FRAME_ROLE).toList();
    if (key.size() != 2) {
        return;
    }
    // 只挪滑杆，不动轨道：播放态下等同 seek，编辑态下等同 scrub。
    emit SeekRequested(animation::FrameTime(animation::FrameIndex(key.at(1).toDouble())));
    m_frames->setCurrentItem(row);
}

void PropertiesPanelAnimationCard::DeleteFrameRow(QListWidgetItem* row)
{
    if (!row || !m_scene || IsReadOnly() || m_scene->IsPlaying()) {
        return;
    }
    const QVariantList key = row->data(FRAME_ROLE).toList();
    if (key.size() != 2) {
        return;
    }
    CanvasItem* target = ItemByUid(key.at(0).toString());
    if (!target) {
        return;
    }
    // 一行代表一个时刻的全部轨道：删除要一次清掉该时刻的 move/rotate/fade。
    const qreal t = key.at(1).toDouble();
    const animation::Clip before = target->Animation();
    animation::Clip after = before;
    bool changed = animation::RemoveFrame(after.pos, t);
    changed = animation::RemoveFrame(after.rotation, t) || changed;
    changed = animation::RemoveFrame(after.opacity, t) || changed;
    if (!changed) {
        return;
    }
    if (QUndoStack* undo = m_scene->UndoStack()) {
        undo->push(new ItemAnimationCommand(m_scene, target, before, after, tr("Delete keyframe")));
    } else {
        target->SetAnimation(after);
    }
    Refresh();
    if (!m_scene->HasAnimation()) {
        emit AnimationCleared();
    }
}

void PropertiesPanelAnimationCard::ShowFrameMenu(const QPoint& position)
{
    QListWidgetItem* row = m_frames->itemAt(position);
    if (!row) {
        return;
    }
    const bool locked = IsReadOnly() || (m_scene && m_scene->IsPlaying());
    QMenu menu(this);
    QAction* seek = menu.addAction(tr("Go to this keyframe"));
    QAction* easing = menu.addAction(tr("Toggle easing"));
    menu.addSeparator();
    QAction* remove = menu.addAction(tr("Delete this keyframe"));
    easing->setEnabled(!locked);
    remove->setEnabled(!locked);
    QAction* chosen = menu.exec(m_frames->viewport()->mapToGlobal(position));
    if (chosen == seek) {
        SeekToFrameRow(row);
    } else if (chosen == easing) {
        ToggleEasingAt(row);
    } else if (chosen == remove) {
        DeleteFrameRow(row);
    }
}

void PropertiesPanelAnimationCard::ToggleEasingAt(QListWidgetItem* row)
{
    if (!m_scene || !row || IsReadOnly() || m_scene->IsPlaying()) {
        return;
    }
    const QVariantList key = row->data(FRAME_ROLE).toList();
    if (key.size() != 2) {
        return;
    }
    CanvasItem* target = nullptr;
    const QList<CanvasItem*> items = m_scene->SelectedCanvasItems();
    for (CanvasItem* item : items) {
        if (item->Uid() == key.at(0).toString()) {
            target = item;
            break;
        }
    }
    // 一行代表一个时刻：反转缓动作用于该时刻的全部轨道（打帧时三轨本就同刻同缓动）。
    const qreal t = key.at(1).toDouble();
    if (!target) {
        return;
    }

    // 先找出这一时刻任一轨道的当前缓动；找不到就直接返回，双击不会凭空造帧。
    animation::Easing current = animation::Easing::LINEAR;
    bool found = false;
    const animation::Clip& clip = target->Animation();
    for (const animation::PosFrame& frame : clip.pos) {
        if (animation::FrameIndex(frame.t) == animation::FrameIndex(t)) {
            current = frame.easing;
            found = true;
            break;
        }
    }
    if (!found) {
        for (const animation::NumFrame& frame : clip.rotation) {
            if (animation::FrameIndex(frame.t) == animation::FrameIndex(t)) {
                current = frame.easing;
                found = true;
                break;
            }
        }
    }
    if (!found) {
        for (const animation::NumFrame& frame : clip.opacity) {
            if (animation::FrameIndex(frame.t) == animation::FrameIndex(t)) {
                current = frame.easing;
                found = true;
                break;
            }
        }
    }
    if (!found) {
        return;
    }

    const animation::Clip before = target->Animation();
    animation::Clip after = before;
    const animation::Easing next =
        current == animation::Easing::SMOOTH ? animation::Easing::LINEAR : animation::Easing::SMOOTH;
    // 值原样写回，只换缓动；SetFrame 对同帧同值会判"无变化"，所以这里绕开它直接改。
    for (animation::PosFrame& frame : after.pos) {
        if (animation::FrameIndex(frame.t) == animation::FrameIndex(t)) {
            frame.easing = next;
        }
    }
    for (animation::NumFrame& frame : after.rotation) {
        if (animation::FrameIndex(frame.t) == animation::FrameIndex(t)) {
            frame.easing = next;
        }
    }
    for (animation::NumFrame& frame : after.opacity) {
        if (animation::FrameIndex(frame.t) == animation::FrameIndex(t)) {
            frame.easing = next;
        }
    }

    if (QUndoStack* undo = m_scene->UndoStack()) {
        undo->push(new ItemAnimationCommand(m_scene, target, before, after, tr("Change easing")));
    } else {
        target->SetAnimation(after);
    }
    Refresh();
}

void PropertiesPanelAnimationCard::OnLoopToggled(bool on)
{
    if (!m_scene || m_refreshing) {
        return;
    }
    if (m_scene->AnimationLoop() == on) {
        return;
    }
    // 循环开关是画布级配置，也必须入撤销栈：否则改了不置脏，自动保存可能不写。
    if (QUndoStack* undo = m_scene->UndoStack()) {
        undo->push(new CanvasLoopCommand(m_scene, m_scene->AnimationLoop(), on, tr("Loop animation")));
    } else {
        m_scene->SetAnimationLoop(on);
    }
}

void PropertiesPanelAnimationCard::Refresh()
{
    if (!m_scene) {
        return;
    }
    m_refreshing = true;
    const qreal t = m_scene->AnimationTime();
    const bool playing = m_scene->IsPlaying();
    const bool readOnly = IsReadOnly();
    const bool animating = m_scene->mode() == ToolMode::ANIMATION;
    const bool hasSelection = !m_scene->SelectedCanvasItems().isEmpty();

    const QColor ink(58, 64, 80);
    m_playPause->setIcon(IconFactory::Make(playing ? IconId::PAUSE : IconId::PLAY, ink, 14));
    // 播放按钮始终可点：没内容、暂停中都要点得动，由服务给出解释或继续播。
    m_playPause->setEnabled(true);
    m_stop->setIcon(IconFactory::Make(IconId::STOP, ink, 14));
    // 只要还在播放态（推进中 / 暂停 / 停在末帧）就有可停的东西。停止是"退出播放态"，
    // 与只读无关：编辑模式播完停在末帧时也必须能停，否则图元只能靠切模式才还原。
    m_stop->setEnabled(m_scene->IsPlaybackActive());
    {
        const QSignalBlocker blocker(m_loop);
        m_loop->setChecked(m_scene->AnimationLoop());
    }
    m_loop->setEnabled(!playing && !readOnly);

    SetSliderFrame(animation::FrameIndex(t));
    m_slider->setEnabled(true);
    UpdateTimeDisplay();
    // 刻度和吸附跟着选中图元的帧走：没有选中就没有刻度。
    SyncSliderMarkers();

    const QList<CanvasItem*> items = m_scene->SelectedCanvasItems();
    CanvasItem* source = items.isEmpty() ? nullptr : items.first();
    // 三属性行只对单图元开放：多选时"设成同一个 X/Y"会把图元摞到一起，宁可禁用。
    const bool rowsEnabled = source && items.size() == 1 && animating && !playing && !readOnly;
    for (QDoubleSpinBox* spin : {m_x, m_y, m_rotation, m_opacity}) {
        spin->setEnabled(rowsEnabled);
    }
    if (source) {
        const QSignalBlocker bx(m_x);
        const QSignalBlocker by(m_y);
        const QSignalBlocker br(m_rotation);
        const QSignalBlocker bo(m_opacity);
        m_x->setValue(source->pos().x());
        m_y->setValue(source->pos().y());
        m_rotation->setValue(source->DisplayRotationAngle());
        m_opacity->setValue(source->ItemOpacity() * 100.0);
    }

    m_addKey->setEnabled(hasSelection && animating && !playing && !readOnly);
    m_deleteKey->setEnabled(hasSelection && animating && !playing && !readOnly);
    // 导出要求单选且那条图元真有帧；导入只要有选中就行（每个选中图元都拿同一份动画）。
    const bool singleAnimated = source && items.size() == 1 && !source->Animation().IsEmpty();
    m_exportKey->setEnabled(singleAnimated && !playing && !readOnly);
    m_importKey->setEnabled(hasSelection && !playing && !readOnly);

    m_frames->clear();
    for (CanvasItem* item : items) {
        const animation::Clip& clip = item->Animation();
        // 同一时刻最多三条轨道调用合并成一行：列表是"每帧一条"，不是"每轨道一条"。
        const QStringList calls = MergedFrameCalls(clip);
        const QList<qreal> times = MergedFrameTimes(clip);
        for (int i = 0; i < calls.size() && i < times.size(); ++i) {
            auto* row = new QListWidgetItem(QStringLiteral("%1  %2").arg(item->Name(), calls.at(i)));
            row->setData(FRAME_ROLE, QVariantList{item->Uid(), times.at(i)});
            m_frames->addItem(row);
        }
    }
    m_refreshing = false;
}
