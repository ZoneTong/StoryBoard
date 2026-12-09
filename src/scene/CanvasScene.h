#pragma once

#include "items/CanvasTypes.h"
#include "items/ItemSnapshot.h"
#include "items/ItemStack.h"
#include "scene/AnimationDomain.h"
#include "scene/GroupDomain.h"
#include "scene/GroupState.h"
#include "scene/ItemNameService.h"
#include "scene/LayerDomain.h"

#include <QGraphicsScene>
#include <QHash>
#include <QImage>
#include <QJsonArray>
#include <QJsonObject>
#include <QList>
#include <QPointer>
#include <QRectF>
#include <QSet>
#include <QSizeF>

class QUndoStack;
class CanvasItem;
class TextItem;
class StraightLineItem;
class QFont;
class QPainter;
class QStyleOptionGraphicsItem;
struct TextItemState;

class CanvasScene : public QGraphicsScene {
    Q_OBJECT
  public:
    explicit CanvasScene(QObject* parent = nullptr);
    ~CanvasScene() override;

    void SetUndoStack(QUndoStack* stack);
    QUndoStack* UndoStack() const { return m_undoStack; }

    ToolMode mode() const { return m_mode; }
    void SetMode(ToolMode mode);

    // 播放态是会话级状态，不是 ToolMode：与模式解耦。
    // IsPlaying() = 推进中（时钟在走）；IsPreviewPaused() = 预览暂停（播放态暂停且不在动画模式，只读）。
    // 动画暂停（播放态暂停且在动画模式）两者均为 false，因此可写、可选中。
    bool IsPlaying() const { return m_playing; }
    bool IsPreviewPaused() const { return m_previewPaused; }
    bool IsPlaybackActive() const { return m_playbackActive; }
    // run=true 进入推进；run=false 停在当前时刻（暂停态由当前 mode 决定可写与否）。
    void SetPlaybackRunning(bool run);
    // 退出播放态（停止）：标志清零并重算可交互性。
    void LeavePlayback();

    // ---- 画布动画 ----
    bool HasAnimation() const;
    qreal AnimationEndTime() const;
    // 求值集合 = 带轨道的图元；播放 tick / scrub 只碰它们。
    QList<CanvasItem*> AnimatedItems() const;
    // 把时刻 t 的轨道取值写进全部带轨道的图元（单一求值口）。
    // holdPastLast 透传给逐图元求值：超过末帧的属性不再钳制，保留用户刚摆的位置。
    void ApplyPoseAt(qreal t, bool holdPastLast = false);
    // 四项快照：进入播放态/动画模式时抓，停止时按属性逐项还原。
    void CapturePlaybackPoses(const QList<CanvasItem*>& items);
    // 选中集合：进入播放态时记下，停止 / 动画暂停时按它恢复显示。
    // 进入姿态覆盖态（播放或动画模式）：快照范围 = 选中 ∪ 带轨道，并挂起派生同步。
    void PreparePoseOverride();
    void CapturePlaybackSelection();
    void ShowPlaybackSelection();
    void ClearPlaybackSelection() { m_playbackSelection.clear(); }
    // 停止结算：按属性逐项还原（有轨道 → Eval(0)；无轨道 → 快照；size 不动），
    // 恢复交互与选中，再统一跑一次派生同步。
    void SettlePlaybackStop();
    bool PlaybackPoseFor(const CanvasItem* item, animation::PlaybackPose* pose) const;
    void ClearPlaybackPoses();
    // 当前 live 值是否已被动画姿态覆盖（文件写出据此取快照）。
    bool IsPoseOverridden() const { return m_playbackActive || m_mode == ToolMode::ANIMATION; }
    // 动画模式下摆过姿态但还没打帧：退出模式会把它还原，据此给一句提示。
    bool PoseEdited() const { return m_poseEdited; }
    void SetPoseEdited() { m_poseEdited = true; }
    void ClearPoseEdited() { m_poseEdited = false; }
    bool AnimationLoop() const { return m_animationLoop; }
    // 当前滑杆时刻：打帧后对齐、undo 后回写都按它取值，不另存一份。
    qreal AnimationTime() const { return m_animationTime; }
    void SetAnimationTime(qreal t) { m_animationTime = t; }
    void SetAnimationLoop(bool loop) { m_animationLoop = loop; }
    // 派生几何（绑定箭头 / 容器文字）统一入口：挂起窗口内不重算。
    void SyncDerivedGeometry();
    void SetDerivedSyncSuspended(bool suspended) { m_suspendDerivedSync = suspended; }
    bool IsDerivedSyncSuspended() const { return m_suspendDerivedSync; }

