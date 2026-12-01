// 选中顺序的两个口径（用户明确要求）：
// 1. 逐个 Shift 点选时，先选中的排在前面（剪除以最先选中为底）；
// 2. 框选 / 全选这种一批进来的，按叠放自下而上，最底层排在前面（剪除以最底层为底）。
// 这两条直接决定布尔剪除拿谁当底图，顺序反了会静默剪错图，因此单独回归。
#include "items/CanvasItem.h"
#include "items/shapes/ShapeAbstractItem.h"
#include "items/shapes/ShapeFactory.h"
#include "scene/CanvasScene.h"
#include "scene/Commands.h"
#include "selftest/core/SelfTestContext.h"
#include "selftest/core/SelftestEntries.h"

#include <QUndoStack>

namespace {

struct Pair {
    ShapeAbstractItem* bottom = nullptr;
    ShapeAbstractItem* top = nullptr;
};

// 两个完全重叠的矩形：后插入的那件在上层。
Pair BuildOverlappingPair(CanvasScene& scene)
{
    Pair pair;
    pair.bottom = ShapeFactory::Create(ShapeType::RECTANGLE);
    pair.bottom->setPos(QPointF(0.0, 0.0));
    scene.AddItemsWithUndo({pair.bottom}, QStringLiteral("Add bottom"));
    pair.top = ShapeFactory::Create(ShapeType::RECTANGLE);
    pair.top->setPos(QPointF(10.0, 10.0));
    scene.AddItemsWithUndo({pair.top}, QStringLiteral("Add top"));
    return pair;
}

} // namespace

void selftest::RunSelectionOrderTests(Context& ctx)
{
    // 一、逐个点选：先后顺序即选中顺序。
    CanvasScene clickScene;
    QUndoStack clickUndo;
    clickScene.SetUndoStack(&clickUndo);
    clickScene.SetMode(ToolMode::EDIT);
    const Pair clickPair = BuildOverlappingPair(clickScene);

    clickPair.top->setSelected(true);
    clickPair.bottom->setSelected(true);
    const QList<CanvasItem*> clickOrder = clickScene.SelectionOrder();
    ctx.Check(
        clickOrder.size() == 2 && clickOrder.constFirst() == clickPair.top &&
            clickOrder.constLast() == clickPair.bottom,
        QStringLiteral("Sequential clicks keep the click order"),
        QStringLiteral("firstTop=%1").arg(!clickOrder.isEmpty() ? clickOrder.constFirst() == clickPair.top : false));

    // 二、一批选中（框选 / 全选）：最底层在前。
    CanvasScene bandScene;
    QUndoStack bandUndo;
    bandScene.SetUndoStack(&bandUndo);
    bandScene.SetMode(ToolMode::EDIT);
    const Pair bandPair = BuildOverlappingPair(bandScene);

    {
        // 框选落地时的写法：整批 setSelected 包在一个推迟刷新作用域里。
        CanvasScene::DeferredUpdateScope scope(&bandScene);
        bandPair.top->setSelected(true);
        bandPair.bottom->setSelected(true);
    }
    const QList<CanvasItem*> bandOrder = bandScene.SelectionOrder();
    ctx.Check(bandOrder.size() == 2 && bandOrder.constFirst() == bandPair.bottom &&
                  bandOrder.constLast() == bandPair.top,
              QStringLiteral("A band selection puts the bottom item first"),
              QStringLiteral("firstIsBottom=%1")
                  .arg(!bandOrder.isEmpty() ? bandOrder.constFirst() == bandPair.bottom : false));

    // 三、全选同样是自下而上。
    bandScene.SelectAllItems();
    const QList<CanvasItem*> allOrder = bandScene.SelectionOrder();
    ctx.Check(
        allOrder.size() == 2 && allOrder.constFirst() == bandPair.bottom,
        QStringLiteral("Select all starts from the bottom item"),
        QStringLiteral("firstIsBottom=%1").arg(!allOrder.isEmpty() ? allOrder.constFirst() == bandPair.bottom : false));

    // 四、取消选中后清空顺序，避免下一次剪除拿到已取消的底图。
    bandScene.clearSelection();
    ctx.Check(bandScene.SelectionOrder().isEmpty(), QStringLiteral("Clearing the selection empties the click order"),
              QStringLiteral("order=%1").arg(bandScene.SelectionOrder().size()));
}
