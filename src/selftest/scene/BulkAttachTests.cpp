// 批量挂载守则：成千上万图元一次进场景时，高度、名称、叠放与场景包围框
// 都必须和逐件挂载得到的结果一致。这里用 400 件做规模化的等价性回归：
// 批量路径内部改用了名称 / 高度索引与一次性的包围框重算，任何索引漏更新
// 都会直接表现为重名、重高或 zValue 撞车。
#include "items/CanvasItem.h"
#include "items/shapes/ShapeAbstractItem.h"
#include "items/shapes/ShapeFactory.h"
#include "scene/CanvasScene.h"
#include "scene/Commands.h"
#include "selftest/core/SelfTestContext.h"
#include "selftest/core/SelftestEntries.h"

#include <QElapsedTimer>
#include <QPointer>
#include <QSet>
#include <QUndoStack>

namespace {

// 同层里高度唯一、跨层允许相同；名称在整个画布内唯一（忽略大小写）。
bool HeightsAndNamesUnique(CanvasScene& scene, QString* detail)
{
    QHash<int, QSet<int>> heightsByLayer;
    QHash<int, QSet<qreal>> zByLayer;
    QSet<QString> names;
    for (CanvasItem* item : scene.CanvasItems()) {
        QSet<int>& heights = heightsByLayer[item->LayerId()];
        if (heights.contains(item->ZOrder())) {
            *detail = QStringLiteral("layer=%1 zOrder=%2").arg(item->LayerId()).arg(item->ZOrder());
            return false;
        }
        heights.insert(item->ZOrder());
        QSet<qreal>& zValues = zByLayer[item->LayerId()];
        if (zValues.contains(item->zValue())) {
            *detail = QStringLiteral("layer=%1 zValue=%2").arg(item->LayerId()).arg(item->zValue());
            return false;
        }
        zValues.insert(item->zValue());
        const QString key = item->Name().trimmed().toCaseFolded();
        if (names.contains(key)) {
            *detail = QStringLiteral("duplicate name=%1").arg(item->Name());
            return false;
        }
        names.insert(key);
    }
    return true;
}

} // namespace

