#include "canvas/controllers/CanvasItemInteraction.h"

#include "items/CanvasItem.h"
#include "items/polygon/PolygonItem.h"
#include "items/text/TextItem.h"
#include "scene/CanvasScene.h"
#include "scene/Commands.h"

#include <QCursor>
#include <QGraphicsScene>
#include <QGraphicsSceneHoverEvent>
#include <QGraphicsSceneMouseEvent>
#include <QSet>
#include <QtMath>
#include <cmath>
#include <utility>

namespace {
constexpr qreal MINIMUM_SIDE = 8.0;

bool IsLeftHandle(int handle)
{
    return handle == CanvasItem::TOP_LEFT || handle == CanvasItem::LEFT || handle == CanvasItem::BOTTOM_LEFT;
}

bool IsRightHandle(int handle)
{
    return handle == CanvasItem::TOP_RIGHT || handle == CanvasItem::RIGHT || handle == CanvasItem::BOTTOM_RIGHT;
}

bool IsTopHandle(int handle)
{
    return handle == CanvasItem::TOP_LEFT || handle == CanvasItem::TOP || handle == CanvasItem::TOP_RIGHT;
}

bool IsBottomHandle(int handle)
{
    return handle == CanvasItem::BOTTOM_LEFT || handle == CanvasItem::BOTTOM || handle == CanvasItem::BOTTOM_RIGHT;
}

bool IsCornerHandle(int handle)
{
    return handle == CanvasItem::TOP_LEFT || handle == CanvasItem::TOP_RIGHT || handle == CanvasItem::BOTTOM_LEFT ||
           handle == CanvasItem::BOTTOM_RIGHT;
}
} // namespace

CanvasItemInteraction::CanvasItemInteraction(CanvasItem* item) : m_item(item) {}

void CanvasItemInteraction::BeginMove(const QPointF& scenePos)
{
    m_item->m_drag = CanvasItem::DragKind::MOVE;
    m_item->m_dragStartScene = scenePos;
    m_item->m_dragStartPos = m_item->pos();
    m_item->m_dragStartSize = m_item->m_size;
    m_item->m_before.clear();

    if (m_item->scene()) {
        QSet<CanvasItem*> seen;
        QSet<int> groupIds;
        auto addItem = [&seen](CanvasItem* item) {
            if (item && !seen.contains(item)) {
                seen.insert(item);
            }
        };
        const QList<QGraphicsItem*> selected = m_item->scene()->selectedItems();
        for (QGraphicsItem* item : selected) {
            auto* canvasItem = qgraphicsitem_cast<CanvasItem*>(item);
            if (!canvasItem) {
                continue;
            }
            if (!seen.contains(canvasItem)) {
                seen.insert(canvasItem);
            }
            if (canvasItem->GroupId() > 0) {
                groupIds.insert(canvasItem->GroupId());
            }
        }
        seen.insert(m_item);

        // 拖动任意一个组员时，把同一棵组树里的图元一并收进本次移动快照；组员不必处于
        // 选中状态，这样单个图元仍可打开属性窗并保持组内联动。
        if (CanvasScene* canvas = m_item->canvasScene()) {
            for (int groupId : std::as_const(groupIds)) {
                for (CanvasItem* member : canvas->ItemsInGroupTree(canvas->OutermostGroup(groupId))) {
                    // 正常分组都同层；若图层后续被拆分或锁定，至少不要移动
                    // 当前不可编辑的组员，避免绕过图层锁定。
                    if (canvas->IsItemEditable(member)) {
                        addItem(member);
                    }
                }
            }
        }

        for (CanvasItem* canvasItem : std::as_const(seen)) {
            m_item->m_before.append({canvasItem, canvasItem->pos(), canvasItem->ContentSize()});
        }
    }
    if (m_item->m_before.isEmpty()) {
        m_item->m_before.append({m_item, m_item->pos(), m_item->m_size});
    }
}