    QSizeF CanvasSize() const { return m_canvasSize; }
    QPointF CanvasOrigin() const { return m_canvasOrigin; }
    QRectF CanvasRect() const;
    void ApplyCanvasSize(const QSizeF& size);
    void SetCanvasSizeWithUndo(const QSizeF& size);
    // Canvas geometry includes the origin so the canvas can be stretched from
    // any edge; apply* is live (drag) and commit* pushes one undo step.
    void ApplyCanvasRect(const QRectF& rect);
    void SetCanvasRectWithUndo(const QRectF& rect);
    void CommitCanvasRect(const QRectF& before);

    CanvasBackground canvasBackground() const { return m_background; }
    void SetCanvasBackground(const CanvasBackground& background);
    void ReplaceCanvasBackground(const CanvasBackground& background, const QString& text = QString());

    bool ShowGrid() const { return m_showGrid; }
    void SetShowGrid(bool enabled);

    QRectF ContentRect() const;
    // 单个图层上可见图元并集的最小包围框；图层不存在或没有图元时返回空矩形。
    QRectF LayerContentRect(int layerId) const;
    void UpdateSceneExtent();
    // 只动了几件时的包围框快速路径：按图元当前外包判断是否需要扩，省掉全场景重算。
    void UpdateSceneExtentForItems(const QList<CanvasItem*>& items);
    // 视图缩放后刷新图元的 boundingRect（旋转手柄等屏幕尺寸相关几何）。
    void RefreshViewDependentGeometry();

