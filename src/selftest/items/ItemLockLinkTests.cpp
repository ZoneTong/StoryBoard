#include "items/shapes/RectangleItem.h"
#include "scene/CanvasScene.h"
#include "selftest/core/SelfTestContext.h"
#include "selftest/core/SelftestEntries.h"
#include "ui/panels/properties/PropertiesPanel.h"

#include <QCheckBox>
#include <QImage>
#include <QLineEdit>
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
    }
}