void CanvasItemInteraction::ApplyMove(const QPointF& scenePos)
{
    // 两端有绑定的直线 / 曲线端点钉在图形轮廓上，拖中段整体平移会让端点被拉回、
    // 剩下的控制点却留在平移后的位置，长度会被明显改变；这种图元只允许拖端点或拐点。
    if (auto* line = dynamic_cast<LineAbstractItem*>(m_item);
        line && (!line->StartBinding().isEmpty() || !line->EndBinding().isEmpty())) {
        return;
    }
    const QPointF delta = scenePos - m_item->m_dragStartScene;
    for (const ItemPlacement& geometry : std::as_const(m_item->m_before)) {
        if (geometry.item) {
            geometry.item->setPos(geometry.pos + delta);
        }
    }
}

void CanvasItemInteraction::BeginResize(int handle, const QPointF& scenePos)
{
    m_item->m_drag = CanvasItem::DragKind::RESIZE;
    m_item->m_resizeHandle = static_cast<CanvasItem::Handle>(handle);
    m_item->m_dragStartScene = scenePos;
    m_item->m_dragStartPos = m_item->pos();
    m_item->m_dragStartSize = m_item->m_size;
    m_item->m_dragStartFrame = m_item->FrameRect();
    m_item->m_before = {{m_item, m_item->pos(), m_item->m_size}};
    m_customDrag = false;
    m_customDragBefore.clear();
    m_lineCustomDrag = nullptr;
    m_polygonCustomDrag = nullptr;
    m_hasLineKnots = false;

    // 容器文字等比缩放快照：拖文字自身角柄改自己的字号（对角锚定、距离比定 k）；
    // 缩放容器时按容器宽比带动内部绑定文字的字号。字号走真实字体，撤销经属性命令。
    m_textScales.clear();
    m_textSelfScale = false;
    if (auto* text = dynamic_cast<TextItem*>(m_item); text && !text->ContainerUid().isEmpty()) {
        m_textSelfScale = true;
        m_textScales.append({text, text->TextFont()});
    } else if (m_item->Category() == ItemCategory::SHAPE && !m_item->Uid().isEmpty()) {
        if (CanvasScene* canvas = m_item->canvasScene()) {
            for (CanvasItem* item : canvas->CanvasItems()) {
                auto* bound = qobject_cast<TextItem*>(item);
                if (bound && bound->ContainerUid() == m_item->Uid()) {
                    m_textScales.append({bound, bound->TextFont()});
                }
            }
        }
    }

    if (handle < CanvasItem::CUSTOM_0) {
        return;
    }
    // P2：自定义句柄的拖拽语义由图元自己实现，控制器不再按图元类型分支。
    m_customDrag = m_item->BeginCustomHandleDrag(handle, scenePos);
    if (!m_customDrag) {
        return;
    }
    if (auto* line = dynamic_cast<LineAbstractItem*>(m_item)) {
        m_lineCustomDrag = line;
        m_lineGeometryBefore = line->geometryState();
        const QVector<QPointF> knots = line->StrokePoints();
        m_hasLineKnots = knots.size() >= 2;
        if (m_hasLineKnots) {
            m_lineKnotsSceneBefore.clear();
            for (const QPointF& knot : knots) {
                m_lineKnotsSceneBefore.append(line->mapToScene(knot));
            }
        }
        m_hasBindingSnapshot = true;
        m_startBindingBefore = line->StartBinding();
        m_endBindingBefore = line->EndBinding();
    } else if (auto* polygon = dynamic_cast<PolygonItem*>(m_item); polygon && polygon->IsVertexEditable()) {
        // 顶点拖动改的是路径本身，GeometryCommand 与本类已有的属性快照都覆盖不到。
        m_polygonCustomDrag = polygon;
        m_polygonPathBefore = polygon->PathState();
    }
    // 角度 / 端点这类属性不在 GeometryCommand 的回放范围里，改为逐属性快照，
    // 拖拽结束时只把真正变过的项推成一条 ItemPropertyCommand。
    for (PropertyKey property : m_item->Properties().Keys()) {
        m_customDragBefore.insert(property, m_item->PropertyValueByKey(property));
    }
}