    QList<CanvasItem*> CanvasItems() const;
    int CanvasItemCount() const;
    // 绑定跟随：箭头端点在目标图形移动 / 缩放后重新贴回目标边缘，容器文字回到容器中心。
    // 只在交互提交后调用，不参与逐帧重绘，避免递归改几何。
    void SyncArrowBindings();
    void SyncContainerTexts();
    // 单段容器文字：按容器当前位置与宽度重排；没有容器时什么都不做。
    void SyncContainerText(TextItem* text);
    // 文字中心落在哪个图形上（自上而下取第一个可编辑图形），用于拖拽落入时自动绑定。
    CanvasItem* ContainerShapeForText(const TextItem* text) const;
    // 绑定 / 解绑容器文字，整体一条撤销记录。解绑保留文字当前位置与尺寸。
    bool SetTextContainer(TextItem* text, const QString& containerUid, const QString& label);
    // 拖拽提交用：显式给出拖拽前的 uid 与文字快照，撤销回到拖拽前的位置与归属。
    bool SetTextContainer(TextItem* text, const QString& containerUid, const QString& beforeUid,
                          const TextItemState& beforeState, const QString& label);
    // 两端都绑定图形的直线切换走线形态（0 直连 / 1 折线），形态与几何一条撤销记录。
    bool SetStraightLineRoute(StraightLineItem* line, int route, const QString& text);
    CanvasItem* ItemByUid(const QString& uid) const;
    // 画箭头 / 拖端点时的吸附候选，只影响视图高亮，不写进文档。
    void SetBindingHighlight(CanvasItem* item);
    CanvasItem* BindingHighlight() const { return m_bindingHighlight; }
    // 绑定落点：沿目标图形真实轮廓取点，再沿图形中心到该点的方向让开 gap。
    // focus 是轮廓弧长的归一化参数；-1 表示按 from 取最近轮廓点（特征点附近会校准）。
    // 不再保留旧版外接矩形周长 focus 的兼容逻辑。
    static QPointF AttachmentPoint(const CanvasItem* target, const QPointF& from, qreal gap, qreal focus = -1.0);
    // 场景点投影到图元真实轮廓后的归一化弧长参数；无轮廓返回 0。
    static qreal OutlineFocusForPoint(const CanvasItem* target, const QPointF& point);
    // 可绑定的图形：点落在图形内，或离内容框边缘不超过 maxDistance；按叠放自上而下取第一个。
    CanvasItem* BindableShapeAt(const QPointF& scenePos, qreal maxDistance) const;
    // 需求 32：给所有还没有自定义名称的图元补上“类型 1 / 类型 2 …”自动名称。
    // 同时修复载入文件里已有的重名条目，保证画布内名称唯一。
    void AssignAutoItemNames();
    QList<CanvasItem*> SelectedCanvasItems() const;
    // 图元析构时把自身从选中排序缓存清出（QPointer 惰性清理在接连析构下不安全）。
    void ForgetItem(CanvasItem* item);
    // 选择顺序：先选中的在前，框选时按场景叠放顺序（最底层在前）记录。
    // 合并图元的「剪除」以最先选中的图元为底，框选时以最底层为底。
    QList<CanvasItem*> SelectionOrder() const;
    // 名称只按画布内图元的 Name() 比较；空名称不占用唯一名额。
    bool IsItemNameAvailable(const QString& name, const CanvasItem* except = nullptr) const;
    // 按“类型 1 / 类型 2 …”生成类型专属的自动名称；用于新建图元与空名称补名。
    QString UniqueItemName(const QString& base, const CanvasItem* except = nullptr) const;
    // 在已有名称基础上生成唯一副本名称：Hero panel → Hero panel 2，矩形 1 → 矩形 2。
    QString UniqueItemNameFor(const QString& requested, const CanvasItem* except = nullptr) const;
    // 复制当前选中的可编辑图元（同层、偏移一点、名称自动取唯一值），整体一条撤销记录。
    // 返回实际生成的副本数量。
    int DuplicateSelectedItems();
    // 锁定 / 链接：选中集合里任意图元都能改（含已锁定），各记一条撤销记录。
    // 返回实际发生变化的图元数量。
    int SetSelectedItemsLocked(bool locked);
    int SetSelectedItemsLink(const QString& link);
    // 供右键菜单 / 属性面板写单个或指定集合使用。
    int SetItemsLocked(const QList<CanvasItem*>& items, bool locked);
    int SetItemsLink(const QList<CanvasItem*>& items, const QString& link);
    // 剪贴板：把选中的可编辑图元序列化成 JSON 数组；粘贴时按数组重建并偏移选中。
    QJsonArray ClipboardItems() const;
    // 剪贴板信封：{format, version, items, images}。图片只收被选中图元实际引用的条目，
    // 跨标签 / 跨实例粘贴时按 id 回填像素，不丢图片填充。
    QJsonObject ClipboardPayload() const;
    int PasteClipboardItems(const QJsonArray& items, const QJsonObject& images = QJsonObject());
    // 方向键微调：按 delta 移动选中的可编辑图元，整体一条撤销记录，返回移动数量。
    int NudgeSelected(const QPointF& delta);

