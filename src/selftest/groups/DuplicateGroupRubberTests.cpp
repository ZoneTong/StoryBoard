#include "app/I18n.h"
#include "app/Settings.h"
#include "canvas/CanvasView.h"
#include "canvas/controllers/CanvasGroupBoxController.h"
#include "io/CustomShapeTemplates.h"
#include "items/CanvasTypes.h"
#include "items/lines/CurveItem.h"
#include "items/polygon/PolygonItem.h"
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
#include <cmath>
#include <cstdlib>

namespace {

QString TypeName(const char* source)
{
    return QCoreApplication::translate("StoryBoard", source);
}

} // namespace


void selftest::RunDuplicateItemTests(Context& ctx)
{
    // 图元拷贝：副本偏移、名称自动接续，并整体进入一条撤销记录。
    {
        CanvasScene duplicateScene;
        duplicateScene.ApplyCanvasSize(QSizeF(800.0, 600.0));
        duplicateScene.SetMode(ToolMode::EDIT);
        QUndoStack duplicateUndo;
        duplicateScene.SetUndoStack(&duplicateUndo);

        auto* source = ShapeFactory::Create(ShapeType::RECTANGLE);
        source->SetContentSize(QSizeF(120.0, 80.0));
        source->setPos(QPointF(40.0, 50.0));
        duplicateScene.AddItemsWithUndo({source}, QStringLiteral("Add duplicate source"));
        ctx.Check(source->CustomName() == TypeName("Rectangle") + QStringLiteral(" 1"),
                  QStringLiteral("The source copy starts with the auto name"), source->CustomName());
        source->setSelected(true);

        const int countBefore = duplicateScene.CanvasItemCount();
        const int undoBefore = duplicateUndo.count();
        const int duplicated = duplicateScene.DuplicateSelectedItems();
        ctx.Check(duplicated == 1 && duplicateScene.CanvasItemCount() == countBefore + 1,
                  QStringLiteral("copy the selected item"), QString::number(duplicated));

        CanvasItem* copy = nullptr;
        for (CanvasItem* item : duplicateScene.CanvasItems()) {
            if (item != source && item->CustomName() == TypeName("Rectangle") + QStringLiteral(" 2")) {
                copy = item;
            }
        }
        ctx.Check(copy != nullptr, QStringLiteral("The copy takes the next number of the same kind"));
        ctx.Check(copy && copy->pos() == source->pos() + QPointF(20.0, 20.0),
                  QStringLiteral("The copy is offset from the source"),
                  copy ? QStringLiteral("%1,%2").arg(copy->pos().x()).arg(copy->pos().y())
                       : QStringLiteral("<missing>"));
        ctx.Check(!duplicateScene.IsItemNameAvailable(TypeName("Rectangle") + QStringLiteral(" 1"), copy) &&
                      duplicateScene.IsItemNameAvailable(QStringLiteral("custom name"), copy),
                  QStringLiteral("Name uniqueness can be queried"));
        ctx.Check(duplicateUndo.count() == undoBefore + 1, QStringLiteral("Copying lands one undo record"));

        duplicateUndo.undo();
        QApplication::processEvents();
        ctx.Check(duplicateScene.CanvasItemCount() == countBefore, QStringLiteral("Undo removes the copy"));
        duplicateUndo.redo();
        QApplication::processEvents();
        ctx.Check(duplicateScene.CanvasItemCount() == countBefore + 1 && copy && copy->scene() == &duplicateScene &&
                      copy->CustomName() == TypeName("Rectangle") + QStringLiteral(" 2"),
                  QStringLiteral("Redo restores the copy and its name"));
    }

    // 自定义名称拷贝：Hero panel / Hero panel 2 之后取 Hero panel 3，不产生重名。
    {
        CanvasScene customNameScene;
        customNameScene.ApplyCanvasSize(QSizeF(800.0, 600.0));
        customNameScene.SetMode(ToolMode::EDIT);
        QUndoStack customNameUndo;
        customNameScene.SetUndoStack(&customNameUndo);

        auto* first = ShapeFactory::Create(ShapeType::RECTANGLE);
        first->SetContentSize(QSizeF(100.0, 60.0));
        customNameScene.AddItemsWithUndo({first}, QStringLiteral("Add first custom item"));
        first->SetName(QStringLiteral("Hero panel"));

        auto* second = ShapeFactory::Create(ShapeType::ELLIPSE);
        second->SetContentSize(QSizeF(90.0, 90.0));
        customNameScene.AddItemsWithUndo({second}, QStringLiteral("Add second custom item"));
        second->SetName(QStringLiteral("Hero panel 2"));

        first->setSelected(true);
        const int duplicated = customNameScene.DuplicateSelectedItems();
        CanvasItem* copy = nullptr;
        for (CanvasItem* item : customNameScene.CanvasItems()) {
            if (item != first && item != second && item->CustomName() == QStringLiteral("Hero panel 3")) {
                copy = item;
            }
        }
        ctx.Check(duplicated == 1 && copy != nullptr, QStringLiteral("A custom-named copy takes the next free name"));
    }

    // 载入或旧文件里已有的重名，在补名时一并修复。
    {
        CanvasScene repairScene;
        auto* first = ShapeFactory::Create(ShapeType::RECTANGLE);
        first->SetContentSize(QSizeF(80.0, 60.0));
        repairScene.AddItemsWithUndo({first}, QStringLiteral("Add repair item"));
        auto* second = ShapeFactory::Create(ShapeType::RECTANGLE);
        second->SetContentSize(QSizeF(70.0, 50.0));
        repairScene.AddItemsWithUndo({second}, QStringLiteral("Add repair item"));
        first->SetName(QStringLiteral("Same name"));
        second->SetName(QStringLiteral("Same name"));
        repairScene.AssignAutoItemNames();
        const QString firstName = first->CustomName();
        const QString secondName = second->CustomName();
        ctx.Check(firstName != secondName &&
                      (firstName == QStringLiteral("Same name") || firstName == QStringLiteral("Same name 2")) &&
                      (secondName == QStringLiteral("Same name") || secondName == QStringLiteral("Same name 2")),
                  QStringLiteral("Assigning names fixes existing duplicates"),
                  firstName + QStringLiteral(" / ") + secondName);
    }
}