void CanvasItemInteraction::ApplyResize(const QPointF& scenePos, Qt::KeyboardModifiers modifiers)
{
    const int handle = m_item->m_resizeHandle;

    if (m_customDrag) {
        m_item->ApplyCustomHandleDrag(handle, scenePos);
        return;
    }

    // 容器文字自身等比缩放：字号按指针相对锚角（被拖角的对面角）的距离比缩放，
    // 折行宽由容器 / 侧位规则决定，不走外接框缩放（宽度不由手柄决定）。
    if (m_textSelfScale) {
        ApplyContainerTextSelfScale(scenePos);
        return;
    }

    // 拖外接框 / 边时的逐帧回调：三角形（A/B）与菱形（派生内角）在这里点亮读数
    // （§3.1、§3.2），控制器不再按图元类型分支。
    m_item->FrameResizeDragged();

    const QPointF delta = scenePos - m_item->m_dragStartScene;
    // 缩放基准是选中框（FrameRect），不是内容框：弧线的框是椭圆外接框，比笔迹包围盒大。
    // 框与内容框同尺寸的图元偏移为 0，下面的换算自然退化成旧行为。
    const QRectF startFrame = m_item->m_dragStartFrame;
    QRectF rect(startFrame.topLeft() + m_item->m_dragStartPos, startFrame.size());

    if (IsLeftHandle(handle)) {
        rect.setLeft(rect.left() + delta.x());
    }
    if (IsRightHandle(handle)) {
        rect.setRight(rect.right() + delta.x());
    }
    if (IsTopHandle(handle)) {
        rect.setTop(rect.top() + delta.y());
    }
    if (IsBottomHandle(handle)) {
        rect.setBottom(rect.bottom() + delta.y());
    }

    const qreal minSide = MINIMUM_SIDE;
    if (rect.width() < minSide) {
        if (IsLeftHandle(handle)) {
            rect.setLeft(rect.right() - minSide);
        } else {
            rect.setRight(rect.left() + minSide);
        }
    }
    if (rect.height() < minSide) {
        if (IsTopHandle(handle)) {
            rect.setTop(rect.bottom() - minSide);
        } else {
            rect.setBottom(rect.top() + minSide);
        }
    }

    if ((modifiers & Qt::ShiftModifier) && IsCornerHandle(handle) && m_item->m_dragStartSize.height() > 0.0) {
        const qreal aspect = startFrame.width() / startFrame.height();
        QSizeF size = rect.size();
        if (size.width() / size.height() > aspect) {
            size.setWidth(size.height() * aspect);
        } else {
            size.setHeight(size.width() / aspect);
        }
        size = size.expandedTo(QSizeF(minSide, minSide));

        if (IsLeftHandle(handle)) {
            rect.setLeft(rect.right() - size.width());
        } else {
            rect.setRight(rect.left() + size.width());
        }
        if (IsTopHandle(handle)) {
            rect.setTop(rect.bottom() - size.height());
        } else {
            rect.setBottom(rect.top() + size.height());
        }
    }

    const qreal scaleX = startFrame.width() > 0.0 ? rect.width() / startFrame.width() : 1.0;
    const qreal scaleY = startFrame.height() > 0.0 ? rect.height() / startFrame.height() : 1.0;
    // 缩放容器图形：内部绑定文字的字号随宽比等比缩放（真实字号，撤销与几何合成宏）。
    if (!m_textScales.isEmpty() && startFrame.width() > 0.0) {
        const qreal k = rect.width() / startFrame.width();
        for (const TextScaleSnapshot& snapshot : std::as_const(m_textScales)) {
            if (!snapshot.text) {
                continue;
            }
            QFont font = snapshot.startFont;
            font.setPointSizeF(qMax(1.0, font.pointSizeF() * k));
            if (font != snapshot.text->TextFont()) {
                snapshot.text->SetTextFont(font);
            }
        }
    }
    QSizeF size(m_item->m_dragStartSize.width() * scaleX, m_item->m_dragStartSize.height() * scaleY);
    size = size.expandedTo(QSizeF(MINIMUM_SIDE, MINIMUM_SIDE));

    // 内容原点相对选中框左上角的偏移随缩放一起变，否则弧线这类“框大于内容框”的图元
    // 在拖角时会把椭圆整体平移出去。
    const QPointF frameOffset = startFrame.topLeft();
    m_item->setPos(rect.topLeft() - QPointF(frameOffset.x() * scaleX, frameOffset.y() * scaleY));
    m_item->SetContentSize(size);
}