    // 分组：只允许同层、至少两个可编辑图元。移动任意组员时整组移动，
    // 但组员仍可单独选中并编辑属性。reason 非空时写出失败原因（§7.8 枚举）。
    bool CanGroupSelectedItems(GroupFailureReason* reason = nullptr) const;
    bool CanUngroupSelectedItems() const;
    int GroupSelectedItems(GroupFailureReason* reason = nullptr);
    int UngroupSelectedItems();
    QList<CanvasItem*> ItemsInGroup(int groupId) const;
    // 分组有层级：组本身还能被更外层的组包住。outermostGroup 沿父链找到最外层组，
    // itemsInGroupTree 返回该组及其所有嵌套子组里的图元。
    int ParentGroup(int groupId) const;
    int OutermostGroup(int groupId) const;
    QList<CanvasItem*> ItemsInGroupTree(int groupId) const;
    // §7.5 / D6：组内成员不允许单独换层。整棵组树的成员都被选中时视为“整组换层”，
    // 允许放行；同层内的层内高度调整不受此限制。
    bool CanMoveItemToLayer(const CanvasItem* item, int layerId) const;
    // 被拒绝的操作统一从这里提示，界面层决定展示时长。
    void NotifyGroupLayerBlocked();
    // 单击组内任意图元时选中整棵组树；返回 true 表示该图元属于某个组。
    bool SelectGroupOfItem(CanvasItem* item);
    QHash<int, int> GroupParents() const { return m_groups.Parents(); }
    void ApplyGroupParents(const QHash<int, int>& parents);
    void ApplyGroupIds(const QList<CanvasItem*>& items, const QList<int>& groupIds);
    // 插入即成组（圆柱体的面图元）：给 items 分配新组号并落组，
    // 不占撤销记录——插入本身的 addItemsWithUndo 已经是一条撤销。
    // reason 非空时写出失败原因；失败时返回 0 且不改动 items。
    // nameBase 非空时以其为组名 base 补后缀；为空时按“组 N”自动编号。
    int AssignNewGroup(const QList<CanvasItem*>& items, GroupFailureReason* reason = nullptr,
                       const QString& nameBase = QString());
    // 导入多图元自定义图形用：同样分配新组，但把成员归属 / 组名 / 父子关系推成一条
    // GroupCommand，调用方再用 beginMacro 与插入合并成一条撤销——撤销插入时组记录
    // 一并回退，重做时组名也随图元一起回来，不留在场景里的孤儿组。
    int AssignNewGroupWithUndo(const QList<CanvasItem*>& items, GroupFailureReason* reason, const QString& nameBase,
                               const QString& text);

    // ---- 组模型（§7.2）：组不是 QGraphicsItem，只在场景里登记组名 / 父子关系 ----
    // 组名在文档范围内唯一（trimmed 后大小写不敏感）；groupId <= 0 返回空名。
    QString GroupName(int groupId) const;
    bool IsGroupNameAvailable(const QString& name, int exceptGroupId = 0) const;
    // 按 base 生成唯一组名：base 可用即用 base，否则补 2、3… 后缀。
    QString UniqueGroupName(const QString& base) const;
    QList<int> GroupIds() const;
    QList<int> ChildGroups(int groupId) const;
    QList<CanvasItem*> DirectMembers(int groupId) const;
    QList<CanvasItem*> AllLeafItems(int groupId) const;
    int MemberCount(int groupId) const;
    // 组框：所有成员 mapRectToScene(FrameRect()) 的并集；空组返回空矩形。
    QRectF GroupBounds(int groupId) const;
    bool IsGroupEmpty(int groupId) const;
    // 组所属图层：取组内成员唯一 LayerId；跨层或空组返回 BackgroundLayerId。
    int GroupLayerId(int groupId) const;
    bool IsOutermostGroup(int groupId) const;
    // 删除 / 剪切 / 解散 / 载入后清理没有叶子图元的空组（含其子组记录与组名）。
    void PruneEmptyGroups();
    // 重命名组：空名 / 重名不提交；合法时压一条撤销记录。
    bool RenameGroupWithUndo(int groupId, const QString& name);
    // 选中该组树下全部可编辑叶子图元，不改变当前活动图层。
    void SelectGroupById(int groupId);
    // 组名 / 父子关系快照：供删除命令与分组命令在撤销 / 重做时整体恢复。
    QHash<int, QString> GroupNames() const { return m_groups.Names(); }
    GroupState GroupSnapshot() const { return m_groups.Snapshot(); }
    void ApplyGroupNames(const QHash<int, QString>& names);
    void ApplyGroupRecords(const GroupState& groups);
    // 旧签名保留为薄转发，调用方逐步改用 GroupState。
    void ApplyGroupRecords(const QHash<int, QString>& names, const QHash<int, int>& parents);
    // 供组选框控制器判断：选中集合是否恰好是一个完整的最外层组。
    bool SelectionIsCompleteGroup(int* outGroupId = nullptr) const;
    // 完整整组选中时，成员自身的虚线框 / 手柄隐藏，由组选框统一绘制（§7.6）。
    bool HideMemberOverlay(CanvasItem* item) const;