void selftest::RunGroupTests(Context& ctx)
{
    // 图元分组：同层多选可组合；单个组员仍能单独选中并编辑属性；
    // 拖动任意组员时整组移动，分组与取消分组都可撤销。
    {
        CanvasScene groupScene;
        QUndoStack groupUndo;
        groupScene.SetUndoStack(&groupUndo);
        groupScene.ApplyCanvasSize(QSizeF(800.0, 600.0));
        groupScene.SetMode(ToolMode::EDIT);

        auto* first = ShapeFactory::Create(ShapeType::RECTANGLE);
        first->SetContentSize(QSizeF(90.0, 70.0));
        first->setPos(QPointF(80.0, 90.0));
        auto* second = ShapeFactory::Create(ShapeType::ELLIPSE);
        second->SetContentSize(QSizeF(90.0, 70.0));
        second->setPos(QPointF(320.0, 260.0));
        groupScene.AddItemsWithUndo({first, second}, QStringLiteral("Add grouped sources"));

        first->setSelected(true);
        second->setSelected(true);
        const int grouped = groupScene.GroupSelectedItems();
        const int groupId = first->GroupId();
        ctx.Check(
            grouped == 2 && groupId > 0 && second->GroupId() == groupId,
            QStringLiteral("Selected items on one layer can be grouped"),
            QStringLiteral("group=%1 first=%2 second=%3").arg(grouped).arg(first->GroupId()).arg(second->GroupId()));
        ctx.Check(groupScene.CanUngroupSelectedItems(), QStringLiteral("A group can be ungrouped"));

        groupUndo.undo();
        ctx.Check(first->GroupId() == 0 && second->GroupId() == 0, QStringLiteral("Undo returns them to ungrouped"));
        groupUndo.redo();
        ctx.Check(first->GroupId() == groupId && second->GroupId() == groupId,
                  QStringLiteral("Redo restores the group flag"));

        // 单个组员仍可成为唯一选中项，编辑面板仍可编辑。
        groupScene.clearSelection();
        first->setSelected(true);
        ctx.Check(groupScene.SelectedCanvasItems().size() == 1 && first->IsEditable(),
                  QStringLiteral("A member can still be selected alone"));

        CanvasView groupView(&groupScene);
        groupView.resize(900, 700);
        groupView.show();
        groupView.SetMode(ToolMode::EDIT);
        groupView.FitAll();
        QApplication::processEvents();

        const QPointF firstBefore = first->pos();
        const QPointF secondBefore = second->pos();
        const QPointF firstCenter = first->mapToScene(first->ContentRect().center());
        const QPoint dragStart = groupView.mapFromScene(firstCenter);

        // 右键点中已选图元时，Qt 默认选择逻辑不能把多选收成单选，
        // 否则右键菜单里的“组合选中图元”会一直处于禁用态。
        first->setSelected(true);
        second->setSelected(true);
        SendMouseEvent(groupView.viewport(), QEvent::MouseButtonPress, dragStart, Qt::RightButton, Qt::RightButton);
        SendMouseEvent(groupView.viewport(), QEvent::MouseButtonRelease, dragStart, Qt::RightButton, Qt::NoButton);
        QApplication::processEvents();
        ctx.Check(groupScene.SelectedCanvasItems().size() == 2 && first->isSelected() && second->isSelected(),
                  QStringLiteral("Right-clicking a selected member keeps the multi-selection"));

        groupScene.clearSelection();
        first->setSelected(true);
        SendMouseEvent(groupView.viewport(), QEvent::MouseButtonPress, dragStart, Qt::LeftButton, Qt::LeftButton);
        SendMouseEvent(groupView.viewport(), QEvent::MouseMove, dragStart + QPoint(50, 35), Qt::NoButton,
                       Qt::LeftButton);
        SendMouseEvent(groupView.viewport(), QEvent::MouseButtonRelease, dragStart + QPoint(50, 35), Qt::LeftButton,
                       Qt::NoButton);
        QApplication::processEvents();

        const QPointF firstDelta = first->pos() - firstBefore;
        const QPointF secondDelta = second->pos() - secondBefore;
        ctx.Check(QLineF(firstDelta, QPointF()).length() > 1.0 && QLineF(firstDelta, secondDelta).length() < 0.01,
                  QStringLiteral("Dragging one member moves the whole group"),
                  QStringLiteral("first=%1,%2 second=%3,%4")
                      .arg(firstDelta.x())
                      .arg(firstDelta.y())
                      .arg(secondDelta.x())
                      .arg(secondDelta.y()));

        groupUndo.undo();
        ctx.Check(first->pos() == firstBefore && second->pos() == secondBefore,
                  QStringLiteral("Undo restores every member"));
        groupUndo.redo();
        ctx.Check(first->pos() != firstBefore && second->pos() != secondBefore, QStringLiteral("redo the group move"));

        CanvasScene reloadedGroups;
        ctx.Check(reloadedGroups.FromJson(groupScene.ToJson()), QStringLiteral("The grouped canvas reloads"));
        CanvasItem* reloadedFirst = nullptr;
        CanvasItem* reloadedSecond = nullptr;
        for (CanvasItem* item : reloadedGroups.CanvasItems()) {
            if (item->CustomName() == first->CustomName()) {
                reloadedFirst = item;
            }
            if (item->CustomName() == second->CustomName()) {
                reloadedSecond = item;
            }
        }
        ctx.Check(reloadedFirst && reloadedSecond && reloadedFirst->GroupId() > 0 &&
                      reloadedFirst->GroupId() == reloadedSecond->GroupId(),
                  QStringLiteral("Grouping is saved and loaded with the canvas"));

        // 只复制组内一个图元时，副本不能误加入原组。
        groupScene.clearSelection();
        first->setSelected(true);
        const int duplicatedGroupMember = groupScene.DuplicateSelectedItems();
        CanvasItem* groupCopy = nullptr;
        for (CanvasItem* item : groupScene.CanvasItems()) {
            if (item != first && item != second && item->CustomName() == TypeName("Rectangle") + QStringLiteral(" 2")) {
                groupCopy = item;
            }
        }
        ctx.Check(duplicatedGroupMember == 1 && groupCopy && groupCopy->GroupId() == 0,
                  QStringLiteral("A single member copy stays ungrouped"));

        // 只选中一个组员也能取消整个组。
        groupScene.clearSelection();
        first->setSelected(true);
        const int ungrouped = groupScene.UngroupSelectedItems();
        ctx.Check(ungrouped == 2 && first->GroupId() == 0 && second->GroupId() == 0,
                  QStringLiteral("Ungrouping clears the whole group"), QStringLiteral("ungrouped=%1").arg(ungrouped));
        groupUndo.undo();
        ctx.Check(first->GroupId() == groupId && second->GroupId() == groupId,
                  QStringLiteral("Undo restores the whole group"));

        groupView.close();
        QApplication::processEvents();
    }

    // 整组复制：副本自成新组、组名跟着建出来；撤销时组记录随图元一起回退。
    {
        CanvasScene copyScene;
        copyScene.ApplyCanvasSize(QSizeF(800.0, 600.0));
        copyScene.SetMode(ToolMode::EDIT);
        QUndoStack copyUndo;
        copyScene.SetUndoStack(&copyUndo);

        auto* copySourceA = ShapeFactory::Create(ShapeType::RECTANGLE);
        copySourceA->SetContentSize(QSizeF(120.0, 80.0));
        copySourceA->setPos(QPointF(60.0, 80.0));
        auto* copySourceB = ShapeFactory::Create(ShapeType::ELLIPSE);
        copySourceB->SetContentSize(QSizeF(90.0, 70.0));
        copySourceB->setPos(QPointF(320.0, 240.0));
        copyScene.AddItemsWithUndo({copySourceA, copySourceB}, QStringLiteral("Add group sources"));
        copySourceA->setSelected(true);
        copySourceB->setSelected(true);
        const int groupedCount = copyScene.GroupSelectedItems();
        // 注意 GroupSelectedItems 返回的是成员数，组号要从图元上取。
        const int sourceGroup = copySourceA->GroupId();
        const QString sourceGroupName = copyScene.GroupName(sourceGroup);
        const int countBeforeCopy = copyScene.CanvasItemCount();

        copyScene.clearSelection();
        copySourceA->setSelected(true);
        copySourceB->setSelected(true);
        const int duplicated = copyScene.DuplicateSelectedItems();
        QList<CanvasItem*> groupCopies;
        for (CanvasItem* item : copyScene.CanvasItems()) {
            if (item != copySourceA && item != copySourceB) {
                groupCopies.append(item);
            }
        }
        const int copyGroupId = groupCopies.size() == 2 ? groupCopies.constFirst()->GroupId() : 0;
        const QString copyGroupName = copyGroupId > 0 ? copyScene.GroupName(copyGroupId) : QString();
        ctx.Check(groupedCount == 2 && duplicated == 2 && copyGroupId > 0 && copyGroupId != sourceGroup &&
                      !copyGroupName.isEmpty() && copyGroupName != sourceGroupName &&
                      groupCopies.constLast()->GroupId() == copyGroupId,
                  QStringLiteral("A duplicated group becomes a new named group"),
                  QStringLiteral("group=%1:%2 copy=%3:%4")
                      .arg(sourceGroup)
                      .arg(sourceGroupName)
                      .arg(copyGroupId)
                      .arg(copyGroupName));

        copyUndo.undo();
        ctx.Check(copyScene.CanvasItemCount() == countBeforeCopy &&
                      (copyGroupId <= 0 || copyScene.GroupName(copyGroupId).isEmpty()),
                  QStringLiteral("Undo drops the duplicated group and its name"));
        copyUndo.redo();
        ctx.Check(copyScene.CanvasItemCount() == countBeforeCopy + 2, QStringLiteral("Redo brings the copies back"));
    }
}

