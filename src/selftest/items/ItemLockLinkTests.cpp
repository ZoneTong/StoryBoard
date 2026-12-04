#include "canvas/CanvasView.h"
#include "items/lines/CurveItem.h"
#include "items/properties/ArrowStyle.h"
#include "items/shapes/RectangleItem.h"
#include "items/text/TextItem.h"
#include "scene/CanvasScene.h"
#include "selftest/core/SelfTestContext.h"
#include "selftest/core/SelftestEntries.h"
#include "selftest/core/SelftestHelpers.h"
#include "ui/panels/properties/PropertiesPanel.h"

#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QImage>
#include <QLineEdit>
#include <QMouseEvent>
#include <QPainter>
#include <QUndoStack>
#include <QWidget>

namespace {

RectangleItem* MakeRect(CanvasScene& scene)
{
    auto* rect = new RectangleItem();
    rect->setPos(QPointF(64.0, 64.0));
    scene.AddItemsWithUndo({rect}, QStringLiteral("add a rectangle"));
    return rect;
}

} // namespace

void selftest::RunItemLockLinkTests(Context& ctx)
{
    // 1) 图元自身锁定：仍可选中，但不可编辑；图层锁定则两者都失效。
    {
        CanvasScene scene;
        scene.SetMode(ToolMode::EDIT);
        RectangleItem* rect = MakeRect(scene);
        rect->SetLocked(true);
        ctx.Check(scene.IsItemSelectable(rect), QStringLiteral("A locked item can still be selected"),
                  QString::number(scene.IsItemSelectable(rect)));
        ctx.Check(!scene.IsItemEditable(rect) && !rect->IsEditable(), QStringLiteral("A locked item is not editable"),
                  QString::number(rect->IsEditable()));
        scene.clearSelection();
        rect->setSelected(true);
        scene.DeleteSelected();
        ctx.Check(rect->scene() == &scene, QStringLiteral("A locked item cannot be deleted"), QString());
        rect->SetLocked(false);
        ctx.Check(scene.IsItemEditable(rect), QStringLiteral("Unlocking restores editing"), QString());
        // 图层锁定后图元既不可选也不可编辑，这条规则由图层可见性段统一覆盖。
    }

    // 2) 锁定一条撤销：undo/redo 回放 locked 状态。
    {
        CanvasScene scene;
        QUndoStack stack;
        scene.SetUndoStack(&stack);
        scene.SetMode(ToolMode::EDIT);
        RectangleItem* rect = MakeRect(scene);
        stack.clear();
        scene.clearSelection();
        rect->setSelected(true);
        const int changed = scene.SetSelectedItemsLocked(true);
        ctx.Check(changed == 1 && rect->IsLocked(), QStringLiteral("The item locks"),
                  QStringLiteral("changed=%1").arg(changed));
        stack.undo();
        ctx.Check(!rect->IsLocked(), QStringLiteral("undo the lock"), QString());
        stack.redo();
        ctx.Check(rect->IsLocked() && scene.IsItemSelectable(rect) && !scene.IsItemEditable(rect),
                  QStringLiteral("After redo it selects but does not edit"), QString());
    }

    // 3) 链接一条撤销；重复设置同值不产生记录。
    {
        CanvasScene scene;
        QUndoStack stack;
        scene.SetUndoStack(&stack);
        scene.SetMode(ToolMode::EDIT);
        RectangleItem* rect = MakeRect(scene);
        stack.clear();
        scene.clearSelection();
        rect->setSelected(true);
        const QString url = QStringLiteral("https://example.com/a");
        ctx.Check(scene.SetSelectedItemsLink(url) == 1 && rect->Link() == url, QStringLiteral("set the link"),
                  rect->Link());
        ctx.Check(scene.SetSelectedItemsLink(url) == 0, QStringLiteral("The same link value adds no record"),
                  QString::number(stack.count()));
        stack.undo();
        ctx.Check(rect->Link().isEmpty(), QStringLiteral("undo the link"), rect->Link());
        stack.redo();
        ctx.Check(rect->Link() == url, QStringLiteral("redo the link"), rect->Link());
    }

    // 4) 画布上的锁定角标：锁定后在右上角出现深色小锁，解锁后消失。
    {
        CanvasScene scene;
        scene.SetMode(ToolMode::EDIT);
        RectangleItem* rect = MakeRect(scene);
        const QRectF frame = rect->mapRectToScene(rect->FrameRect());
        const QPoint probe(static_cast<int>(frame.right() - 17.0), static_cast<int>(frame.top() + 15.0));
        auto probePixel = [&scene, probe]() {
            QImage image(320, 240, QImage::Format_ARGB32_Premultiplied);
            image.fill(Qt::white);
            QPainter painter(&image);
            scene.render(&painter, QRectF(0.0, 0.0, 320.0, 240.0), QRectF(0.0, 0.0, 320.0, 240.0));
            painter.end();
            return image.pixelColor(probe);
        };
        const QColor before = probePixel();
        rect->SetLocked(true);
        const QColor after = probePixel();
        ctx.Check(before != after && after.blue() > after.red() - 20, QStringLiteral("A locked item draws its badge"),
                  QStringLiteral("%1 -> %2").arg(before.name(), after.name()));

        // 查看模式只显示图元叠加效果：同一个锁定图元不该再带锁角标。
        ctx.Check(rect->ShowsEditOverlays(), QStringLiteral("In edit mode the badge belongs to the edit overlay"));
        scene.SetMode(ToolMode::VIEW);
        const QColor viewLocked = probePixel();
        rect->SetLocked(false);
        const QColor viewUnlocked = probePixel();
        ctx.Check(!rect->ShowsEditOverlays() && viewLocked == viewUnlocked,
                  QStringLiteral("View mode draws no lock badge"),
                  QStringLiteral("%1 vs %2").arg(viewLocked.name(), viewUnlocked.name()));
        scene.SetMode(ToolMode::EDIT);
    }

    // 5) 编辑面板：锁定行与链接行随单选图元显示并回填。
    {
        CanvasScene scene;
        scene.SetMode(ToolMode::EDIT);
        RectangleItem* rect = MakeRect(scene);
        rect->SetLocked(true);
        rect->SetLink(QStringLiteral("https://example.com/b"));
        scene.clearSelection();
        rect->setSelected(true);
        PropertiesPanel panel(&scene);
        panel.Refresh();
        QWidget* lockRow = panel.findChild<QWidget*>(QStringLiteral("ItemLockRow"));
        QWidget* linkRow = panel.findChild<QWidget*>(QStringLiteral("ItemLinkRow"));
        QCheckBox* lockCheck = panel.findChild<QCheckBox*>(QStringLiteral("ItemLockCheck"));
        QLineEdit* linkEdit = panel.findChild<QLineEdit*>(QStringLiteral("ItemLinkEdit"));
        const bool shown = lockRow && linkRow && lockCheck && linkEdit && !lockRow->isHidden() && !linkRow->isHidden();
        ctx.Check(shown, QStringLiteral("Lock and link rows show for a single selection"), QString());
        ctx.Check(lockCheck && lockCheck->isChecked(), QStringLiteral("The lock box echoes the state"), QString());
        ctx.Check(linkEdit && linkEdit->text() == QStringLiteral("https://example.com/b"),
                  QStringLiteral("The link field echoes the value"), linkEdit ? linkEdit->text() : QString());

        // 单选第一次点击就是取消对勾，不该先经过灰色半选档。
        if (lockCheck) {
            lockCheck->click();
            QApplication::processEvents();
        }
        ctx.Check(!rect->IsLocked() && lockCheck && lockCheck->checkState() == Qt::Unchecked &&
                      !lockCheck->isTristate(),
                  QStringLiteral("The first click clears the box outright, no half state"),
                  lockCheck ? QStringLiteral("state=%1 tristate=%2")
                                  .arg(static_cast<int>(lockCheck->checkState()))
                                  .arg(lockCheck->isTristate() ? 1 : 0)
                            : QString());
    }

    // 5b) 多选：锁定行仍是属性交集之一——部分锁定半选，勾上后整组一起锁，再点一下整组解锁。
    {
        CanvasScene scene;
        scene.SetMode(ToolMode::EDIT);
        RectangleItem* first = MakeRect(scene);
        RectangleItem* second = MakeRect(scene);
        second->setPos(QPointF(240.0, 64.0));
        first->SetLocked(true);
        scene.clearSelection();
        first->setSelected(true);
        second->setSelected(true);
        PropertiesPanel panel(&scene);
        panel.Refresh();
        QWidget* lockRow = panel.findChild<QWidget*>(QStringLiteral("ItemLockRow"));
        QWidget* linkRow = panel.findChild<QWidget*>(QStringLiteral("ItemLinkRow"));
        QCheckBox* lockCheck = panel.findChild<QCheckBox*>(QStringLiteral("ItemLockCheck"));
        ctx.Check(lockRow && !lockRow->isHidden() && lockCheck && lockCheck->checkState() == Qt::PartiallyChecked,
                  QStringLiteral("A partly locked multi-selection shows the half state"),
                  lockCheck ? QString::number(static_cast<int>(lockCheck->checkState())) : QString());
        ctx.Check(linkRow && linkRow->isHidden(), QStringLiteral("The link row stays hidden for multi-selection"),
                  QString());

        if (lockCheck) {
            lockCheck->click();
            QApplication::processEvents();
        }
        ctx.Check(first->IsLocked() && second->IsLocked() && lockCheck && lockCheck->checkState() == Qt::Checked,
                  QStringLiteral("Ticking locks the whole group"), QString());

        if (lockCheck) {
            lockCheck->click();
            QApplication::processEvents();
        }
        ctx.Check(!first->IsLocked() && !second->IsLocked() && lockCheck && lockCheck->checkState() == Qt::Unchecked,
                  QStringLiteral("Unticking unlocks them all"), QString());
    }

    // 6) 锁定的文字图元双击不进文字编辑；解锁后双击照常进编辑。
    {
        CanvasScene scene;
        scene.SetMode(ToolMode::EDIT);
        scene.ApplyCanvasSize(QSizeF(640.0, 480.0));
        auto* text = new TextItem();
        text->SetTextFormat(QStringLiteral("Locked text"), TextItem::DefaultFont(), QColor(QStringLiteral("#111827")));
        text->setPos(QPointF(120.0, 160.0));
        scene.AddItemsWithUndo({text}, QStringLiteral("Add text"));

        CanvasView view(&scene);
        view.resize(800, 600);
        // 双击编辑只在编辑模式生效，视图模式也要跟着切，不能只切场景。
        view.SetMode(ToolMode::EDIT);
        view.show();
        view.FitAll();
        QApplication::processEvents();

        const QPoint textPoint = view.mapFromScene(text->SceneContentRect().center());
        auto doubleClick = [&view, textPoint]() {
            QMouseEvent event(QEvent::MouseButtonDblClick, QPointF(textPoint),
                              QPointF(view.viewport()->mapToGlobal(textPoint)), Qt::LeftButton, Qt::LeftButton,
                              Qt::NoModifier);
            QApplication::sendEvent(view.viewport(), &event);
            QApplication::processEvents();
        };

        text->SetLocked(true);
        doubleClick();
        ctx.Check(!view.IsTextEditing(), QStringLiteral("Double-clicking locked text starts no edit"));

        text->SetLocked(false);
        doubleClick();
        ctx.Check(view.IsTextEditing(), QStringLiteral("Unlocked text edits again"));
        view.EndTextEdit();
    }

    // 7) 双击右上角锁角标直接解锁；点图元本体则仍只做锁定提示。
    {
        CanvasScene scene;
        scene.SetMode(ToolMode::EDIT);
        scene.ApplyCanvasSize(QSizeF(640.0, 480.0));
        RectangleItem* rect = MakeRect(scene);
        rect->SetContentSize(QSizeF(180.0, 120.0));
        rect->setPos(QPointF(80.0, 80.0));

        CanvasView view(&scene);
        view.resize(800, 600);
        view.SetMode(ToolMode::EDIT);
        view.show();
        view.FitAll();
        QApplication::processEvents();

        rect->SetLocked(true);
        const QRectF badge = rect->LockBadgeSceneRect();
        const QRectF contentRect = rect->SceneContentRect();
        ctx.Check(!badge.isEmpty() && badge.center().x() > contentRect.center().x() &&
                      badge.center().y() < contentRect.center().y(),
                  QStringLiteral("Locked content reserves a clickable badge area top-right"),
                  QStringLiteral("%1,%2 / %3,%4")
                      .arg(badge.center().x())
                      .arg(badge.center().y())
                      .arg(contentRect.center().x())
                      .arg(contentRect.center().y()));

        auto doubleClickAt = [&view](const QPoint& point) {
            QMouseEvent event(QEvent::MouseButtonDblClick, QPointF(point), QPointF(view.viewport()->mapToGlobal(point)),
                              Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
            QApplication::sendEvent(view.viewport(), &event);
            QApplication::processEvents();
        };
        doubleClickAt(view.mapFromScene(badge.center()));
        ctx.Check(!rect->IsLocked() && rect->isSelected(), QStringLiteral("Double-clicking the badge unlocks it"));

        // 解锁后角标不再存在，同样的位置双击不再有解锁语义（回到普通双击）。
        ctx.Check(rect->LockBadgeSceneRect().isEmpty(), QStringLiteral("The badge area disappears once unlocked"),
                  QString());
    }

    // 8) 锁定的线图元不允许被属性面板改箭头样式：ApplyArrowStart/End 与同批其余入口同一口径，
    //    锁定后看到的箭头样式不会被改写。
    {
        CanvasScene scene;
        scene.SetMode(ToolMode::EDIT);
        QUndoStack stack;
        scene.SetUndoStack(&stack);
        CurveItem* curve = new CurveItem();
        curve->SetStrokePoints(QVector<QPointF>{QPointF(64.0, 64.0), QPointF(264.0, 64.0)}, QColor(30, 41, 59), 4.0,
                               0.0, true);
        scene.AddItemsWithUndo({curve}, QStringLiteral("Add curve"));
        curve->setSelected(true);
        curve->SetLocked(true);
        const int startBefore = curve->PropertyValue(ItemProperty::ARROW_START).toInt();
        const int endBefore = curve->PropertyValue(ItemProperty::ARROW_END).toInt();

        PropertiesPanel panel(&scene);
        panel.Refresh();
        // 箭头样式走面板真实控件路径：两个下拉框分别是起笔 / 收笔箭头。
        const QList<QComboBox*> arrowCombos = panel.findChildren<QComboBox*>(QStringLiteral("ItemArrowCombo"));
        ctx.Check(arrowCombos.size() >= 2, QStringLiteral("The panel exposes both arrow combos"),
                  QString::number(arrowCombos.size()));
        const int filledIndex = arrowCombos.isEmpty()
                                    ? -1
                                    : arrowCombos.constFirst()->findData(static_cast<int>(ArrowStyle::TRIANGLE_FILLED));
        if (arrowCombos.size() >= 2 && filledIndex >= 0) {
            arrowCombos.at(0)->setCurrentIndex(filledIndex);
            arrowCombos.at(1)->setCurrentIndex(filledIndex);
        }
        ctx.Check(curve->PropertyValue(ItemProperty::ARROW_START).toInt() == startBefore &&
                      curve->PropertyValue(ItemProperty::ARROW_END).toInt() == endBefore,
                  QStringLiteral("A locked stroke keeps its arrow styles through the panel"),
                  QStringLiteral("start=%1 end=%2")
                      .arg(curve->PropertyValue(ItemProperty::ARROW_START).toInt())
                      .arg(curve->PropertyValue(ItemProperty::ARROW_END).toInt()));
    }
}