void selftest::RunBulkAttachTests(Context& ctx)
{
    constexpr int COUNT = 400;

    CanvasScene scene;
    QUndoStack undo;
    scene.SetUndoStack(&undo);
    // 删除入口与界面一致：只有编辑模式下可见层的图元才算可删。
    scene.SetMode(ToolMode::EDIT);

    QList<CanvasItem*> items;
    items.reserve(COUNT);
    for (int i = 0; i < COUNT; ++i) {
        ShapeAbstractItem* shape = ShapeFactory::Create(ShapeType::RECTANGLE);
        shape->setPos(QPointF((i % 40) * 150.0, (i / 40) * 110.0));
        items.append(shape);
    }

    QElapsedTimer timer;
    timer.start();
    scene.AddItemsWithUndo(items, QStringLiteral("Bulk add"));
    const qint64 bulkMs = timer.elapsed();

    ctx.Check(scene.CanvasItemCount() == COUNT, QStringLiteral("The bulk add attaches every item"),
              QStringLiteral("count=%1").arg(scene.CanvasItemCount()));

    QString detail;
    const bool uniqueAfterAdd = HeightsAndNamesUnique(scene, &detail);
    ctx.Check(uniqueAfterAdd, QStringLiteral("The bulk add keeps heights and names unique"), detail);

    // 批量入口即便逐件推命令也只有一条撤销记录，撤销后场景必须真的空。
    ctx.Check(undo.count() == 1, QStringLiteral("The bulk add pushes one undo step"),
              QStringLiteral("steps=%1").arg(undo.count()));
    timer.restart();
    undo.undo();
    const qint64 undoMs = timer.elapsed();
    ctx.Check(scene.CanvasItemCount() == 0, QStringLiteral("Undoing the bulk add empties the scene"),
              QStringLiteral("count=%1").arg(scene.CanvasItemCount()));
    timer.restart();
    undo.redo();
    const qint64 redoMs = timer.elapsed();
    ctx.Check(scene.CanvasItemCount() == COUNT, QStringLiteral("Redoing the bulk add restores every item"),
              QStringLiteral("count=%1").arg(scene.CanvasItemCount()));
    detail.clear();
    ctx.Check(HeightsAndNamesUnique(scene, &detail), QStringLiteral("Redo keeps heights and names unique"), detail);

    // 场景包围框要覆盖这批图元的实际范围，批量推迟刷新不能把 extent 留在旧值。
    const QRectF content = scene.ContentRect();
    ctx.Check(scene.sceneRect().contains(content), QStringLiteral("The deferred extent covers the content"),
              QStringLiteral("sceneRect=%1 content=%2")
                  .arg(QStringLiteral("%1,%2").arg(scene.sceneRect().x()).arg(scene.sceneRect().y()),
                       QStringLiteral("%1,%2").arg(content.x()).arg(content.y())));

    // 全选走批量选中推迟：选中集合与选中顺序都要一次性补齐，顺序仍是叠放自下而上。
    scene.SelectAllItems();
    const QList<CanvasItem*> selected = scene.SelectedCanvasItems();
    const QList<CanvasItem*> order = scene.SelectionOrder();
    ctx.Check(selected.size() == COUNT, QStringLiteral("Select all selects every item"),
              QStringLiteral("selected=%1").arg(selected.size()));
    bool orderMatches = order.size() == selected.size();
    if (orderMatches) {
        for (int i = 0; i < order.size(); ++i) {
            if (order.at(i) != scene.CanvasItems().at(i)) {
                orderMatches = false;
                break;
            }
        }
    }
    bool orderAscending = order.size() == selected.size();
    for (int i = 1; i < order.size() && orderAscending; ++i) {
        if (order.at(i - 1)->zValue() > order.at(i)->zValue()) {
            orderAscending = false;
        }
    }
    ctx.Check(orderAscending, QStringLiteral("The selection order follows the stacking order"),
              QStringLiteral("order=%1 selected=%2").arg(order.size()).arg(selected.size()));

    scene.clearSelection();
    ctx.Check(scene.SelectedCanvasItems().isEmpty() && scene.SelectionOrder().isEmpty(),
              QStringLiteral("Clearing the selection empties the order"),
              QStringLiteral("selected=%1").arg(scene.SelectedCanvasItems().size()));

    // 批量删除走同一条推迟路径：逐件摘除也只刷新一次。
    scene.RemoveItemsWithUndo(scene.CanvasItems());
    ctx.Check(scene.CanvasItemCount() == 0, QStringLiteral("The bulk remove empties the scene"),
              QStringLiteral("count=%1").arg(scene.CanvasItemCount()));
    undo.undo();
    ctx.Check(scene.CanvasItemCount() == COUNT, QStringLiteral("Undoing the bulk remove restores every item"),
              QStringLiteral("count=%1").arg(scene.CanvasItemCount()));
    detail.clear();
    ctx.Check(HeightsAndNamesUnique(scene, &detail), QStringLiteral("Undo of the bulk remove keeps names unique"),
              detail);

    // 只是松散的规模护栏：400 件批量挂载在推迟刷新后应在毫秒级，出现秒级说明
    // 有路径又退回了逐件全场景扫描。
    ctx.Check(bulkMs < 2000, QStringLiteral("The bulk add stays within the loose time guard"),
              QStringLiteral("elapsed=%1ms").arg(bulkMs));
    // 撤销 / 重做同样要整批处理：逐件刷新时 400 件就要 1.3 秒以上，这里卡 1 秒。
    ctx.Check(undoMs < 1000 && redoMs < 1000, QStringLiteral("Undo and redo stay within the loose time guard"),
              QStringLiteral("undo=%1ms redo=%2ms").arg(undoMs).arg(redoMs));
}