void CanvasItemInteraction::ApplyContainerTextSelfScale(const QPointF& scenePos)
{
    auto* text = static_cast<TextItem*>(m_item);
    const int handle = m_item->m_resizeHandle;
    // 等比缩放只认角柄：边柄不改变字号，容器文字的宽由容器 / 侧位规则决定。
    if (!IsCornerHandle(handle) || m_textScales.isEmpty()) {
        return;
    }
    // 锚角 = 被拖角的对面角（起始帧场景坐标），缩放系数取指针到锚角的距离比；
    // 始终从起始快照推字号，不逐帧复合，避免浮点漂移。
    const QRectF startFrameScene(m_item->m_dragStartFrame.topLeft() + m_item->m_dragStartPos,
                                 m_item->m_dragStartFrame.size());
    QPointF anchor(startFrameScene.center());
    anchor.setX(IsLeftHandle(handle)    ? startFrameScene.right()
                : IsRightHandle(handle) ? startFrameScene.left()
                                        : anchor.x());
    anchor.setY(IsTopHandle(handle)      ? startFrameScene.bottom()
                : IsBottomHandle(handle) ? startFrameScene.top()
                                         : anchor.y());
    const qreal startDist = QLineF(m_item->m_dragStartScene, anchor).length();
    if (startDist < 1e-6) {
        return;
    }
    const qreal k = QLineF(scenePos, anchor).length() / startDist;
    QFont font = m_textScales.constFirst().startFont;
    font.setPointSizeF(qMax(1.0, font.pointSizeF() * k));
    if (font == text->TextFont()) {
        return;
    }
    const QRectF oldContent = text->mapRectToScene(text->ContentRect());
    const qreal localLeft = text->ContentRect().left();
    const qreal localTop = text->ContentRect().top();
    text->SetTextFont(font);
    CanvasScene* canvas = m_item->canvasScene();
    CanvasItem* container = canvas ? canvas->ItemByUid(text->ContainerUid()) : nullptr;
    if (!container) {
        return;
    }
    const QRectF rect = container->mapRectToScene(container->ContentRect());
    const bool beside = oldContent.right() < rect.left() || oldContent.left() > rect.right();
    const QSizeF size = text->ContainerLayoutSize(beside ? text->NaturalSize().width() : rect.width());
    text->SetContentSize(size);
    // 锚角对齐：被拖角对面的内容边保持不动，高度 / 侧位宽度变化都由锚角一侧承担。
    QPointF pos = text->pos();
    if (IsTopHandle(handle)) {
        pos.ry() += oldContent.bottom() - size.height() - oldContent.top();
    }
    if (beside && IsLeftHandle(handle)) {
        pos.rx() += oldContent.right() - size.width() - oldContent.left();
    }
    text->setPos(pos);
}

void CanvasItemInteraction::BeginRotate(const QPointF& scenePos)
{
    m_item->m_drag = CanvasItem::DragKind::ROTATE;
    m_item->m_dragStartScene = scenePos;
    m_item->m_dragStartRotation = m_item->m_rotation;
    const QPointF center = m_item->mapToScene(m_item->RotationOrigin());
    m_item->m_rotateStartAngle = qRadiansToDegrees(qAtan2(scenePos.y() - center.y(), scenePos.x() - center.x()));
    m_item->m_before.clear();
}

void CanvasItemInteraction::ApplyRotate(const QPointF& scenePos)
{
    const QPointF center = m_item->mapToScene(m_item->RotationOrigin());
    const qreal angle = qRadiansToDegrees(qAtan2(scenePos.y() - center.y(), scenePos.x() - center.x()));
    const qreal target = m_item->m_dragStartRotation + (angle - m_item->m_rotateStartAngle);
    // 旋转手柄按 1° 步长吸附：连续拖动也只落在整度上，与编辑面板的 1° 步长一致。
    m_item->SetRotationAngle(CanvasItem::SnapRotation(target, 1.0));
}