    // 手动平滑：只处理编辑模式下选中的自由笔画，一次操作只占一条撤销记录。
    bool CanSmoothSelectedStrokes() const;
    int SmoothSelectedStrokes(qreal tolerance);

    static constexpr int BackgroundLayerId = 0;

    const QList<CanvasLayer>& Layers() const { return m_layerDomain.Layers(); }
    QList<CanvasLayer> UserLayers() const;
    int LayerCount() const { return m_layerDomain.Count(); }
    int UserLayerCount() const { return qMax(0, m_layerDomain.Count() - 1); }
    bool HasLayer(int layerId) const;
    CanvasLayer layer(int layerId) const;
    int LayerIndex(int layerId) const;
    int LayerItemCount(int layerId) const;
    QList<CanvasItem*> LayerItems(int layerId) const;
    bool IsLayerVisible(int layerId) const;
    bool SetLayerVisible(int layerId, bool visible);
    bool SetAllLayersVisible(bool visible);
    bool IsLayerLocked(int layerId) const;
    bool SetLayerLocked(int layerId, bool locked);
    // 可选中唯一口径：编辑/动画模式 + 图层可见未锁 + 非推进中 + 非预览暂停。
    // flag 计算（ApplyItemInteraction）与查询口（IsItemSelectable）都调它，避免两处公式漂移。
    bool CanSelectItem(const CanvasItem* item) const;
    // 可选中：编辑/动画模式、图层可见未锁即可，图元自身锁定不影响选中（锁定只拒改）。
    bool IsItemSelectable(const CanvasItem* item) const;
    // 可修改：在可选中之上再排除图元自身锁定；拖动、改属性、删除等都走这一条。
    bool IsItemEditable(const CanvasItem* item) const;
    // True when the active layer accepts new items (exists, visible, unlocked).
    bool IsActiveLayerWritable() const;
    int ActiveLayerId() const { return m_layerDomain.ActiveLayerId(); }
    void SetActiveLayer(int layerId);

    bool AddLayerWithUndo(const QString& name = QString());
    bool RemoveLayerWithUndo(int layerId, QString* errorMessage = nullptr);
    bool MoveLayerWithUndo(int layerId, int delta);
    // 拖拽排序：把图层移动到目标下标（用户图层区间，背景层固定在 0）；同下标不动作。
    bool MoveLayerToIndexWithUndo(int layerId, int targetIndex);
    bool RenameLayerWithUndo(int layerId, const QString& name);
    LayerStackState LayerState() const;
    void ApplyLayerState(const LayerStackState& state);

    int NextHeight(int layerId) const;
    bool LayerHeightsUnique(int layerId) const;
    bool AdjustItemHeight(CanvasItem* item, int delta, const QString& text = QString());
    bool MoveItemToAdjacentLayer(CanvasItem* item, int delta, const QString& text = QString());
    // 对当前选中的所有图元批量调整高度 / 图层，整体只占一条撤销记录。
    int AdjustSelectedHeights(int delta);
    int MoveSelectedItemsToAdjacentLayer(int delta);

    // 图层面板中被选中的图层。重叠图元命中时优先选择这些图层里的图元。
    void SetPreferredLayerIds(const QList<int>& ids);
    QList<int> PreferredLayerIds() const { return m_preferredLayerIds; }
    void ApplyItemStack(const ItemStackList& stack);

    bool ChangeTextWithUndo(TextItem* item, const QString& text, const QFont& font, const QColor& color,
                            const QString& commandText = QString());
    void ApplyTextState(TextItem* item, const TextItemState& state);

