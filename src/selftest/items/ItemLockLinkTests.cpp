#include "canvas/CanvasView.h"
#include "items/shapes/RectangleItem.h"
#include "items/text/TextItem.h"
#include "scene/CanvasScene.h"
#include "selftest/core/SelfTestContext.h"
#include "selftest/core/SelftestEntries.h"
#include "selftest/core/SelftestHelpers.h"
#include "ui/panels/properties/PropertiesPanel.h"

#include <QApplication>
#include <QCheckBox>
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
    scene.AddItemsWithUndo({rect}, QStringLiteral("添加矩形"));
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
        ctx.Check(scene.IsItemSelectable(rect), QStringLiteral("锁定图元仍可选中"),
                  QString::number(scene.IsItemSelectable(rect)));
        ctx.Check(!scene.IsItemEditable(rect) && !rect->IsEditable(), QStringLiteral("锁定图元不可编辑"),
                  QString::number(rect->IsEditable()));
        scene.clearSelection();
        rect->setSelected(true);
        scene.DeleteSelected();
        ctx.Check(rect->scene() == &scene, QStringLiteral("锁定图元不能被删除"), QString());
        rect->SetLocked(false);
        ctx.Check(scene.IsItemEditable(rect), QStringLiteral("解锁后恢复可编辑"), QString());
        scene.SetLayerLocked(rect->LayerId(), true);
        ctx.Check(!scene.IsItemSelectable(rect) && !scene.IsItemEditable(rect),
                  QStringLiteral("图层锁定后既不可选也不可编辑"), QString());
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
        ctx.Check(changed == 1 && rect->IsLocked(), QStringLiteral("选中图元锁定成功"),
                  QStringLiteral("changed=%1").arg(changed));
        stack.undo();
        ctx.Check(!rect->IsLocked(), QStringLiteral("撤销锁定"), QString());
        stack.redo();
        ctx.Check(rect->IsLocked() && scene.IsItemSelectable(rect) && !scene.IsItemEditable(rect),
                  QStringLiteral("重做锁定后可选中不可改"), QString());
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
        ctx.Check(scene.SetSelectedItemsLink(url) == 1 && rect->Link() == url, QStringLiteral("设置链接"),
                  rect->Link());
        ctx.Check(scene.SetSelectedItemsLink(url) == 0, QStringLiteral("同值链接不重复入栈"),
                  QString::number(stack.count()));
        stack.undo();
        ctx.Check(rect->Link().isEmpty(), QStringLiteral("撤销链接"), rect->Link());
        stack.redo();
        ctx.Check(rect->Link() == url, QStringLiteral("重做链接"), rect->Link());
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
        ctx.Check(before != after && after.blue() > after.red() - 20, QStringLiteral("锁定图元在画布上画出角标"),
                  QStringLiteral("%1 -> %2").arg(before.name(), after.name()));

        // 查看模式只显示图元叠加效果：同一个锁定图元不该再带锁角标。
        ctx.Check(rect->ShowsEditOverlays(), QStringLiteral("编辑模式下锁定角标属于编辑辅助层"));
        scene.SetMode(ToolMode::VIEW);
        const QColor viewLocked = probePixel();
        rect->SetLocked(false);
        const QColor viewUnlocked = probePixel();
        ctx.Check(!rect->ShowsEditOverlays() && viewLocked == viewUnlocked,
                  QStringLiteral("查看模式下锁定图元不画锁角标"),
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
        ctx.Check(shown, QStringLiteral("锁定行与链接行在单选时可见"), QString());
        ctx.Check(lockCheck && lockCheck->isChecked(), QStringLiteral("锁定勾选框回填"), QString());
        ctx.Check(linkEdit && linkEdit->text() == QStringLiteral("https://example.com/b"),
                  QStringLiteral("链接输入框回填"), linkEdit ? linkEdit->text() : QString());

        // 单选第一次点击就是取消对勾，不该先经过灰色半选档。
        if (lockCheck) {
            lockCheck->click();
            QApplication::processEvents();
        }
        ctx.Check(!rect->IsLocked() && lockCheck && lockCheck->checkState() == Qt::Unchecked &&
                      !lockCheck->isTristate(),
                  QStringLiteral("单选第一次点击锁定框直接取消对勾，不经过半选档"),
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
                  QStringLiteral("多选部分锁定时锁定行可见并显示半选"),
                  lockCheck ? QString::number(static_cast<int>(lockCheck->checkState())) : QString());
        ctx.Check(linkRow && linkRow->isHidden(), QStringLiteral("多选时链接行仍隐藏"), QString());

        if (lockCheck) {
            lockCheck->click();
            QApplication::processEvents();
        }
        ctx.Check(first->IsLocked() && second->IsLocked() && lockCheck && lockCheck->checkState() == Qt::Checked,
                  QStringLiteral("多选勾上锁定后整组图元一起锁"), QString());

        if (lockCheck) {
            lockCheck->click();
            QApplication::processEvents();
        }
        ctx.Check(!first->IsLocked() && !second->IsLocked() && lockCheck && lockCheck->checkState() == Qt::Unchecked,
                  QStringLiteral("多选取消勾选后整组图元一起解锁"), QString());
    }

    // 6) 锁定的文字图元双击不进文字编辑；解锁后双击照常进编辑。
    {
        CanvasScene scene;
        scene.SetMode(ToolMode::EDIT);
        scene.ApplyCanvasSize(QSizeF(640.0, 480.0));
        auto* text = new TextItem();
        text->SetTextFormat(QStringLiteral("Locked text"), TextItem::DefaultFont(), QColor(QStringLiteral("#111827")));
        text->setPos(QPointF(120.0, 160.0));
        scene.AddItemsWithUndo({text}, QStringLiteral("添加文字"));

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
        ctx.Check(!view.IsTextEditing(), QStringLiteral("锁定文字图元双击不进入文字编辑"));

        text->SetLocked(false);
        doubleClick();
        ctx.Check(view.IsTextEditing(), QStringLiteral("解锁后双击文字图元恢复文字编辑"));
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
                  QStringLiteral("锁定后在内容右上角留出可点的锁角标区域"),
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
        ctx.Check(!rect->IsLocked() && rect->isSelected(), QStringLiteral("双击右上角锁角标直接解锁该图元"));

        // 解锁后角标不再存在，同样的位置双击不再有解锁语义（回到普通双击）。
        ctx.Check(rect->LockBadgeSceneRect().isEmpty(), QStringLiteral("解锁后锁角标区域消失"), QString());
    }
}