void CanvasItemInteraction::FinishInteraction()
{
    if (m_item->m_drag == CanvasItem::DragKind::NONE) {
        return;
    }

    // 收起拖动中的临时状态（角度读数等），由各图元自己决定要不要处理。
    m_item->EndHandleDrag();
    if (CanvasScene* canvas = m_item->canvasScene()) {
        canvas->SetBindingHighlight(nullptr);
    }

    const bool wasResize = m_item->m_drag == CanvasItem::DragKind::RESIZE;
    const bool wasRotate = m_item->m_drag == CanvasItem::DragKind::ROTATE;
    const bool wasCustomDrag = wasResize && m_customDrag;
    // 句柄号要在下面清空 m_resizeHandle 之前留下，提交时用它区分内角 / 端点动作。
    const int customHandle = m_item->m_resizeHandle;
    const QMap<PropertyKey, QVariant> customBefore = m_customDragBefore;
    LineAbstractItem* lineCustomDrag = m_lineCustomDrag;
    PolygonItem* polygonCustomDrag = m_polygonCustomDrag;
    const PolygonPathState polygonPathBefore = m_polygonPathBefore;
    const LineAbstractItem::GeometryState lineGeometryBefore = m_lineGeometryBefore;
    const QList<QPointF> lineKnotsSceneBefore = m_lineKnotsSceneBefore;
    const bool hasLineKnots = m_hasLineKnots;
    const bool hasBindingSnapshot = m_hasBindingSnapshot;
    const QJsonObject startBindingBefore = m_startBindingBefore;
    const QJsonObject endBindingBefore = m_endBindingBefore;
    const QVector<TextScaleSnapshot> textScales = m_textScales;
    const bool textSelfScale = m_textSelfScale;
    m_item->m_drag = CanvasItem::DragKind::NONE;
    m_item->m_resizeHandle = CanvasItem::NO_HANDLE;
    m_customDrag = false;
    m_customDragBefore.clear();
    m_lineCustomDrag = nullptr;
    m_polygonCustomDrag = nullptr;
    m_hasLineKnots = false;
    m_hasBindingSnapshot = false;
    m_textScales.clear();
    m_textSelfScale = false;

    if (wasRotate) {
        if (CanvasScene* canvas = m_item->canvasScene()) {
            canvas->PushRotation(m_item, m_item->m_dragStartRotation, m_item->m_rotation,
                                 CanvasItem::tr("Rotate item"));
        }
    } else if (wasCustomDrag) {
        if (lineCustomDrag) {
            const LineAbstractItem::GeometryState after = lineCustomDrag->geometryState();
            const bool geometryChanged = after != lineGeometryBefore;
            const bool bindingChanged = hasBindingSnapshot && (startBindingBefore != lineCustomDrag->StartBinding() ||
                                                               endBindingBefore != lineCustomDrag->EndBinding());
            // 角度线 / 弧线的端点拖拽改的是起角、扫角这类属性，几何状态看不出
            // 具体属性名；按属性快照补一条差异，避免日志只有“Move endpoint”。
            QMap<PropertyKey, QVariant> propertiesBefore;
            QMap<PropertyKey, QVariant> propertiesAfter;
            for (auto it = customBefore.constBegin(); it != customBefore.constEnd(); ++it) {
                const QVariant now = m_item->PropertyValueByKey(it.key());
                if (now == it.value()) {
                    continue;
                }
                propertiesBefore.insert(it.key(), it.value());
                propertiesAfter.insert(it.key(), now);
            }
            const bool propertiesChanged = !propertiesBefore.isEmpty();
            QList<QPointF> beforeKnots;
            QList<QPointF> afterKnots;
            if (hasLineKnots) {
                const QVector<QPointF> afterKnotsLocal = lineCustomDrag->StrokePoints();
                if (afterKnotsLocal.size() == lineKnotsSceneBefore.size()) {
                    beforeKnots = lineKnotsSceneBefore;
                    for (const QPointF& knot : afterKnotsLocal) {
                        afterKnots.append(lineCustomDrag->mapToScene(knot));
                    }
                }
            }
            if (CanvasScene* canvas = m_item->canvasScene();
                canvas && canvas->UndoStack() && (geometryChanged || bindingChanged || propertiesChanged)) {
                const QString text = CanvasItem::tr("Move endpoint");
                const int commandCount =
                    (geometryChanged ? 1 : 0) + (bindingChanged ? 1 : 0) + (propertiesChanged ? 1 : 0);
                if (commandCount > 1) {
                    canvas->UndoStack()->beginMacro(text);
                }
                if (geometryChanged) {
                    canvas->UndoStack()->push(new StrokeSmoothCommand(canvas, {lineCustomDrag}, {lineGeometryBefore},
                                                                      {after}, text, beforeKnots, afterKnots));
                }
                if (propertiesChanged) {
                    canvas->UndoStack()->push(new ItemPropertyCommand(canvas, {m_item}, {propertiesBefore},
                                                                      {propertiesAfter},
                                                                      m_item->CustomHandleActionText(customHandle)));
                }
                if (bindingChanged) {
                    canvas->UndoStack()->push(new ArrowBindingCommand(
                        canvas, {lineCustomDrag}, {ArrowBindingState{startBindingBefore, endBindingBefore}},
                        {ArrowBindingState{lineCustomDrag->StartBinding(), lineCustomDrag->EndBinding()}},
                        CanvasItem::tr("Rebind arrow")));
                }
                if (commandCount > 1) {
                    canvas->UndoStack()->endMacro();
                }
            }
        } else if (polygonCustomDrag) {
            const PolygonPathState after = polygonCustomDrag->PathState();
            if (CanvasScene* canvas = m_item->canvasScene();
                canvas && canvas->UndoStack() && after != polygonPathBefore) {
                canvas->UndoStack()->push(new PolygonPathCommand(canvas, polygonCustomDrag, polygonPathBefore, after,
                                                                 m_item->CustomHandleActionText(customHandle)));
            }
        } else {
            PushCustomHandleChange(customBefore, customHandle);
        }
    } else if (!m_item->m_before.isEmpty()) {
        CanvasScene* canvas = m_item->canvasScene();
        // 拖拽永不改变绑定关系：文字落在哪里都只是普通位移，归属只由显式入口改。
        ItemPlacementList after;
        after.reserve(m_item->m_before.size());
        for (const ItemPlacement& geometry : std::as_const(m_item->m_before)) {
            if (geometry.item) {
                after.append({geometry.item, geometry.item->pos(), geometry.item->ContentSize()});
            }
        }
        // 容器文字等比缩放：字号真变了就和几何合成一条宏撤销；没变走普通 PushGeometry。
        QList<CanvasItem*> fontItems;
        QList<QMap<PropertyKey, QVariant>> fontBeforeList;
        QList<QMap<PropertyKey, QVariant>> fontAfterList;
        if (wasResize) {
            for (const TextScaleSnapshot& snapshot : textScales) {
                if (!snapshot.text) {
                    continue;
                }
                QMap<PropertyKey, QVariant> before;
                before.insert(ItemProperty::TEXT_FONT, snapshot.startFont);
                QMap<PropertyKey, QVariant> afterProps;
                afterProps.insert(ItemProperty::TEXT_FONT, snapshot.text->TextFont());
                if (before.first() == afterProps.first()) {
                    continue;
                }
                fontItems.append(snapshot.text);
                fontBeforeList.append(before);
                fontAfterList.append(afterProps);
            }
        }
        if (canvas && canvas->UndoStack() && !fontItems.isEmpty()) {
            const QString label = textSelfScale ? CanvasItem::tr("Scale text") : CanvasItem::tr("Resize item");
            canvas->UndoStack()->beginMacro(label);
            canvas->PushGeometry(m_item->m_before, after, label);
            canvas->UndoStack()->push(new ItemPropertyCommand(canvas, fontItems, fontBeforeList, fontAfterList,
                                                              CanvasItem::tr("Scale text")));
            canvas->UndoStack()->endMacro();
        } else if (canvas) {
            canvas->PushGeometry(m_item->m_before, after,
                                 wasResize ? CanvasItem::tr("Resize item") : CanvasItem::tr("Move item"));
        }
    }
    m_item->m_before.clear();
}

