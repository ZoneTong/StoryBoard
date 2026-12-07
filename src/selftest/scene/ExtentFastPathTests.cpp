// 拖动 / 微调松手时的包围框快速路径：小幅位移只按改动图元自己判断要不要扩，
// 远距离搬运仍走全量重算。这里守住两件事——新位置必须被 sceneRect 兜住，
// 撤销回原位后同样要被兜住，否则滚动范围会把图元甩在视野外。
#include "items/CanvasItem.h"
#include "items/ItemSnapshot.h"
#include "items/shapes/ShapeAbstractItem.h"
#include "items/shapes/ShapeFactory.h"
#include "scene/CanvasScene.h"
#include "selftest/core/SelfTestContext.h"
#include "selftest/core/SelftestEntries.h"

#include <QUndoStack>

namespace {

ShapeAbstractItem* AddRect(CanvasScene& scene, const QPointF& pos)
{
    auto* rect = ShapeFactory::Create(ShapeType::RECTANGLE);
    rect->setPos(pos);
    scene.AddItemsWithUndo({rect}, QStringLiteral("Add"));
    return rect;
}

bool SceneRectHolds(CanvasScene& scene, CanvasItem* item)
{
    return scene.sceneRect().contains(item->sceneBoundingRect());
}

} // namespace

void selftest::RunExtentFastPathTests(Context& ctx)
{
    CanvasScene scene;
    QUndoStack undo;
    scene.SetUndoStack(&undo);
    scene.SetMode(ToolMode::EDIT);
    scene.ApplyCanvasSize(QSizeF(1600.0, 1200.0));

    auto* probe = AddRect(scene, QPointF(200.0, 200.0));
    AddRect(scene, QPointF(700.0, 500.0));

    // 一、小幅位移（走快速路径）：新位置仍在 sceneRect 里。
    const ItemPlacementList before{{probe, probe->pos(), probe->ContentSize()}};
    const ItemPlacementList nearAfter{{probe, probe->pos() + QPointF(120.0, 60.0), probe->ContentSize()}};
    scene.PushGeometry(before, nearAfter, QStringLiteral("Move"));
    ctx.Check(SceneRectHolds(scene, probe), QStringLiteral("A short move stays inside the scene rect"),
              QStringLiteral("rect=%1,%2,%3,%4")
                  .arg(scene.sceneRect().x())
                  .arg(scene.sceneRect().y())
                  .arg(scene.sceneRect().width())
                  .arg(scene.sceneRect().height()));

    // 二、远距离搬运（走全量重算）：扩到能兜住新位置。
    const ItemPlacementList farBefore{{probe, probe->pos(), probe->ContentSize()}};
    const ItemPlacementList farAfter{{probe, QPointF(1400.0, 1000.0), probe->ContentSize()}};
    scene.PushGeometry(farBefore, farAfter, QStringLiteral("Move far"));
    ctx.Check(SceneRectHolds(scene, probe), QStringLiteral("A long move expands the scene rect"),
              QStringLiteral("rect=%1,%2,%3,%4")
                  .arg(scene.sceneRect().x())
                  .arg(scene.sceneRect().y())
                  .arg(scene.sceneRect().width())
                  .arg(scene.sceneRect().height()));

    // 三、撤销回原位后仍在 sceneRect 内（撤销同样不能再把图元甩到框外）。
    undo.undo();
    ctx.Check(SceneRectHolds(scene, probe), QStringLiteral("Undoing the move keeps the item inside the scene rect"));
    undo.redo();
    ctx.Check(SceneRectHolds(scene, probe), QStringLiteral("Redoing the move keeps the item inside the scene rect"));

    // 四、小幅挪出范围再挪回来：sceneRect 要收回原来的大小，不能只扩不缩。
    const ItemPlacementList parked{{probe, QPointF(1900.0, 1500.0), probe->ContentSize()}};
    scene.PushGeometry(ItemPlacementList{{probe, probe->pos(), probe->ContentSize()}}, parked, QStringLiteral("Park"));
    const QRectF parkedExtent = scene.sceneRect();
    const QPointF home = probe->pos();
    // 位移仍在校验的快速路径内（≤600），但要越过 400 的余量才算真的扩出去。
    const QPointF out = probe->pos() + QPointF(500.0, 500.0);
    scene.PushGeometry(ItemPlacementList{{probe, probe->pos(), probe->ContentSize()}},
                       ItemPlacementList{{probe, out, probe->ContentSize()}}, QStringLiteral("Nudge out"));
    const QRectF grownExtent = scene.sceneRect();
    ctx.Check(grownExtent != parkedExtent && SceneRectHolds(scene, probe),
              QStringLiteral("A short move past the edge still grows the scene rect"),
              QStringLiteral("grown=%1x%2").arg(grownExtent.width()).arg(grownExtent.height()));
    scene.PushGeometry(ItemPlacementList{{probe, out, probe->ContentSize()}},
                       ItemPlacementList{{probe, home, probe->ContentSize()}}, QStringLiteral("Nudge back"));
    ctx.Check(scene.sceneRect() == parkedExtent, QStringLiteral("Moving back inside shrinks the scene rect again"),
              QStringLiteral("rect=%1,%2 %3x%4 parked=%5x%6")
                  .arg(scene.sceneRect().x())
                  .arg(scene.sceneRect().y())
                  .arg(scene.sceneRect().width())
                  .arg(scene.sceneRect().height())
                  .arg(parkedExtent.width())
                  .arg(parkedExtent.height()));
}
