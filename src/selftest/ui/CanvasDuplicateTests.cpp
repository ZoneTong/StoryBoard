#include "app/CanvasSession.h"
#include "app/CanvasTabsController.h"
#include "app/DocumentController.h"
#include "items/CanvasItem.h"
#include "items/shapes/ShapeFactory.h"
#include "scene/CanvasScene.h"
#include "selftest/core/SelfTestContext.h"
#include "selftest/core/SelftestEntries.h"
#include "ui/mainwindow/MainWindow.h"

#include <QAction>
#include <QApplication>
#include <QDir>
#include <QFileInfo>
#include <QTabBar>
#include <QTabWidget>
#include <QTemporaryDir>

namespace {

QAction* FindDuplicateAction(MainWindow& window)
{
    return window.findChild<QAction*>(QStringLiteral("DuplicateCanvasAction"));
}

} // namespace

void selftest::RunCanvasDuplicateTests(Context& ctx)
{
    QTemporaryDir tempDir;
    MainWindow window;
    QApplication::processEvents();

    auto* action = FindDuplicateAction(window);
    ctx.Check(action != nullptr && action->shortcut() == QKeySequence(QStringLiteral("Ctrl+Shift+D")),
              QStringLiteral("文件菜单提供「复制画布」动作与 Ctrl+Shift+D"),
              action ? action->shortcut().toString() : QString());

    // 原件：两个图元 + 一段文字，足够验证图元、图层与背景一起被带走。
    CanvasSession* source = window.Tabs()->Current();
    window.InsertShape(ShapeType::RECTANGLE);
    window.InsertShape(ShapeType::ELLIPSE);
    CanvasScene* sourceScene = source->Scene();
    const int sourceItems = sourceScene->CanvasItemCount();
    const QString sourceUid = sourceScene->CanvasUid();
    const QString sourceName = source->DisplayName();
    const QPointF sourceFirstPos = sourceScene->CanvasItems().constFirst()->pos();

    // 触发动作（菜单和快捷键都走这条路径）而不是直接调方法。
    if (action) {
        action->trigger();
    }
    QApplication::processEvents();

    CanvasSession* copy = window.Tabs()->Current();
    ctx.Check(window.Tabs()->Count() == 2 && copy && copy != source, QStringLiteral("复制后新开一个标签并切到副本"),
              QStringLiteral("count=%1").arg(window.Tabs()->Count()));
    ctx.Check(copy && copy->Scene()->CanvasItemCount() == sourceItems, QStringLiteral("副本带走全部图元"),
              QStringLiteral("%1 vs %2").arg(copy ? copy->Scene()->CanvasItemCount() : -1).arg(sourceItems));
    ctx.Check(copy && copy->Scene()->CanvasUid() != sourceUid,
              QStringLiteral("副本换新画布 uid，日志不会和原件混成一份"));
    ctx.Check(copy && copy->DisplayName() == sourceName + QStringLiteral(" 副本"),
              QStringLiteral("副本按原名加「副本」命名"), copy ? copy->DisplayName() : QString());
    ctx.Check(copy && copy->FilePath().isEmpty() && copy->HasUnsavedChanges(),
              QStringLiteral("副本没有文件路径，按未保存处理"));
    ctx.Check(copy && copy->Undo()->count() == 0, QStringLiteral("副本撤销栈是空的，不继承原件的历史"));
    if (copy) {
        const QString tabText = window.Tabs()->Tabs()->tabText(window.Tabs()->IndexOf(copy));
        ctx.Check(tabText.startsWith(QStringLiteral("• ")), QStringLiteral("副本标签带未保存圆点"), tabText);
    }

    // 独立性：改副本不动原件。
    if (copy && !copy->Scene()->CanvasItems().isEmpty()) {
        copy->Scene()->CanvasItems().constFirst()->setPos(QPointF(999.0, 999.0));
    }
    ctx.Check(sourceScene->CanvasItems().constFirst()->pos() == sourceFirstPos,
              QStringLiteral("改副本的图元位置不影响原件"));

    // 再复制一次：名字递增编号，避免两个「副本」撞名。
    if (action) {
        action->trigger();
    }
    QApplication::processEvents();
    CanvasSession* secondCopy = window.Tabs()->Current();
    ctx.Check(window.Tabs()->Count() == 3 && secondCopy && secondCopy != copy &&
                  secondCopy->DisplayName() == sourceName + QStringLiteral(" 副本 2"),
              QStringLiteral("重复复制时名字递增为「副本 2」"), secondCopy ? secondCopy->DisplayName() : QString());

    // 保存后标记清掉：标签圆点与关闭询问都不再把副本当成未保存。
    const QString path = QDir(tempDir.path()).filePath(QStringLiteral("duplicated.sbcanvas"));
    const bool saved = window.Document()->SaveToFile(path);
    ctx.Check(saved && secondCopy && !secondCopy->HasUnsavedChanges(), QStringLiteral("副本保存后不再算未保存"),
              saved ? QStringLiteral("saved") : QStringLiteral("failed"));
    ctx.Check(QFileInfo(path).exists(), QStringLiteral("副本另存为写出了真实文件"));
    if (secondCopy) {
        const QString tabText = window.Tabs()->Tabs()->tabText(window.Tabs()->IndexOf(secondCopy));
        ctx.Check(!tabText.startsWith(QStringLiteral("• ")), QStringLiteral("保存后标签圆点消失"), tabText);
    }
    if (auto* sourceTab = source) {
        ctx.Check(sourceTab->Undo()->count() > 0 && sourceTab->HasUnsavedChanges(),
                  QStringLiteral("复制与保存副本都不清原件的修改状态"));
    }
}