void CanvasItemInteraction::PushCustomHandleChange(const QMap<PropertyKey, QVariant>& before, int handle)
{
    CanvasScene* canvas = m_item->canvasScene();
    if (!canvas || !canvas->UndoStack()) {
        return;
    }
    QMap<PropertyKey, QVariant> beforeChanged;
    QMap<PropertyKey, QVariant> afterChanged;
    for (auto it = before.constBegin(); it != before.constEnd(); ++it) {
        const QVariant now = m_item->PropertyValueByKey(it.key());
        if (now == it.value()) {
            continue;
        }
        beforeChanged.insert(it.key(), it.value());
        afterChanged.insert(it.key(), now);
    }
    if (beforeChanged.isEmpty()) {
        return;
    }
    canvas->UndoStack()->push(new ItemPropertyCommand(canvas, {m_item}, {beforeChanged}, {afterChanged},
                                                      m_item->CustomHandleActionText(handle)));
}

void CanvasItemInteraction::OnHoverMove(QGraphicsSceneHoverEvent* event)
{
    if (!m_item->IsEditable()) {
        m_item->unsetCursor();
        m_item->QGraphicsObject::hoverMoveEvent(event);
        return;
    }
    UpdateHoverCursor(event->pos());
    m_item->QGraphicsObject::hoverMoveEvent(event);
}