    void AddItemsWithUndo(const QList<CanvasItem*>& items, const QString& text,
                          const GroupState& groupsBefore = GroupState(), const GroupState& groupsAfter = GroupState());
    // 副本内的箭头绑定与容器文字引用按 uidRemap 改指到副本的新 uid；
    // 副本外、但当前场景里存在的目标保留（同文档复制），两边都没有的引用清空。
    void RemapCopiedReferences(const QList<CanvasItem*>& copies, const QHash<QString, QString>& uidRemap);
    void CommitNewItem(CanvasItem* item, const QString& text);
    // 批量挂载 / 摘除期间推迟场景包围框重算与重绘通知，整批结束后统一补一次，
    // 避免成千上万图元逐件触发一次全场景 ContentRect。
    void BeginDeferredUpdates();
    // 批量刷新期间置真：面板据此把逐次选中通知折叠成一次。
    bool IsDeferringUpdates() const { return m_deferDepth > 0; }
    void EndDeferredUpdates();
    // RAII 版本，异常安全；嵌套调用只在最外层生效。
    class DeferredUpdateScope {
      public:
        explicit DeferredUpdateScope(CanvasScene* scene);
        ~DeferredUpdateScope();
        DeferredUpdateScope(const DeferredUpdateScope&) = delete;
        DeferredUpdateScope& operator=(const DeferredUpdateScope&) = delete;

      private:
        CanvasScene* m_scene = nullptr;
    };
    // 删除一批图元并记成一条撤销记录（默认文案 "Delete item"）；没有撤销栈时直接摘除。
    void RemoveItemsWithUndo(const QList<CanvasItem*>& items);
    void AttachItem(CanvasItem* item);
    void DetachItem(CanvasItem* item);
    // 撤销栈把命令挤出上限后，命令独占的图元再没人能恢复，就地释放，
    // 不再一直挂在孤儿表里等到画布关闭。只释放确实处于孤儿状态的图元。
    void ReleaseOrphan(CanvasItem* item);
    // 推迟期间按当前图元一次性建名称 / 高度索引（不含 except 自己）。
    void EnsureDeferredIndexes(const CanvasItem* except);
    // 与 ItemHeightPlanner::NextHeight 同口径：先取最大高度 +1，层满时回填第一个空位。
    int NextDeferredHeight(int layerId, const QSet<int>& used) const;
    void DeleteSelected();
    void SelectAllItems();
    // mergeId 非空时命令标记为可合并（目前用于 nudge：连续方向键微调并成一条撤销记录）。
    void PushGeometry(const ItemPlacementList& before, const ItemPlacementList& after, const QString& text,
                      const QString& mergeId = QString());
    // 需求 35：旋转手柄与快捷键的撤销入口。
    void PushRotation(CanvasItem* item, qreal before, qreal after, const QString& text);
    // 组旋转：一条撤销记录同时覆盖成员角度与绕组心旋转后的位置（§7.7）。
    void PushGroupRotation(const QList<CanvasItem*>& items, const QList<qreal>& anglesBefore,
                           const QList<qreal>& anglesAfter, const ItemPlacementList& geometryBefore,
                           const ItemPlacementList& geometryAfter, const QString& text);
    int RotateSelected(qreal degrees, const QString& commandText = QString());
    // 左右（horizontal=true）/ 上下镜像选中的图元：绕选区并集框的中线翻转，
    // 位置沿轴镜像、旋转角取反、对应翻转位取反，一条撤销记录。
    int MirrorSelected(bool horizontal, const QString& commandText = QString());
    // 扇形 / 弧线 / 角度线三型互换：返回新图元（已挂进场景并选中），失败返回 nullptr。
    CanvasItem* ConvertItemType(CanvasItem* item, const QString& targetKind);

    void ResetDocument();
    // 生命周期日志用的画布显示名与持久 UID，由标签页在改名 / 打开 / 保存后同步。
    void SetLogLabel(const QString& label) { m_logLabel = label; }
    QString LogLabel() const { return m_logLabel; }
    void SetLogUid(const QString& uid) { m_logUid = uid; }
    QString LogUid() const { return m_logUid.isEmpty() ? m_canvasUid : m_logUid; }
    // 画布持久 UID：写进 .sbcanvas，重命名 / 重新打开后日志文件仍用同一个身份。
    QString CanvasUid() const { return m_canvasUid; }
    void SetCanvasUid(const QString& uid);
    // 保存成功后把各图元当前状态记为「已落盘」，关闭画布时据此跳过已存图元的销毁日志。
    void MarkSavedItemStates();
    bool IsItemSavedState(const CanvasItem* item) const;
    QJsonObject ToJson() const;
    bool FromJson(const QJsonObject& root, QString* errorMessage = nullptr);

