#include "items/shapes/RectangleItem.h"
#include "ops/BoolOps.h"
#include "scene/CanvasScene.h"
#include "selftest/core/SelfTestContext.h"
#include "selftest/core/SelftestEntries.h"
#include "ui/panels/properties/PropertiesPanel.h"

#include <QApplication>
#include <QLineEdit>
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

// 备注：唯一可见的元信息。落盘、截断、单选行回填与改值入撤销栈都在这里验一遍。
void selftest::RunItemRemarkTests(Context& ctx)
{
    // 1) JSON 往返：有备注才写键，读回原样；上限 1000 字符只截断不报错。
    {
        CanvasScene scene;
        RectangleItem* rect = MakeRect(scene);
        rect->SetRemark(QStringLiteral("  插入：函数（1 段）| y=sin(x)  "));
        QJsonObject json = rect->ToJson();
        ctx.Check(json.value(QStringLiteral("remark")).toString() == QStringLiteral("插入：函数（1 段）| y=sin(x)"),
                  QStringLiteral("A remark is trimmed and written to JSON"),
                  json.value(QStringLiteral("remark")).toString());

        auto* clone = new RectangleItem();
        clone->FromJson(json);
        ctx.Check(clone->Remark() == rect->Remark(), QStringLiteral("The remark survives a JSON round trip"),
                  clone->Remark());
        delete clone;

        rect->SetRemark(QString());
        ctx.Check(!rect->ToJson().contains(QStringLiteral("remark")),
                  QStringLiteral("An empty remark leaves no key behind"), QString());

        rect->SetRemark(QString(1200, QLatin1Char('a')));
        ctx.Check(rect->Remark().size() == 1000, QStringLiteral("The remark is capped at 1000 characters"),
                  QString::number(rect->Remark().size()));
    }

    // 2) 编辑面板：备注行只对单选显示，并回填当前值；多选时隐藏。
    {
        CanvasScene scene;
        scene.SetMode(ToolMode::EDIT);
        RectangleItem* rect = MakeRect(scene);
        rect->SetRemark(QStringLiteral("插入：函数（2 段）| x^2|y^2"));
        scene.clearSelection();
        rect->setSelected(true);
        PropertiesPanel panel(&scene);
        panel.Refresh();
        QWidget* remarkRow = panel.findChild<QWidget*>(QStringLiteral("ItemRemarkRow"));
        QLineEdit* remarkEdit = panel.findChild<QLineEdit*>(QStringLiteral("ItemRemarkEdit"));
        ctx.Check(remarkRow && remarkEdit && !remarkRow->isHidden(),
                  QStringLiteral("The remark row shows for a single selection"), QString());
        ctx.Check(remarkEdit && remarkEdit->text() == rect->Remark(),
                  QStringLiteral("The remark field echoes the stored text"),
                  remarkEdit ? remarkEdit->text() : QString());

        RectangleItem* second = MakeRect(scene);
        second->setSelected(true);
        panel.Refresh();
        ctx.Check(remarkRow && remarkRow->isHidden(), QStringLiteral("The remark row stays hidden for multi-selection"),
                  QString());
        ctx.Check(second->Remark().isEmpty(), QStringLiteral("A fresh item starts without a remark"), QString());
    }

    // 3) 改备注走公共属性通道：一次撤销回到原值。
    {
        CanvasScene scene;
        scene.SetMode(ToolMode::EDIT);
        RectangleItem* rect = MakeRect(scene);
        rect->SetRemark(QStringLiteral("导入"));
        scene.clearSelection();
        rect->setSelected(true);
        QUndoStack stack;
        scene.SetUndoStack(&stack);
        PropertiesPanel panel(&scene);
        panel.Refresh();
        QLineEdit* remarkEdit = panel.findChild<QLineEdit*>(QStringLiteral("ItemRemarkEdit"));
        if (remarkEdit) {
            remarkEdit->setText(QStringLiteral("转换：直线 → 曲线"));
            emit remarkEdit->editingFinished();
            QApplication::processEvents();
        }
        ctx.Check(rect->Remark() == QStringLiteral("转换：直线 → 曲线"),
                  QStringLiteral("Editing the field writes the item"), rect->Remark());
        stack.undo();
        ctx.Check(rect->Remark() == QStringLiteral("导入"), QStringLiteral("Undo restores the old remark"),
                  rect->Remark());
        scene.SetUndoStack(nullptr);
    }
}

// 4) 来源词表：合并结果与类型互换都自动带一条备注，且只记最近一跳。
void selftest::RunItemRemarkSourceTests(Context& ctx)
{
    {
        CanvasScene scene;
        scene.SetMode(ToolMode::EDIT);
        QUndoStack stack;
        scene.SetUndoStack(&stack);
        RectangleItem* first = MakeRect(scene);
        RectangleItem* second = MakeRect(scene);
        second->setPos(QPointF(160.0, 64.0));
        scene.clearSelection();
        first->setSelected(true);
        second->setSelected(true);
        const bool merged =
            BoolOps::Apply(&scene, BoolOps::Operation::UNION, QStringLiteral("Merge"), QStringLiteral("合并：并集"));
        QList<CanvasItem*> selected = scene.SelectedCanvasItems();
        ctx.Check(merged && selected.size() == 1 && selected.first()->Remark() == QStringLiteral("合并：并集"),
                  QStringLiteral("A merge result carries the merge remark"),
                  selected.isEmpty() ? QString() : selected.first()->Remark());
        scene.SetUndoStack(nullptr);
    }
}
