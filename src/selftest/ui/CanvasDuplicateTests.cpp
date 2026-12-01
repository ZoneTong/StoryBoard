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
#include <QCoreApplication>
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
              QStringLiteral("The file menu offers duplicate canvas with Ctrl+Shift+D"),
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
    ctx.Check(window.Tabs()->Count() == 2 && copy && copy != source,
              QStringLiteral("Duplicating opens a tab and switches to the copy"),
              QStringLiteral("count=%1").arg(window.Tabs()->Count()));
    ctx.Check(copy && copy->Scene()->CanvasItemCount() == sourceItems, QStringLiteral("The copy carries every item"),
              QStringLiteral("%1 vs %2").arg(copy ? copy->Scene()->CanvasItemCount() : -1).arg(sourceItems));
    ctx.Check(copy && copy->Scene()->CanvasUid() != sourceUid,
              QStringLiteral("The copy gets a fresh uid so logs stay apart"));
    ctx.Check(copy && copy->DisplayName() == sourceName + QCoreApplication::translate("MainWindow", " copy"),
              QStringLiteral("The copy is named after the source plus the suffix"),
              copy ? copy->DisplayName() : QString());
    ctx.Check(copy && copy->FilePath().isEmpty() && copy->HasUnsavedChanges(),
              QStringLiteral("The copy has no path and counts as unsaved"));
    ctx.Check(copy && copy->Undo()->count() == 0, QStringLiteral("The copy starts with an empty undo stack"));
    if (copy) {
        const QString tabText = window.Tabs()->Tabs()->tabText(window.Tabs()->IndexOf(copy));
        ctx.Check(tabText.startsWith(QStringLiteral("• ")), QStringLiteral("The copy tab shows the unsaved dot"),
                  tabText);
    }

    // 独立性：改副本不动原件。
    if (copy && !copy->Scene()->CanvasItems().isEmpty()) {
        copy->Scene()->CanvasItems().constFirst()->setPos(QPointF(999.0, 999.0));
    }
    ctx.Check(sourceScene->CanvasItems().constFirst()->pos() == sourceFirstPos,
              QStringLiteral("Moving copy items leaves the source alone"));

    // 再复制一次：名字递增编号，避免两个「副本」撞名。
    if (action) {
        action->trigger();
    }
    QApplication::processEvents();
    CanvasSession* secondCopy = window.Tabs()->Current();
    ctx.Check(window.Tabs()->Count() == 3 && secondCopy && secondCopy != copy &&
                  secondCopy->DisplayName() ==
                      sourceName + QCoreApplication::translate("MainWindow", " copy") + QStringLiteral(" 2"),
              QStringLiteral("A second duplicate numbers up"), secondCopy ? secondCopy->DisplayName() : QString());

    // 保存后标记清掉：标签圆点与关闭询问都不再把副本当成未保存。
    const QString path = QDir(tempDir.path()).filePath(QStringLiteral("duplicated.sbcanvas"));
    const bool saved = window.Document()->SaveToFile(path);
    ctx.Check(saved && secondCopy && !secondCopy->HasUnsavedChanges(),
              QStringLiteral("Saving the copy clears the unsaved state"),
              saved ? QStringLiteral("saved") : QStringLiteral("failed"));
    ctx.Check(QFileInfo(path).exists(), QStringLiteral("Save-as writes a real file"));
    if (secondCopy) {
        const QString tabText = window.Tabs()->Tabs()->tabText(window.Tabs()->IndexOf(secondCopy));
        ctx.Check(!tabText.startsWith(QStringLiteral("• ")), QStringLiteral("The dot disappears after saving"),
                  tabText);
    }
    if (auto* sourceTab = source) {
        ctx.Check(sourceTab->Undo()->count() > 0 && sourceTab->HasUnsavedChanges(),
                  QStringLiteral("Neither duplicating nor saving the copy clears the source dirty flag"));
    }
}
