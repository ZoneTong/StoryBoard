#include "app/AnimationPlaybackService.h"
#include "canvas/CanvasView.h"
#include "items/CanvasItem.h"
#include "items/shapes/ShapeAbstractItem.h"
#include "items/shapes/ShapeFactory.h"
#include "items/text/TextItem.h"
#include "scene/AnimationDomain.h"
#include "scene/CanvasScene.h"
#include "scene/Commands.h"
#include "selftest/core/SelfTestContext.h"
#include "selftest/core/SelftestEntries.h"
#include "ui/mainwindow/MainWindow.h"
#include "ui/widgets/AnimationTimeSlider.h"

#include <QJsonArray>
#include <QJsonObject>
#include <QUndoStack>

namespace {

animation::Clip MakePosClip()
{
    animation::Clip clip;
    animation::SetFrame(clip.pos, 0.0, QPointF(0.0, 0.0), animation::Easing::LINEAR);
    animation::SetFrame(clip.pos, 1.0, QPointF(100.0, 0.0), animation::Easing::LINEAR);
    return clip;
}

} // namespace

void selftest::RunAnimationTests(Context& ctx)
{
    // 一、插值：段内线性、区间外钳制。
    const animation::Clip linear = MakePosClip();
    ctx.Check(qAbs(animation::EvalPos(linear.pos, 0.5).x() - 50.0) < 0.001,
              QStringLiteral("Linear midpoint is halfway"),
              QStringLiteral("x=%1").arg(animation::EvalPos(linear.pos, 0.5).x()));
    ctx.Check(qFuzzyCompare(animation::EvalPos(linear.pos, -1.0).x() + 1.0, 1.0),
              QStringLiteral("Before the first frame clamps to it"));
    ctx.Check(qFuzzyCompare(animation::EvalPos(linear.pos, 9.0).x() + 1.0, 101.0),
              QStringLiteral("After the last frame clamps to it"));

    // 二、缓动：目标帧是 smooth 时，中点取 0.25 而非 0.5。
    animation::Clip smooth = linear;
    smooth.pos.last().easing = animation::Easing::SMOOTH;
    // smoothstep(0.5) 恰为 0.5（中点不动），要取 0.25 处才看得出弯：0.25²×(3−0.5)=0.15625。
    ctx.Check(qAbs(animation::EvalPos(smooth.pos, 0.25).x() - 15.625) < 0.001,
              QStringLiteral("Smooth easing bends the segment"),
              QStringLiteral("x=%1").arg(animation::EvalPos(smooth.pos, 0.25).x()));

    // 三、帧网格：0.997 与 1.002 落到同一帧号，第二次是覆盖而不是新增。
    animation::Clip snappy;
    animation::SetFrame(snappy.pos, 0.997, QPointF(10.0, 0.0), animation::Easing::LINEAR);
    animation::SetFrame(snappy.pos, 1.002, QPointF(20.0, 0.0), animation::Easing::LINEAR);
    ctx.Check(snappy.pos.size() == 1 && qAbs(snappy.pos.first().v.x() - 20.0) < 0.001,
              QStringLiteral("Frame grid dedupes near-equal times"),
              QStringLiteral("frames=%1").arg(snappy.pos.size()));
    // 同帧号、同值、同缓动 = 无变化（防抖只对已存在的帧生效）。
    ctx.Check(!animation::SetFrame(snappy.pos, 1.0, QPointF(20.0, 0.0), animation::Easing::LINEAR),
              QStringLiteral("Same frame and value reports no change"));
    // 该帧号没有帧时必须写入，即使值等于插值值（插入保持点的唯一手段）。
    animation::Clip hold = MakePosClip();
    const QPointF halfway = animation::EvalPos(hold.pos, 2.0 * 0.5);
    animation::SetFrame(hold.pos, 0.5, halfway, animation::Easing::SMOOTH);
    ctx.Check(hold.pos.size() == 3, QStringLiteral("A new frame is written even if it equals the interpolated value"));

    // 四、落盘往返：6 位小数、根键结构。
    const QJsonObject json = animation::ToJson(linear);
    const animation::Clip parsed = animation::FromJson(json);
    ctx.Check(parsed.pos.size() == 2 && qAbs(parsed.pos.last().t - 1.0) < 1e-9,
              QStringLiteral("Clip survives a JSON round trip"));
    animation::Clip rounded;
    animation::SetFrame(rounded.pos, 1.0 / 60.0, QPointF(1.0, 2.0), animation::Easing::LINEAR);
    const QJsonArray frames = animation::ToJson(rounded)
                                  .value(QStringLiteral("tracks"))
                                  .toArray()
                                  .first()
                                  .toObject()
                                  .value(QStringLiteral("frames"))
                                  .toArray();
    ctx.Check(qAbs(frames.first().toObject().value(QStringLiteral("t")).toDouble() - 0.016667) < 1e-9,
              QStringLiteral("Frame time is written with 6 decimals"));

    // 五、场景：带轨道的属性在文件里写 Eval(0)，内存保持当前姿态。
    CanvasScene scene;
    QUndoStack undo;
    scene.SetUndoStack(&undo);
    scene.SetMode(ToolMode::EDIT);
    ShapeAbstractItem* item = ShapeFactory::Create(ShapeType::RECTANGLE);
    item->setPos(0.0, 0.0);
    scene.AddItemsWithUndo({item}, QStringLiteral("Add rect"));
    const animation::Clip before;
    animation::Clip after = MakePosClip();
    undo.push(new ItemAnimationCommand(&scene, item, before, after, QStringLiteral("Add keyframe")));
    scene.SetMode(ToolMode::ANIMATION);
    scene.SetAnimationTime(1.0);
    scene.ApplyPoseAt(1.0);
    ctx.Check(qAbs(item->pos().x() - 100.0) < 0.001, QStringLiteral("Pose at 1s moves the item to 100"),
              QStringLiteral("x=%1").arg(item->pos().x()));
    const QJsonObject saved = item->ToJson();
    ctx.Check(qAbs(saved.value(QStringLiteral("x")).toDouble() - 0.0) < 0.001,
              QStringLiteral("Saved x is the static pose Eval(0), not the live pose"),
              QStringLiteral("x=%1").arg(saved.value(QStringLiteral("x")).toDouble()));

    // 六、停止结算：有轨道属性回 Eval(0)，size 不动。
    item->SetContentSize(QSizeF(200.0, 150.0));
    scene.SetPlaybackRunning(false);
    scene.SettlePlaybackStop();
    ctx.Check(qAbs(item->pos().x()) < 0.001, QStringLiteral("Stop settles tracked properties to Eval(0)"),
              QStringLiteral("x=%1").arg(item->pos().x()));
    ctx.Check(qAbs(item->ContentSize().width() - 200.0) < 0.001, QStringLiteral("Stop keeps the edited size"));

    // 七、撤销打帧：轨道回退，live 与轨道重新对齐。
    scene.SetMode(ToolMode::ANIMATION);
    scene.SetAnimationTime(0.5);
    undo.undo();
    ctx.Check(item->Animation().IsEmpty(), QStringLiteral("Undoing the keyframe clears the track"));
    ctx.Check(qAbs(item->pos().x()) < 0.001, QStringLiteral("Live pose follows the reverted track"));

    // 八、动画模式的姿态编辑不入栈；只有尺寸变化才留几何命令。
    CanvasScene poseScene;
    QUndoStack poseUndo;
    poseScene.SetUndoStack(&poseUndo);
    poseScene.SetMode(ToolMode::EDIT);
    ShapeAbstractItem* posed = ShapeFactory::Create(ShapeType::RECTANGLE);
    poseScene.AddItemsWithUndo({posed}, QStringLiteral("Add rect"));
    const int baseCount = poseUndo.count();

    poseScene.SetMode(ToolMode::ANIMATION);
    ItemPlacementList beforePlacement{{posed, posed->pos(), posed->ContentSize()}};
    posed->setPos(posed->pos() + QPointF(50.0, 0.0));
    ItemPlacementList afterPlacement{{posed, posed->pos(), posed->ContentSize()}};
    poseScene.PushGeometry(beforePlacement, afterPlacement, QStringLiteral("Move item"));
    ctx.Check(poseUndo.count() == baseCount, QStringLiteral("Dragging in animation mode leaves the undo stack alone"),
              QStringLiteral("count=%1").arg(poseUndo.count()));

    beforePlacement = ItemPlacementList{{posed, posed->pos(), posed->ContentSize()}};
    posed->SetContentSize(posed->ContentSize() + QSizeF(10.0, 0.0));
    afterPlacement = ItemPlacementList{{posed, posed->pos(), posed->ContentSize()}};
    poseScene.PushGeometry(beforePlacement, afterPlacement, QStringLiteral("Resize item"));
    ctx.Check(poseUndo.count() == baseCount + 1, QStringLiteral("Resizing in animation mode still pushes one command"),
              QStringLiteral("count=%1").arg(poseUndo.count()));

    poseScene.PushRotation(posed, 0.0, 30.0, QStringLiteral("Rotate item"));
    ctx.Check(poseUndo.count() == baseCount + 1,
              QStringLiteral("Rotating in animation mode leaves the undo stack alone"),
              QStringLiteral("count=%1").arg(poseUndo.count()));

    // 九、动画模式把文字拖进容器也不留命令（与移动/旋转同口径）。
    CanvasScene containerScene;
    QUndoStack containerUndo;
    containerScene.SetUndoStack(&containerUndo);
    containerScene.SetMode(ToolMode::EDIT);
    ShapeAbstractItem* box = ShapeFactory::Create(ShapeType::RECTANGLE);
    TextItem* label = new TextItem();
    containerScene.AddItemsWithUndo({box, label}, QStringLiteral("Add"));
    const int containerBase = containerUndo.count();
    containerScene.SetMode(ToolMode::ANIMATION);
    containerScene.SetTextContainer(label, box->Uid(), QStringLiteral("Bind text"));
    ctx.Check(containerUndo.count() == containerBase,
              QStringLiteral("Binding text to a container in animation mode leaves the undo stack alone"),
              QStringLiteral("count=%1").arg(containerUndo.count()));

    // 十、粘贴保留动画，且 pos 帧跟着副本整体平移（否则开播就飞回原件位置）。
    CanvasScene pasteScene;
    QUndoStack pasteUndo;
    pasteScene.SetUndoStack(&pasteUndo);
    pasteScene.SetMode(ToolMode::EDIT);
    ShapeAbstractItem* source = ShapeFactory::Create(ShapeType::RECTANGLE);
    source->setPos(0.0, 0.0);
    animation::Clip sourceClip;
    animation::SetFrame(sourceClip.pos, 0.0, QPointF(0.0, 0.0), animation::Easing::LINEAR);
    animation::SetFrame(sourceClip.pos, 1.0, QPointF(100.0, 0.0), animation::Easing::LINEAR);
    source->SetAnimation(sourceClip);
    pasteScene.AddItemsWithUndo({source}, QStringLiteral("Add"));
    const int pasteBase = pasteUndo.count();
    const QJsonArray payload{source->ToJson()};
    const int pasted = pasteScene.PasteClipboardItems(payload, QJsonObject());
    ctx.Check(pasted == 1 && pasteUndo.count() == pasteBase + 1,
              QStringLiteral("Pasting an animated item adds one command"), QStringLiteral("pasted=%1").arg(pasted));
    CanvasItem* copy = nullptr;
    const QList<CanvasItem*> afterPaste = pasteScene.CanvasItems();
    for (CanvasItem* candidate : afterPaste) {
        if (candidate != source) {
            copy = candidate;
        }
    }
    if (copy) {
        const QList<animation::PosFrame> frames = copy->Animation().pos;
        const qreal span = frames.size() == 2 ? frames.last().v.x() - frames.first().v.x() : 0.0;
        ctx.Check(frames.size() == 2 && qAbs(frames.first().v.x() - copy->pos().x()) < 0.001,
                  QStringLiteral("Pasted animation frames move with the copy"),
                  QStringLiteral("frameX=%1 posX=%2")
                      .arg(frames.isEmpty() ? -1.0 : frames.first().v.x())
                      .arg(copy->pos().x()));
        ctx.Check(qAbs(span - 100.0) < 0.001, QStringLiteral("Pasted animation keeps its travel distance"),
                  QStringLiteral("span=%1").arg(span));
    }

    // 十一、画布级汇总：末帧取最大值，删掉带轨道的图元后立刻归零。
    CanvasScene summaryScene;
    QUndoStack summaryUndo;
    summaryScene.SetUndoStack(&summaryUndo);
    summaryScene.SetMode(ToolMode::EDIT);
    ShapeAbstractItem* fast = ShapeFactory::Create(ShapeType::RECTANGLE);
    ShapeAbstractItem* slow = ShapeFactory::Create(ShapeType::RECTANGLE);
    summaryScene.AddItemsWithUndo({fast, slow}, QStringLiteral("Add"));
    animation::Clip fastClip;
    animation::SetFrame(fastClip.pos, 0.0, QPointF(0.0, 0.0), animation::Easing::LINEAR);
    animation::SetFrame(fastClip.pos, 1.0, QPointF(10.0, 0.0), animation::Easing::LINEAR);
    fast->SetAnimation(fastClip);
    animation::Clip slowClip;
    animation::SetFrame(slowClip.rotation, 0.0, 0.0, animation::Easing::LINEAR);
    animation::SetFrame(slowClip.rotation, 2.5, 90.0, animation::Easing::LINEAR);
    slow->SetAnimation(slowClip);
    ctx.Check(qAbs(summaryScene.AnimationEndTime() - 2.5) < 0.001,
              QStringLiteral("Canvas end time is the largest track end"),
              QStringLiteral("end=%1").arg(summaryScene.AnimationEndTime()));
    summaryScene.RemoveItemsWithUndo({slow});
    ctx.Check(qAbs(summaryScene.AnimationEndTime() - 1.0) < 0.001 && summaryScene.HasAnimation(),
              QStringLiteral("Removing the longest item shortens the canvas end"));
    summaryScene.RemoveItemsWithUndo({fast});
    ctx.Check(!summaryScene.HasAnimation(), QStringLiteral("Removing the last animated item clears HasAnimation"));

    // 十二、无轨道的图元不被求值触碰；size 永远不参与。
    CanvasScene mixScene;
    QUndoStack mixUndo;
    mixScene.SetUndoStack(&mixUndo);
    mixScene.SetMode(ToolMode::EDIT);
    ShapeAbstractItem* animatedItem = ShapeFactory::Create(ShapeType::RECTANGLE);
    ShapeAbstractItem* staticItem = ShapeFactory::Create(ShapeType::RECTANGLE);
    staticItem->setPos(300.0, 300.0);
    mixScene.AddItemsWithUndo({animatedItem, staticItem}, QStringLiteral("Add"));
    animatedItem->SetAnimation(fastClip);
    animatedItem->SetContentSize(QSizeF(160.0, 90.0));
    const QSizeF sizeBefore = animatedItem->ContentSize();
    mixScene.ApplyPoseAt(1.0);
    ctx.Check(qAbs(staticItem->pos().x() - 300.0) < 0.001,
              QStringLiteral("Items without tracks are not written by ApplyPoseAt"),
              QStringLiteral("x=%1").arg(staticItem->pos().x()));
    ctx.Check(mixScene.AnimatedItems().size() == 1, QStringLiteral("Only tracked items belong to the evaluation set"),
              QStringLiteral("count=%1").arg(mixScene.AnimatedItems().size()));
    ctx.Check(animatedItem->ContentSize() == sizeBefore, QStringLiteral("Size never takes part in evaluation"));

    // 十三、摆姿势不入栈，所以不置脏。
    mixUndo.setClean();
    const bool cleanBefore = mixUndo.isClean();
    mixScene.SetMode(ToolMode::ANIMATION);
    const ItemPlacementList poseBefore{{animatedItem, animatedItem->pos(), animatedItem->ContentSize()}};
    animatedItem->setPos(animatedItem->pos() + QPointF(8.0, 0.0));
    const ItemPlacementList poseAfter{{animatedItem, animatedItem->pos(), animatedItem->ContentSize()}};
    mixScene.PushGeometry(poseBefore, poseAfter, QStringLiteral("Move item"));
    ctx.Check(cleanBefore && mixUndo.isClean(), QStringLiteral("Posing in animation mode does not dirty the document"),
              QStringLiteral("clean=%1").arg(mixUndo.isClean()));

    // 十四、循环开关入栈、可撤销，并随画布落盘往返。
    CanvasLoopCommand* loopCommand = new CanvasLoopCommand(&mixScene, false, true, QStringLiteral("Loop animation"));
    mixUndo.push(loopCommand);
    ctx.Check(mixScene.AnimationLoop(), QStringLiteral("Enabling loop pushes a command"));
    mixUndo.undo();
    ctx.Check(!mixScene.AnimationLoop(), QStringLiteral("Undoing the loop command turns it back off"));
    mixScene.SetAnimationLoop(true);
    const QJsonObject canvasJson = mixScene.ToJson();
    ctx.Check(canvasJson.value(QStringLiteral("animationLoop")).toBool(),
              QStringLiteral("Canvas JSON carries animationLoop"));
    CanvasScene reloaded;
    QString reloadError;
    const bool reloadOk = reloaded.FromJson(canvasJson, &reloadError);
    ctx.Check(reloadOk && reloaded.AnimationLoop(), QStringLiteral("Reloading the canvas restores animationLoop"),
              reloadError);

    // 十五、60s 上限含端点；越界的帧在读入时丢弃。
    ctx.Check(animation::FrameIndex(animation::MAX_DURATION_SECONDS) == animation::MAX_FRAME_INDEX,
              QStringLiteral("60s is exactly the last frame index"));
    QJsonObject overClip;
    QJsonArray overTracks;
    QJsonObject overTrack;
    QJsonArray overFrames;
    overFrames.append(QJsonObject{{QStringLiteral("t"), 61.0},
                                  {QStringLiteral("v"), QJsonArray{1.0, 2.0}},
                                  {QStringLiteral("easing"), QStringLiteral("linear")}});
    overFrames.append(QJsonObject{{QStringLiteral("t"), 30.0},
                                  {QStringLiteral("v"), QJsonArray{3.0, 4.0}},
                                  {QStringLiteral("easing"), QStringLiteral("linear")}});
    overTrack.insert(QStringLiteral("prop"), QStringLiteral("pos"));
    overTrack.insert(QStringLiteral("frames"), overFrames);
    overTracks.append(overTrack);
    overClip.insert(QStringLiteral("tracks"), overTracks);
    const animation::Clip clamped = animation::FromJson(overClip);
    ctx.Check(clamped.pos.size() == 1 && qAbs(clamped.pos.first().t - 30.0) < 0.001,
              QStringLiteral("Frames past 60s are dropped on load"),
              QStringLiteral("frames=%1").arg(clamped.pos.size()));

    // 十六、首帧不在 0s：0 之前钳制为首帧值，退出不跳。
    animation::Clip lateClip;
    animation::SetFrame(lateClip.pos, 1.0, QPointF(10.0, 0.0), animation::Easing::LINEAR);
    animation::SetFrame(lateClip.pos, 2.0, QPointF(20.0, 0.0), animation::Easing::LINEAR);
    ctx.Check(qAbs(animation::EvalPos(lateClip.pos, 0.0).x() - 10.0) < 0.001,
              QStringLiteral("Before the first keyframe the value is clamped to it, not to zero"),
              QStringLiteral("x=%1").arg(animation::EvalPos(lateClip.pos, 0.0).x()));

    // 十七、旋转线性走数值，不绕最短路径（350° → 10° 的中点应是 180°，不是 0°）。
    QList<animation::NumFrame> spin;
    animation::SetFrame(spin, 0.0, 350.0, animation::Easing::LINEAR);
    animation::SetFrame(spin, 1.0, 10.0, animation::Easing::LINEAR);
    ctx.Check(qAbs(animation::EvalNum(spin, 0.5) - 180.0) < 0.001,
              QStringLiteral("Rotation interpolates numerically without taking the short way round"),
              QStringLiteral("angle=%1").arg(animation::EvalNum(spin, 0.5)));

    // 十八、透明度求值夹在 0–1。
    CanvasScene alphaScene;
    QUndoStack alphaUndo;
    alphaScene.SetUndoStack(&alphaUndo);
    alphaScene.SetMode(ToolMode::EDIT);
    ShapeAbstractItem* faded = ShapeFactory::Create(ShapeType::RECTANGLE);
    alphaScene.AddItemsWithUndo({faded}, QStringLiteral("Add"));
    animation::Clip alphaClip;
    animation::SetFrame(alphaClip.opacity, 0.0, 1.0, animation::Easing::LINEAR);
    animation::SetFrame(alphaClip.opacity, 1.0, 3.0, animation::Easing::LINEAR);
    faded->SetAnimation(alphaClip);
    alphaScene.ApplyPoseAt(1.0);
    ctx.Check(qAbs(faded->ItemOpacity() - 1.0) < 0.001, QStringLiteral("Opacity evaluation is clamped to 1"),
              QStringLiteral("opacity=%1").arg(faded->ItemOpacity()));

    // 十九、无轨道但被摆过姿势的图元：文件写进入时的快照，停止时也回快照。
    CanvasScene snapshotScene;
    QUndoStack snapshotUndo;
    snapshotScene.SetUndoStack(&snapshotUndo);
    snapshotScene.SetMode(ToolMode::EDIT);
    ShapeAbstractItem* posedOnly = ShapeFactory::Create(ShapeType::RECTANGLE);
    posedOnly->setPos(0.0, 0.0);
    snapshotScene.AddItemsWithUndo({posedOnly}, QStringLiteral("Add"));
    posedOnly->setSelected(true);
    snapshotScene.PreparePoseOverride();
    snapshotScene.SetMode(ToolMode::ANIMATION);
    posedOnly->setPos(500.0, 500.0);
    const QJsonObject posedJson = posedOnly->ToJson();
    ctx.Check(qAbs(posedJson.value(QStringLiteral("x")).toDouble(-1.0)) < 0.001,
              QStringLiteral("An untracked but posed item saves its entry snapshot, not the live pose"),
              QStringLiteral("x=%1").arg(posedJson.value(QStringLiteral("x")).toDouble(-1.0)));
    snapshotScene.SettlePlaybackStop();
    ctx.Check(qAbs(posedOnly->pos().x()) < 0.001, QStringLiteral("Stop restores the snapshot for untracked items"),
              QStringLiteral("x=%1").arg(posedOnly->pos().x()));

    // 二十、撤销掉最后一次打帧后，画布不再被认为有动画。
    ctx.Check(!scene.HasAnimation(), QStringLiteral("Undoing the only keyframe clears HasAnimation"),
              QStringLiteral("end=%1").arg(scene.AnimationEndTime()));
    // 二十一、播放服务：时长 0 不启动、实测毫秒推进、循环关停末帧、停止回撰写态。
    {
        MainWindow playWindow;
        CanvasScene* playScene = playWindow.Scene();
        AnimationPlaybackService* playback = playWindow.Animation();
        ctx.Check(playback != nullptr, QStringLiteral("The window owns a playback service"));
        if (playback && playScene) {
            playback->Play();
            ctx.Check(!playScene->IsPlaying(), QStringLiteral("A canvas without animation cannot start playing"));

            ShapeAbstractItem* mover = ShapeFactory::Create(ShapeType::RECTANGLE);
            playScene->AddItemsWithUndo({mover}, QStringLiteral("Add"));
            animation::Clip moveClip;
            animation::SetFrame(moveClip.pos, 0.0, QPointF(0.0, 0.0), animation::Easing::LINEAR);
            animation::SetFrame(moveClip.pos, 1.0, QPointF(100.0, 0.0), animation::Easing::LINEAR);
            mover->SetAnimation(moveClip);

            playback->Play();
            ctx.Check(playScene->IsPlaying(), QStringLiteral("Play() enters the running state"));
            playback->AdvanceForTest(500);
            ctx.Check(qAbs(playScene->AnimationTime() - 0.5) < 0.02,
                      QStringLiteral("Advance follows the injected milliseconds"),
                      QStringLiteral("t=%1").arg(playScene->AnimationTime()));
            ctx.Check(qAbs(mover->pos().x() - 50.0) < 2.5, QStringLiteral("Advancing moves the item along its track"),
                      QStringLiteral("x=%1").arg(mover->pos().x()));

            // 循环关：到末帧停住并保持播放态（可再按空格从头播）。
            playback->AdvanceForTest(600);
            ctx.Check(!playScene->IsPlaying() && qAbs(playScene->AnimationTime() - 1.0) < 0.001,
                      QStringLiteral("With loop off playback stops on the last frame"),
                      QStringLiteral("t=%1").arg(playScene->AnimationTime()));

            playback->Stop();
            ctx.Check(!playScene->IsPlaybackActive() && qAbs(mover->pos().x()) < 0.001,
                      QStringLiteral("Stop settles back to Eval(0)"), QStringLiteral("x=%1").arg(mover->pos().x()));

            // 循环开：越过末帧回到区间内，且仍在播。
            playScene->SetAnimationLoop(true);
            playback->Play();
            playback->AdvanceForTest(1500);
            ctx.Check(playScene->IsPlaying() && playScene->AnimationTime() < 1.0,
                      QStringLiteral("With loop on playback wraps instead of stopping"),
                      QStringLiteral("t=%1 playing=%2").arg(playScene->AnimationTime()).arg(playScene->IsPlaying()));
            playback->Stop();
        }
    }

    // 二十二、A 的门槛与进出：空画布不进、有选中可进、退出结算姿态。
    {
        MainWindow modeWindow;
        CanvasScene* modeScene = modeWindow.Scene();
        CanvasView* modeView = modeWindow.View();
        ctx.Check(modeScene != nullptr && modeView != nullptr, QStringLiteral("The window exposes scene and view"));
        if (modeScene && modeView) {
            modeView->SetMode(ToolMode::EDIT);
            modeScene->clearSelection();
            modeWindow.ToggleAnimationMode();
            ctx.Check(modeView->mode() != ToolMode::ANIMATION, QStringLiteral("An empty canvas refuses animation mode"),
                      QStringLiteral("mode=%1").arg(static_cast<int>(modeView->mode())));

            ShapeAbstractItem* solo = ShapeFactory::Create(ShapeType::RECTANGLE);
            modeScene->AddItemsWithUndo({solo}, QStringLiteral("Add"));
            solo->setSelected(true);
            modeWindow.ToggleAnimationMode();
            ctx.Check(modeView->mode() == ToolMode::ANIMATION,
                      QStringLiteral("A enters animation mode when something is selected"));
            ctx.Check(solo->pos().x() == 0.0, QStringLiteral("Entering animation mode does not move the item"));

            // 滑杆 seek 即预览：拖到 1s 的刻度，图元必须站在那一帧的精确姿态上。
            animation::Clip seekClip;
            animation::SetFrame(seekClip.pos, 0.0, QPointF(0.0, 0.0), animation::Easing::LINEAR);
            animation::SetFrame(seekClip.pos, 1.0, QPointF(120.0, 40.0), animation::Easing::LINEAR);
            solo->SetAnimation(seekClip);
            modeWindow.Animation()->SetTime(1.0);
            ctx.Check(qAbs(solo->pos().x() - 120.0) < 0.001 && qAbs(solo->pos().y() - 40.0) < 0.001,
                      QStringLiteral("Seeking to a keyframe in animation mode shows that keyframe's pose"),
                      QStringLiteral("x=%1 y=%2").arg(solo->pos().x()).arg(solo->pos().y()));

            // 末帧之后再微调：这一刻以后没有帧，图元不该被拽回末帧位置。
            solo->setPos(77.0, 33.0);
            modeWindow.Animation()->SetTime(1.5);
            ctx.Check(qAbs(solo->pos().x() - 77.0) < 0.001 && qAbs(solo->pos().y() - 33.0) < 0.001,
                      QStringLiteral("Past the last keyframe the posed position is held, not snapped back"),
                      QStringLiteral("x=%1 y=%2").arg(solo->pos().x()).arg(solo->pos().y()));
            // 回到有帧的区间内仍要按轨道写回，hold 只作用于尾巴。
            modeWindow.Animation()->SetTime(0.5);
            ctx.Check(qAbs(solo->pos().x() - 60.0) < 0.001,
                      QStringLiteral("Back inside the range the pose follows the track again"),
                      QStringLiteral("x=%1").arg(solo->pos().x()));

            solo->setPos(200.0, 0.0);
            modeWindow.ToggleAnimationMode();
            ctx.Check(modeView->mode() == ToolMode::EDIT, QStringLiteral("A leaves animation mode"));
            ctx.Check(qAbs(solo->pos().x()) < 0.001,
                      QStringLiteral("Leaving animation mode settles the posed item back"),
                      QStringLiteral("x=%1").arg(solo->pos().x()));
        }
    }

    // 二十三、时间滑杆的量程：默认 10 秒，临近末尾续 5 秒，封顶 60 秒。
    {
        AnimationTimeSlider slider;
        ctx.Check(slider.maximum() == 10 * animation::FRAMES_PER_SECOND,
                  QStringLiteral("The time slider starts at ten seconds"),
                  QStringLiteral("max=%1").arg(slider.maximum()));
        slider.EnsureSpanFor(slider.maximum() - 1);
        ctx.Check(slider.maximum() == 15 * animation::FRAMES_PER_SECOND,
                  QStringLiteral("Nearing the end extends the span by five seconds"),
                  QStringLiteral("max=%1").arg(slider.maximum()));
        slider.EnsureSpanFor(animation::MAX_FRAME_INDEX);
        ctx.Check(slider.maximum() == animation::MAX_FRAME_INDEX,
                  QStringLiteral("The span never grows past sixty seconds"),
                  QStringLiteral("max=%1").arg(slider.maximum()));
    }

    // 二十四、动画导出/导入：clip 往返不丢轨道与缓动；导入命令可撤销、重做可恢复。
    {
        MainWindow ioWindow;
        CanvasScene* ioScene = ioWindow.Scene();
        if (ioScene) {
            ShapeAbstractItem* author = ShapeFactory::Create(ShapeType::RECTANGLE);
            ioScene->AddItemsWithUndo({author}, QStringLiteral("Add"));
            animation::Clip original;
            animation::SetFrame(original.pos, 0.0, QPointF(0.0, 0.0), animation::Easing::LINEAR);
            animation::SetFrame(original.pos, 1.0, QPointF(120.0, 40.0), animation::Easing::SMOOTH);
            animation::SetFrame(original.rotation, 0.5, 45.0, animation::Easing::SMOOTH);
            animation::SetFrame(original.opacity, 2.0, 0.8, animation::Easing::LINEAR);
            author->SetAnimation(original);
            // 导出走 ToJson → FromJson 这条已验证的路径：三条轨道、数值与缓动都必须原样过桥。
            const animation::Clip roundtrip = animation::FromJson(animation::ToJson(original));
            ctx.Check(roundtrip.pos.size() == 2 && roundtrip.rotation.size() == 1 && roundtrip.opacity.size() == 1,
                      QStringLiteral("The exported clip keeps every track"),
                      QStringLiteral("pos=%1 rot=%2 opa=%3")
                          .arg(roundtrip.pos.size())
                          .arg(roundtrip.rotation.size())
                          .arg(roundtrip.opacity.size()));
            ctx.Check(qAbs(roundtrip.pos.last().v.x() - 120.0) < 1e-9 &&
                          qAbs(roundtrip.pos.last().v.y() - 40.0) < 1e-9 &&
                          roundtrip.pos.last().easing == animation::Easing::SMOOTH,
                      QStringLiteral("The exported clip keeps values and easing"),
                      QStringLiteral("x=%1 easing=%2")
                          .arg(roundtrip.pos.isEmpty() ? -1.0 : roundtrip.pos.last().v.x())
                          .arg(roundtrip.pos.isEmpty() ? -1 : static_cast<int>(roundtrip.pos.last().easing)));

            // 导入语义：同一个 clip 经 ItemAnimationCommand 整体落到第二个图元，一步撤销、一步重做。
            ShapeAbstractItem* receiver = ShapeFactory::Create(ShapeType::RECTANGLE);
            ioScene->AddItemsWithUndo({receiver}, QStringLiteral("Add"));
            QUndoStack* ioUndo = ioScene->UndoStack();
            if (ioUndo) {
                ioUndo->push(new ItemAnimationCommand(ioScene, receiver, receiver->Animation(), roundtrip,
                                                      QStringLiteral("Import animation")));
                ctx.Check(receiver->Animation().pos.size() == 2 && !receiver->Animation().rotation.isEmpty() &&
                              !receiver->Animation().opacity.isEmpty(),
                          QStringLiteral("Importing applies the whole clip to the target"));
                ioUndo->undo();
                ctx.Check(receiver->Animation().IsEmpty(), QStringLiteral("Undoing the import removes the animation"));
                ioUndo->redo();
                ctx.Check(receiver->Animation().pos.size() == 2,
                          QStringLiteral("Redo restores the imported animation"));
            }
        }
    }
}