void CanvasItemInteraction::OnHoverLeave(QGraphicsSceneHoverEvent* event)
{
    m_item->unsetCursor();
    m_item->QGraphicsObject::hoverLeaveEvent(event);
}

void CanvasItemInteraction::UpdateHoverCursor(const QPointF& pos)
{
    if (!m_item->IsEditable()) {
        m_item->unsetCursor();
        return;
    }
    if (m_item->HasSingleSelection()) {
        const CanvasItem::Handle handle = m_item->HandleAt(pos);
        if (handle != CanvasItem::NO_HANDLE) {
            m_item->setCursor(m_item->CursorForHandle(handle));
            return;
        }
    }
    m_item->setCursor(QCursor(Qt::OpenHandCursor));
}

void CanvasItemInteraction::OnMousePress(QGraphicsSceneMouseEvent* event)
{
    if (!m_item->IsEditable() || event->button() != Qt::LeftButton) {
        m_item->QGraphicsObject::mousePressEvent(event);
        return;
    }

    if (m_item->HasSingleSelection()) {
        const CanvasItem::Handle handle = m_item->HandleAt(event->pos());
        if (handle == CanvasItem::ROTATION) {
            BeginRotate(event->scenePos());
            m_item->setCursor(QCursor(Qt::PointingHandCursor));
            event->accept();
            return;
        }
        if (handle != CanvasItem::NO_HANDLE) {
            BeginResize(handle, event->scenePos());
            m_item->setCursor(m_item->CursorForHandle(handle));
            event->accept();
            return;
        }
    }

    const Qt::KeyboardModifiers modifiers = event->modifiers();
    if (modifiers & Qt::ControlModifier) {
        m_item->setSelected(!m_item->isSelected());
        if (!m_item->isSelected()) {
            event->accept();
            return;
        }
    } else if (!m_item->isSelected()) {
        if (!(modifiers & Qt::ShiftModifier)) {
            m_item->scene()->clearSelection();
        }
        m_item->setSelected(true);
    }

    BeginMove(event->scenePos());
    m_item->setCursor(QCursor(Qt::ClosedHandCursor));
    event->accept();
}

void CanvasItemInteraction::OnMouseMove(QGraphicsSceneMouseEvent* event)
{
    if (m_item->m_drag == CanvasItem::DragKind::NONE) {
        m_item->QGraphicsObject::mouseMoveEvent(event);
        return;
    }

    if (m_item->m_drag == CanvasItem::DragKind::MOVE) {
        ApplyMove(event->scenePos());
    } else if (m_item->m_drag == CanvasItem::DragKind::RESIZE) {
        ApplyResize(event->scenePos(), event->modifiers());
    } else if (m_item->m_drag == CanvasItem::DragKind::ROTATE) {
        ApplyRotate(event->scenePos());
    }

    event->accept();
}

void CanvasItemInteraction::OnMouseRelease(QGraphicsSceneMouseEvent* event)
{
    // 需求 23：图元点击的选择逻辑在 mousePress 已完整处理（含 Ctrl 加减选）。
    // 未进入拖拽时不要放行给 QGraphicsItem 默认 release——它会在松开时再做一次
    // “点击选择”（Ctrl 下重复切换、无 Ctrl 下替换多选），把按下时的选择结果破坏掉。
    if (m_item->m_drag == CanvasItem::DragKind::NONE) {
        event->accept();
        return;
    }

    FinishInteraction();
    UpdateHoverCursor(event->pos());
    event->accept();
}