void selftest::RunRubberBandTests(Context& ctx)
{
    // 框选按图元中心判断：只碰到边缘不选中，框住中心才选中。
    {
        CanvasScene rubberScene;
        rubberScene.ApplyCanvasSize(QSizeF(800.0, 600.0));
        rubberScene.SetMode(ToolMode::EDIT);
        auto* target = ShapeFactory::Create(ShapeType::RECTANGLE);
        target->SetContentSize(QSizeF(120.0, 80.0));
        target->setPos(QPointF(300.0, 250.0));
        rubberScene.AddItemsWithUndo({target}, QStringLiteral("Add rubber-band target"));

        CanvasView rubberView(&rubberScene);
        rubberView.resize(900, 700);
        rubberView.show();
        rubberView.SetMode(ToolMode::EDIT);
        rubberView.FitAll();
        QApplication::processEvents();

        const QPointF center = target->mapToScene(target->ContentRect().center());
        const QPoint start = rubberView.mapFromScene(center + QPointF(-140.0, -100.0));
        const QPoint edgeEnd = rubberView.mapFromScene(center + QPointF(-15.0, -15.0));
        SendMouseEvent(rubberView.viewport(), QEvent::MouseButtonPress, start, Qt::LeftButton, Qt::LeftButton);
        SendMouseEvent(rubberView.viewport(), QEvent::MouseMove, edgeEnd, Qt::NoButton, Qt::LeftButton);
        SendMouseEvent(rubberView.viewport(), QEvent::MouseButtonRelease, edgeEnd, Qt::LeftButton, Qt::NoButton);
        QApplication::processEvents();
        ctx.Check(!target->isSelected(), QStringLiteral("Touching only the edge leaves the item unselected"));

        rubberScene.clearSelection();
        const QPoint centerEnd = rubberView.mapFromScene(center + QPointF(15.0, 15.0));
        SendMouseEvent(rubberView.viewport(), QEvent::MouseButtonPress, start, Qt::LeftButton, Qt::LeftButton);
        SendMouseEvent(rubberView.viewport(), QEvent::MouseMove, centerEnd, Qt::NoButton, Qt::LeftButton);
        SendMouseEvent(rubberView.viewport(), QEvent::MouseButtonRelease, centerEnd, Qt::LeftButton, Qt::NoButton);
        QApplication::processEvents();
        ctx.Check(!target->isSelected(),
                  QStringLiteral("Centring the box but leaving part outside keeps it unselected"));

        rubberScene.clearSelection();
        const QPoint fullEnd = rubberView.mapFromScene(center + QPointF(140.0, 100.0));
        SendMouseEvent(rubberView.viewport(), QEvent::MouseButtonPress, start, Qt::LeftButton, Qt::LeftButton);
        SendMouseEvent(rubberView.viewport(), QEvent::MouseMove, fullEnd, Qt::NoButton, Qt::LeftButton);
        SendMouseEvent(rubberView.viewport(), QEvent::MouseButtonRelease, fullEnd, Qt::LeftButton, Qt::NoButton);
        QApplication::processEvents();
        ctx.Check(target->isSelected(), QStringLiteral("An item fully inside is selected"));

        // 近处框选：框线离开图形只有一两个像素时，Qt 按 shape()（含描边外扩）会判「没框全」，
        // 补漏按 frameRect 再判一次必须仍然选中；这条同时守住「补漏要放在基类之后」的顺序。
        rubberScene.clearSelection();
        rubberView.resetTransform();
        rubberView.centerOn(target);
        QApplication::processEvents();
        const QRectF frame = target->mapRectToScene(target->FrameRect());
        const QPoint nearStart = rubberView.mapFromScene(frame.topLeft() - QPointF(1.5, 1.5));
        const QPoint nearEnd = rubberView.mapFromScene(frame.bottomRight() + QPointF(1.5, 1.5));
        SendMouseEvent(rubberView.viewport(), QEvent::MouseButtonPress, nearStart, Qt::LeftButton, Qt::LeftButton);
        SendMouseEvent(rubberView.viewport(), QEvent::MouseMove, nearEnd, Qt::NoButton, Qt::LeftButton);
        SendMouseEvent(rubberView.viewport(), QEvent::MouseButtonRelease, nearEnd, Qt::LeftButton, Qt::NoButton);
        QApplication::processEvents();
        ctx.Check(target->isSelected(),
                  QStringLiteral("A box hugging the shape within a pixel or two still selects it"));

        rubberView.close();
        QApplication::processEvents();
    }

    // D1：组框手柄居中、Shift 等比缩放、组旋转刚体化。
    {
        CanvasScene boxScene;
        QUndoStack boxUndo;
        boxScene.SetUndoStack(&boxUndo);
        boxScene.ApplyCanvasSize(QSizeF(900.0, 700.0));
        boxScene.SetMode(ToolMode::EDIT);

        auto* boxLeft = ShapeFactory::Create(ShapeType::RECTANGLE);
        boxLeft->SetContentSize(QSizeF(100.0, 60.0));
        boxLeft->setPos(QPointF(60.0, 70.0));
        auto* boxRight = ShapeFactory::Create(ShapeType::ELLIPSE);
        boxRight->SetContentSize(QSizeF(80.0, 90.0));
        boxRight->setPos(QPointF(260.0, 210.0));
        boxScene.AddItemsWithUndo({boxLeft, boxRight}, QStringLiteral("Add box items"));
        boxLeft->setSelected(true);
        boxRight->setSelected(true);
        const int boxGroup = boxScene.GroupSelectedItems();
        ctx.Check(boxGroup > 0, QStringLiteral("D1 setup: two items grouped"));

        CanvasView boxView(&boxScene);
        boxView.resize(800, 600);
        boxView.show();
        boxView.SetMode(ToolMode::EDIT);
        boxView.FitAll();
        QApplication::processEvents();

        CanvasGroupBoxController box(&boxView, &boxScene);
        ctx.Check(box.Active(), QStringLiteral("The group box applies when the whole group is selected"));
        const QRectF frame = box.GroupRect();
        ctx.Check(!frame.isNull(), QStringLiteral("The group box is the union of member frames"));

        // 手柄以中心对齐：角上按中心点命中，左上一旦按左上角对齐就会偏移半个手柄。
        const struct {
            QPointF center;
            int handle;
        } cornerProbes[] = {
            {frame.topLeft(), 1}, {frame.topRight(), 3}, {frame.bottomRight(), 5}, {frame.bottomLeft(), 7}};
        int cornerHits = 0;
        for (const auto& probe : cornerProbes) {
            if (box.HitTest(boxView.mapFromScene(probe.center)) == probe.handle) {
                ++cornerHits;
            }
        }
        ctx.Check(cornerHits == 4, QStringLiteral("The corner handles hit at their centres"),
                  QStringLiteral("hits=%1/4").arg(cornerHits));

        // 组框跟普通图元一样任意缩放：四条边手柄都在。
        int edgeHits = 0;
        for (const QPointF& edgeCenter :
             {QPointF(frame.center().x(), frame.top()), QPointF(frame.right(), frame.center().y()),
              QPointF(frame.center().x(), frame.bottom()), QPointF(frame.left(), frame.center().y())}) {
            const int hit = box.HitTest(boxView.mapFromScene(edgeCenter));
            if (hit == 2 || hit == 4 || hit == 6 || hit == 8) {
                ++edgeHits;
            }
        }
        ctx.Check(edgeHits == 4, QStringLiteral("All four edge handles exist (free resize)"),
                  QStringLiteral("edgeHits=%1/4").arg(edgeHits));

        // 拖右边手柄：只改宽，不改高。
        box.BeginDrag(boxView.mapFromScene(QPointF(frame.right(), frame.center().y())), 4);
        box.UpdateDrag(boxView.mapFromScene(QPointF(frame.right() + frame.width() * 0.4, frame.center().y())));
        box.EndDrag();
        const QRectF stretched = box.GroupRect();
        ctx.Check(qAbs(stretched.height() - frame.height()) < 0.5 && stretched.width() > frame.width() + 1.0,
                  QStringLiteral("An edge handle moves one axis only"),
                  QStringLiteral("w=%1->%2 h=%3->%4")
                      .arg(frame.width())
                      .arg(stretched.width())
                      .arg(frame.height())
                      .arg(stretched.height()));
        boxUndo.undo();

        // 拖右下角不按 Shift：两轴各自跟随（跟单图元一致，允许非等比）。
        box.BeginDrag(boxView.mapFromScene(frame.bottomRight()), 5);
        const QPoint freeEnd =
            boxView.mapFromScene(QPointF(frame.right() + frame.width() * 0.5, frame.bottom() + frame.height() * 0.2));
        box.UpdateDrag(freeEnd);
        box.EndDrag();
        const QRectF freeScaled = box.GroupRect();
        ctx.Check(qAbs(freeScaled.width() / frame.width() - freeScaled.height() / frame.height()) > 0.05,
                  QStringLiteral("Dragging a corner without Shift is non-proportional"),
                  QStringLiteral("sx=%1 sy=%2")
                      .arg(freeScaled.width() / frame.width())
                      .arg(freeScaled.height() / frame.height()));
        boxUndo.undo();

        // 按 Shift 拖右下角：两轴同一个倍率。
        box.BeginDrag(boxView.mapFromScene(frame.bottomRight()), 5);
        box.UpdateDrag(
            boxView.mapFromScene(QPointF(frame.right() + frame.width() * 0.5, frame.bottom() + frame.height() * 0.2)),
            Qt::ShiftModifier);
        box.EndDrag();
        const QRectF shiftScaled = box.GroupRect();
        ctx.Check(qAbs(shiftScaled.width() / frame.width() - shiftScaled.height() / frame.height()) < 0.01,
                  QStringLiteral("Shift makes both axes scale alike"),
                  QStringLiteral("sx=%1 sy=%2")
                      .arg(shiftScaled.width() / frame.width())
                      .arg(shiftScaled.height() / frame.height()));
        boxUndo.undo();

        // 组旋转：成员中心间距与连线不变，各自角度 +θ。
        const QPointF leftCenterBefore =
            boxLeft->pos() + QPointF(boxLeft->ContentSize().width() / 2.0, boxLeft->ContentSize().height() / 2.0);
        const QPointF rightCenterBefore =
            boxRight->pos() + QPointF(boxRight->ContentSize().width() / 2.0, boxRight->ContentSize().height() / 2.0);
        const qreal distanceBefore = QLineF(leftCenterBefore, rightCenterBefore).length();
        const QRectF rotateFrame = box.GroupRect();
        const QPointF pivot = rotateFrame.center();
        const qreal radius = 120.0;
        const QPoint rotateStart = boxView.mapFromScene(pivot + QPointF(0.0, -radius));
        const qreal turn = 30.0;
        box.BeginDrag(rotateStart, 9);
        // 真实拖动是一串 mousemove：连续多帧推进，最后一帧才到 30°。
        // 每帧都必须从起手快照重算，否则累计角会被重复套用、成员圆心各自漂移。
        for (const qreal step : {4.0, 11.0, 22.0, turn}) {
            const qreal stepRadians = qDegreesToRadians(step);
            box.UpdateDrag(
                boxView.mapFromScene(pivot + QPointF(radius * std::sin(stepRadians), -radius * std::cos(stepRadians))));
        }
        box.EndDrag();

        const QPointF leftCenterAfter =
            boxLeft->pos() + QPointF(boxLeft->ContentSize().width() / 2.0, boxLeft->ContentSize().height() / 2.0);
        const QPointF rightCenterAfter =
            boxRight->pos() + QPointF(boxRight->ContentSize().width() / 2.0, boxRight->ContentSize().height() / 2.0);
        const qreal distanceAfter = QLineF(leftCenterAfter, rightCenterAfter).length();
        const qreal angleBefore = QLineF(leftCenterBefore, rightCenterBefore).angle();
        const qreal angleAfter = QLineF(leftCenterAfter, rightCenterAfter).angle();
        const qreal angleDrift = qAbs(angleAfter - angleBefore) > 180.0 ? 360.0 - qAbs(angleAfter - angleBefore)
                                                                        : qAbs(angleAfter - angleBefore);
        ctx.Check(qAbs(distanceAfter - distanceBefore) < 0.5,
                  QStringLiteral("Rotating the group keeps member centre distances"),
                  QStringLiteral("before=%1 after=%2").arg(distanceBefore).arg(distanceAfter));
        ctx.Check(qAbs(angleDrift - turn) < 0.5, QStringLiteral("The member axis turns by the same angle"),
                  QStringLiteral("before=%1 after=%2 drift=%3").arg(angleBefore).arg(angleAfter).arg(angleDrift));
        // RotationAngle / SetRotationAngle 是角度制（与单图元旋转手柄同一口径），
        // 组旋转必须给成员加上与指针同一角度的度数，而不是把弧度塞进去。
        const qreal leftTurn = boxLeft->RotationAngle();
        const qreal rightTurn = boxRight->RotationAngle();
        ctx.Check(qAbs(leftTurn - turn) < 0.5 && qAbs(leftTurn - rightTurn) < 0.5,
                  QStringLiteral("Each member gains the same angle in degrees"),
                  QStringLiteral("left=%1 right=%2").arg(leftTurn).arg(rightTurn));

        // 再转 15°：角度累加到 45°，成员间距仍不变（刚体性不随多次拖动退化）。
        const QPointF pivot2 = box.GroupRect().center();
        const QPoint rotateStart2 = boxView.mapFromScene(pivot2 + QPointF(0.0, -radius));
        const QPoint rotateEnd2 = boxView.mapFromScene(
            pivot2 + QPointF(radius * std::sin(qDegreesToRadians(15.0)), -radius * std::cos(qDegreesToRadians(15.0))));
        box.BeginDrag(rotateStart2, 9);
        box.UpdateDrag(rotateEnd2);
        box.EndDrag();
        const QPointF leftCenterFinal =
            boxLeft->pos() + QPointF(boxLeft->ContentSize().width() / 2.0, boxLeft->ContentSize().height() / 2.0);
        const QPointF rightCenterFinal =
            boxRight->pos() + QPointF(boxRight->ContentSize().width() / 2.0, boxRight->ContentSize().height() / 2.0);
        ctx.Check(qAbs(boxLeft->RotationAngle() - (turn + 15.0)) < 1.0 &&
                      qAbs(QLineF(leftCenterFinal, rightCenterFinal).length() - distanceBefore) < 0.5,
                  QStringLiteral("A second rotate drag accumulates and keeps distances"),
                  QStringLiteral("angle=%1 distance=%2 expected=%3")
                      .arg(boxLeft->RotationAngle())
                      .arg(QLineF(leftCenterFinal, rightCenterFinal).length())
                      .arg(distanceBefore));

        boxView.close();
        QApplication::processEvents();
    }
}