    QImage RenderImage(const QRectF& area, qreal scale);
    // 只渲染指定图层上的图元；画板背景仍按背景层的显示状态保留。
    QImage RenderLayerImage(const QRectF& area, qreal scale, int layerId);
    // 矢量渲染：把 area 映射到 target 直接画进任意 QPaintDevice（PDF / SVG），
    // 图元路径、文字保持矢量，只有图片填充与位图图元按原始分辨率嵌入。
    void RenderVector(QPainter* painter, const QRectF& area, const QRectF& target, int layerId = -1);
    bool IsExporting() const { return m_exporting; }

    // 非查看模式下被更高优先级图元遮住、需要额外描出轮廓的图元。
    // 优先级：图层越高越优先；同一图层内 height 越大越优先。
    // area 非空时只统计与该区域相交的图元（绘制时用它避免整场景重算）。
    QList<CanvasItem*> ObscuredItems(const QRectF& area = QRectF()) const;

  signals:
    // 最外层批量刷新收尾（选中表、包围框、重绘都已补齐）后发出。
    void DeferredUpdatesFinished();
    void modeChanged(ToolMode mode);
    void contentChanged();
    void backgroundChanged();
    void canvasSizeChanged(const QSizeF& size);
    void layersChanged();
    void activeLayerChanged(int layerId);
    // 分组动作失败时带出原因，视图层转成状态栏文案；成功不发此信号。
    void groupOperationFailed(GroupFailureReason reason);
    // 被规则拒绝的编辑操作（目前是组内成员单独换层）的提示文案。
    void statusMessage(const QString& message);
    // 吸附候选变化：视图据此重画高亮框。
    void BindingHighlightChanged();
    // 动画轨道变化（打帧/删帧/撤销/循环开关）：动画卡据此刷新，入口显隐据此重算。
    void AnimationChanged();
    // 动画模式下只摆姿态不入栈，因而不会走 contentChanged；属性面板靠这一条跟上拖动后的真实 X/Y。
    void PoseChanged();

  protected:
    void drawBackground(QPainter* painter, const QRectF& rect) override;
    void drawForeground(QPainter* painter, const QRectF& rect) override;
    // 逐图元裁剪：被更高优先级图元盖住的部分不画下层颜色（不是半透明混合）。
    void drawItems(QPainter* painter, int numItems, QGraphicsItem* items[], const QStyleOptionGraphicsItem* options,
                   QWidget* widget = nullptr) override;

  private:
    CanvasItem* CreateItem(const QString& kind, const QString& shapeType = QString()) const;
    // 图元类型标识只按 JSON 里的 kind 分派：线条族五个形态各自一个类，
    // 图形 / 多边形 / 文字各一个族。
    CanvasItem* CreateItemForJson(const QJsonObject& json) const;
    // reserved 里是尚未挂到场景、但已经保留给其它副本的名称。
    QString UniqueItemNameFor(const QString& requested, const CanvasItem* except, const QSet<QString>& reserved) const;
    void DrawCanvasBackground(QPainter* painter, const QRectF& area, bool includeGrid) const;
    // 透明背景（None）在视图里画浅灰 / 白棋盘格作为透明标识，每格固定 64 逻辑像素；导出图不画。
    void DrawCheckerboard(QPainter* painter, const QRectF& canvas) const;
    void UpdateItemFlags();
    void ApplyItemInteraction(CanvasItem* item);
    void ClearOrphans();
    // 维护选择顺序：新增的选中项追加到末尾，撤销选中或删除的被移除。
    void RefreshSelectionOrder();
    // 选中高亮：直接从场景当前选择集绘制，不再另存一份图元快照（销毁期不重入）。
    void DrawSelectionHighlight(QPainter* painter, const QRectF& rect) const;

