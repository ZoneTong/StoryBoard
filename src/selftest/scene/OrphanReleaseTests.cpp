// 孤儿图元的释放口径：删除命令被撤销栈上限挤出后，被删的图元再没有恢复路径，
// 应随命令析构释放；而命令还在栈里（可撤销）时，图元必须留着等撤销挂回。
// 这里用 QObject::destroyed 观察，不依赖新增的内部计数接口。
#include "items/CanvasItem.h"
#include "items/shapes/ShapeAbstractItem.h"
#include "items/shapes/ShapeFactory.h"
#include "scene/CanvasScene.h"
#include "scene/Commands.h"
#include "selftest/core/SelfTestContext.h"
#include "selftest/core/SelftestEntries.h"

#include <QPointer>
#include <QUndoStack>

namespace {

// 入栈一条无副作用的命令，把撤销栈挤到上限外。
class NoopCommand : public QUndoCommand {
  public:
    explicit NoopCommand(const QString& text) : QUndoCommand(text) {}
    void redo() override {}
    void undo() override {}
};

QPointer<CanvasItem> MakeItem(CanvasScene& scene)
{
    ShapeAbstractItem* shape = ShapeFactory::Create(ShapeType::RECTANGLE);
    scene.AddItemsWithUndo({shape}, QStringLiteral("Add item"));
    return shape;
}

} // namespace

void selftest::RunOrphanReleaseTests(Context& ctx)
{
    // 一、删除命令仍可撤销时，图元不能被提前释放。
    CanvasScene scene;
    QUndoStack undo;
    scene.SetUndoStack(&undo);
    scene.SetMode(ToolMode::EDIT);
    QPointer<CanvasItem> item = MakeItem(scene);
    bool destroyedWhileUndoable = false;
    QObject::connect(item.data(), &QObject::destroyed, [&destroyedWhileUndoable]() { destroyedWhileUndoable = true; });

    scene.RemoveItemsWithUndo({item});
    ctx.Check(scene.CanvasItemCount() == 0, QStringLiteral("The delete takes the item out of the scene"),
              QStringLiteral("count=%1").arg(scene.CanvasItemCount()));
    ctx.Check(!destroyedWhileUndoable, QStringLiteral("The deleted item survives while the undo step is live"),
              QStringLiteral("destroyed=%1").arg(destroyedWhileUndoable));
    undo.undo();
    ctx.Check(scene.CanvasItemCount() == 1, QStringLiteral("Undoing the delete puts the item back"),
              QStringLiteral("count=%1").arg(scene.CanvasItemCount()));
    QObject::disconnect(item.data(), nullptr, nullptr, nullptr);

    // 二、删除命令被上限挤出后，孤儿图元随命令析构释放。
    CanvasScene limited;
    QUndoStack limitedUndo;
    limitedUndo.setUndoLimit(2);
    limited.SetUndoStack(&limitedUndo);
    limited.SetMode(ToolMode::EDIT);
    QPointer<CanvasItem> orphan = MakeItem(limited);
    bool released = false;
    QObject::connect(orphan.data(), &QObject::destroyed, [&released]() { released = true; });
    limited.RemoveItemsWithUndo({orphan});
    ctx.Check(limited.CanvasItemCount() == 0, QStringLiteral("The limited scene deletes the item"),
              QStringLiteral("count=%1").arg(limited.CanvasItemCount()));

    // 上限 2：此时栈里是 [新增, 删除]，再推两条就把删除命令挤出上限。
    limitedUndo.push(new NoopCommand(QStringLiteral("step 1")));
    limitedUndo.push(new NoopCommand(QStringLiteral("step 2")));
    ctx.Check(released, QStringLiteral("Evicting the delete command releases the orphan"),
              QStringLiteral("released=%1 stackCount=%2").arg(released).arg(limitedUndo.count()));
}