    void EnsureLayerState();
    LayerStackState SanitizedLayerState(const LayerStackState& state) const;
    // 组名建议：base 为空按“组 N”编号，否则取 base 并在重名时补数字后缀。
    QString SuggestGroupName(const QString& base) const;
    void ApplyLayerStateInternal(const LayerStackState& state, bool preserveLock = true);
    void AssignNewItemPlacement(CanvasItem* item);
    void ApplyItemStacking(CanvasItem* item);
    void ApplyAllItemStacking();
    bool NormalizeLayerHeights(int layerId);
    void NormalizeAllHeights();
    bool HeightUsedByOther(int layerId, int height, const CanvasItem* except) const;
    qreal LayerBaseZ(int layerId) const;
    ItemStackList ItemStackSnapshot(const QList<CanvasItem*>& items) const;
    // uid → 图元索引：绑定同步、剪贴板与属性面板按 uid 找图元，不能每次都全场景线性扫。
    // 挂载 / 摘除时增量维护，载入时整体重建；查不到再退化成一次线性扫描兜底。
    QHash<QString, QPointer<CanvasItem>> m_itemByUid;

    QUndoStack* m_undoStack = nullptr;
    QString m_logLabel;
    QString m_logUid;
    QString m_canvasUid;
    QHash<QString, QByteArray> m_savedItemStates;
    int m_lastUndoIndex = 0;
    // 只在画箭头 / 拖端点的过程里活着，结束即清空，不跨事件循环持有。
    CanvasItem* m_bindingHighlight = nullptr;
    ToolMode m_mode = ToolMode::VIEW;
    // 播放态三标志：active 表示处于播放会话（推进或暂停）；playing 表示时钟在走；
    // previewPaused 表示暂停且不在动画模式（只读）。暂停态的可写性由 mode 决定，不在标志里存。
    bool m_playbackActive = false;
    bool m_playing = false;
    bool m_previewPaused = false;
    // 画布级动画配置与播放期快照：快照按 uid 存四项（size 只记录不还原）。
    bool m_animationLoop = false;
    qreal m_animationTime = 0.0;
    // 动画模式摆过姿态、还没打帧：退出时会被还原，用来给"白拖了"一句提示。
    bool m_poseEdited = false;
    bool m_suspendDerivedSync = false;
    QHash<QString, animation::PlaybackPose> m_playbackPoses;
    QList<QPointer<CanvasItem>> m_playbackSelection;
    QSizeF m_canvasSize{1536.0, 1024.0};
    QPointF m_canvasOrigin{0.0, 0.0};
    CanvasBackground m_background;
    bool m_showGrid = false;
    bool m_exporting = false;
    // fromJson 加载重建期间为 true：这期间的归一化修复不算用户操作，
    // 不往撤销栈压命令（否则打开文件就会产生一条脏的历史记录）。
    bool m_restoringDocument = false;
    LayerDomain m_layerDomain;
    GroupDomain m_groups;
    // 上一次按全场景内容算出的范围：拖动只扩不缩时留着它，图元挪回旧范围后还原。
    QRectF m_fullExtent;
    QList<QPointer<CanvasItem>> m_selectionOrder;
    QList<int> m_preferredLayerIds;
    QList<CanvasItem*> m_orphans;
    // 批量更新推迟计数：>0 时 AttachItem / DetachItem 不重算包围框、不重绘、
    // 不发 contentChanged，由最外层 EndDeferredUpdates 统一补一次。
    int m_deferDepth = 0;
    // 推迟期间的名称 / 高度索引，首次用到时按当前图元建表，之后随挂载摘除增量维护，
    // 批量导入不再逐件全场景线性比对。
    ItemNameService::NameIndex m_deferredNameIndex;
    QHash<int, QSet<int>> m_deferredUsedHeights;
    QHash<int, int> m_deferredMaxHeights;
    bool m_deferredIndexReady = false;
    bool m_deferredContentChanged = false;
    bool m_deferredSelectionChanged = false;
};
