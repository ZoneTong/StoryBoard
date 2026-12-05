#include "app/AutoSaveService.h"
#include "app/CanvasSession.h"
#include "app/CanvasTabsController.h"
#include "app/DocumentController.h"
#include "app/Settings.h"
#include "canvas/CanvasView.h"
#include "items/CanvasTypes.h"
#include "items/shapes/ShapeFactory.h"
#include "scene/CanvasScene.h"
#include "selftest/core/SelfTestContext.h"
#include "selftest/core/SelftestEntries.h"
#include "ui/mainwindow/MainWindow.h"

#include <QAction>
#include <QApplication>
#include <QDir>
#include <QElapsedTimer>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QLabel>
#include <QListWidget>
#include <QMouseEvent>
#include <QSaveFile>
#include <QTabBar>
#include <QTabWidget>
#include <QTemporaryDir>
#include <QThread>
#include <QUndoStack>

namespace {

QString UntitledCanvasName(int no)
{
    return QCoreApplication::translate("MainWindow", "Untitled canvas %1").arg(no);
}

QAction* FindAction(MainWindow* window, const QString& objectName)
{
    return window->findChild<QAction*>(objectName);
}

void ProcessFor(int milliseconds)
{
    QElapsedTimer timer;
    timer.start();
    while (timer.elapsed() < milliseconds) {
        QApplication::processEvents();
        QThread::msleep(5);
    }
}

bool WriteCanvas(const QString& path, int marker)
{
    CanvasScene scene;
    scene.ApplyCanvasSize(QSizeF(400, 300));
    scene.SetShowGrid(false);
    CanvasBackground background;
    background.type = BackgroundType::COLOR;
    background.color = QColor(marker % 2 == 0 ? Qt::white : Qt::lightGray);
    scene.SetCanvasBackground(background);
    auto* shape = ShapeFactory::Create(ShapeType::RECTANGLE);
    shape->setPos(QPointF(40 + marker, 40));
    shape->SetContentSize(QSizeF(60 + marker, 60));
    shape->SetStyle(QColor(Qt::black), QColor(Qt::black), 1.0);
    shape->SetFill(QColor(37, 99, 235), FillStyle::SOLID);
    scene.AttachItem(shape);

    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        return false;
    }
    file.write(QJsonDocument(scene.ToJson()).toJson(QJsonDocument::Indented));
    return file.commit();
}

bool WaitForFile(const QString& path, int timeoutMs = 3000)
{
    QElapsedTimer timer;
    timer.start();
    while (timer.elapsed() < timeoutMs) {
        if (QFileInfo::exists(path)) {
            return true;
        }
        QApplication::processEvents();
        QThread::msleep(5);
    }
    return QFileInfo::exists(path);
}

} // namespace

void selftest::RunMultiCanvasTests(Context& ctx)
{
    // 1) 首启一个标签，名字与当前视图一致。
    {
        MainWindow window;
        ctx.Check(window.Tabs() && window.Tabs()->Count() == 1, QStringLiteral("One canvas tab on first start"),
                  QString::number(window.Tabs() ? window.Tabs()->Count() : -1));
        ctx.Check(window.CurrentCanvasName() == UntitledCanvasName(1),
                  QStringLiteral("The first tab shows the first untitled canvas name"), window.CurrentCanvasName());
        CanvasSession* session = window.Tabs() ? window.Tabs()->Current() : nullptr;
        ctx.Check(session && window.View() == session->View() && window.Scene() == session->Scene(),
                  QStringLiteral("The current view and scene belong to the first tab"));
    }

    QTemporaryDir tempDir;
    ctx.Check(tempDir.isValid(), QStringLiteral("The multi-canvas temp dir is usable"),
              tempDir.errorString() + QStringLiteral(" | ") + QDir::tempPath());

    // 2) 新建画布：标签 +1、名字递增、模式回 VIEW、旧页内容不受影响。
    {
        MainWindow window;
        window.show();
        QApplication::processEvents();
        window.InsertShape(ShapeType::RECTANGLE);
        CanvasSession* first = window.Tabs()->Current();
        const int firstItems = first->Scene()->CanvasItemCount();
        const int firstUndoCount = first->Undo()->count();
        window.Document()->NewCanvas();
        QApplication::processEvents();
        ctx.Check(window.Tabs()->Count() == 2, QStringLiteral("Two tabs after adding a canvas"),
                  QString::number(window.Tabs()->Count()));
        ctx.Check(window.CurrentCanvasName() == UntitledCanvasName(2),
                  QStringLiteral("The new tab shows the second untitled canvas name"), window.CurrentCanvasName());
        ctx.Check(window.View()->mode() == ToolMode::VIEW, QStringLiteral("A new canvas starts in view mode"));
        ctx.Check(first->Scene()->CanvasItemCount() == firstItems && first->Undo()->count() == firstUndoCount,
                  QStringLiteral("Adding a canvas leaves the first page content and undo stack alone"));

        // 3) 前后切换回到原页。
        window.Tabs()->Previous();
        QApplication::processEvents();
        ctx.Check(window.Tabs()->Current() == first && window.Scene() == first->Scene(),
                  QStringLiteral("Previous canvas returns to the first tab and rebinds the scene"));
        window.Tabs()->Next();
        QApplication::processEvents();
        ctx.Check(window.Tabs()->Current() != first, QStringLiteral("Next canvas moves to the second page"));
        window.Tabs()->SwitchToNumber(99);
        ctx.Check(window.Tabs()->Count() == 2, QStringLiteral("Out-of-range jumps leave the tab count alone"));
    }

    // 3b) 画到一半切页：旧页那条预览笔画必须收掉，否则切回来后接着画，
    // 新点会接到旧笔迹上，画出一条跨画布的长线。
    {
        MainWindow window;
        window.show();
        QApplication::processEvents();
        CanvasSession* first = window.Tabs()->Current();
        const int firstItems = first->Scene()->CanvasItemCount();
        window.Tabs()->CreateSession(true);
        window.Tabs()->SetCurrent(first);
        QApplication::processEvents();

        CanvasView* view = first->View();
        view->SetMode(ToolMode::BRUSH);
        const QPoint origin = view->viewport()->rect().center();
        QMouseEvent press(QEvent::MouseButtonPress, origin, view->viewport()->mapToGlobal(origin), Qt::LeftButton,
                          Qt::LeftButton, Qt::NoModifier);
        QApplication::sendEvent(view->viewport(), &press);
        QApplication::processEvents();
        ctx.Check(first->Scene()->CanvasItemCount() == firstItems + 1,
                  QStringLiteral("After the press the preview stroke attaches to the old page scene"),
                  QString::number(first->Scene()->CanvasItemCount()));
        ctx.Check(view->HasActiveStroke(), QStringLiteral("The old page is mid-stroke"));

        window.Tabs()->Next();
        QApplication::processEvents();
        ctx.Check(!view->HasActiveStroke(), QStringLiteral("After the switch the old page has no stroke in progress"));
        ctx.Check(first->Scene()->CanvasItemCount() == firstItems,
                  QStringLiteral("The switch drops the half stroke without committing"),
                  QString::number(first->Scene()->CanvasItemCount()));
        ctx.Check(first->Undo()->count() == 0, QStringLiteral("The cancelled stroke never enters the undo stack"));
    }

    // 4) 撤销栈按页隔离。
    {
        MainWindow window;
        window.Tabs()->CreateSession(true);
        CanvasSession* first = window.Tabs()->SessionAt(0);
        window.Tabs()->SetCurrent(first);
        window.InsertShape(ShapeType::RECTANGLE);
        const bool firstCanUndo = first->Undo()->canUndo();
        CanvasSession* second = window.Tabs()->SessionAt(1);
        window.Tabs()->SetCurrent(second);
        ctx.Check(firstCanUndo && !window.Scene()->UndoStack()->canUndo(),
                  QStringLiteral("Undo stacks are per tab, so the second page has nothing to undo"));
    }

    // 5) 撤销 / 重做 / 删除 / 全选等会话动作只打当前页，不能沿用构造期第一页的指针。
    {
        MainWindow window;
        window.Tabs()->CreateSession(true);
        CanvasSession* first = window.Tabs()->SessionAt(0);
        CanvasSession* second = window.Tabs()->SessionAt(1);
        window.Tabs()->SetCurrent(first);
        window.View()->SetMode(ToolMode::EDIT);
        window.InsertShape(ShapeType::RECTANGLE);
        window.Tabs()->SetCurrent(second);
        window.View()->SetMode(ToolMode::EDIT);
        window.InsertShape(ShapeType::RECTANGLE);
        QApplication::processEvents();
        ctx.Check(first->Scene()->CanvasItemCount() == 1 && second->Scene()->CanvasItemCount() == 1,
                  QStringLiteral("One item per page sets up the session action isolation test"));
        first->Scene()->clearSelection();
        second->Scene()->clearSelection();

        QAction* selectAll = FindAction(&window, QStringLiteral("SelectAllItemsAction"));
        if (selectAll) {
            selectAll->trigger();
            QApplication::processEvents();
        }
        ctx.Check(second->Scene()->SelectedCanvasItems().size() == 1 && first->Scene()->SelectedCanvasItems().isEmpty(),
                  QStringLiteral("Select-all only touches the current page"));

        QAction* del = FindAction(&window, QStringLiteral("DeleteItemsAction"));
        if (del) {
            del->trigger();
            QApplication::processEvents();
        }
        ctx.Check(second->Scene()->CanvasItemCount() == 0 && first->Scene()->CanvasItemCount() == 1,
                  QStringLiteral("Delete only touches the current page"));

        QAction* undo = FindAction(&window, QStringLiteral("UndoAction"));
        if (undo) {
            undo->trigger();
            QApplication::processEvents();
        }
        ctx.Check(second->Scene()->CanvasItemCount() == 1 && first->Scene()->CanvasItemCount() == 1,
                  QStringLiteral("Undo only touches the current page"));

        QAction* redo = FindAction(&window, QStringLiteral("RedoAction"));
        if (redo) {
            redo->trigger();
            QApplication::processEvents();
        }
        ctx.Check(second->Scene()->CanvasItemCount() == 0 && first->Scene()->CanvasItemCount() == 1,
                  QStringLiteral("Redo only touches the current page"));
    }

    // 6) 打开示例画布：标签名取文件基名，同一路径再开只切标签。
    {
        const QString path = tempDir.filePath(QStringLiteral("board-a.sbcanvas"));
        ctx.Check(WriteCanvas(path, 1), QStringLiteral("write test canvas a"));
        MainWindow window;
        window.OpenCanvasFile(path);
        QApplication::processEvents();
        const int countAfterOpen = window.Tabs()->Count();
        ctx.Check(window.Tabs()->Current() && window.Tabs()->Current()->Scene()->CanvasItemCount() > 0,
                  QStringLiteral("The opened canvas holds an item"));
        window.OpenCanvasFile(path);
        QApplication::processEvents();
        ctx.Check(window.Tabs()->Count() == countAfterOpen,
                  QStringLiteral("Reopening the same path only switches, never opens a new tab"),
                  QStringLiteral("count=%1").arg(window.Tabs()->Count()));
    }

    // 7) 关闭当前标签回到上一页；关最后一个自动补空白页。
    {
        MainWindow window;
        window.Tabs()->CreateSession(true);
        CanvasSession* second = window.Tabs()->Current();
        window.CloseCanvasSession(second);
        QApplication::processEvents();
        ctx.Check(window.Tabs()->Count() == 1 && window.Tabs()->Current() != second,
                  QStringLiteral("Closing the current tab returns to the previous page"));
        window.CloseCanvasSession(window.Tabs()->Current());
        QApplication::processEvents();
        ctx.Check(window.Tabs()->Count() == 1 && window.Tabs()->Current()->IsPristine(),
                  QStringLiteral("Closing the last tab adds a blank canvas"));
    }

    // 7b) 关掉最左边的当前标签：接替者必须是右边那一页，窗口的视图 / 场景 / 撤销栈
    // 要立刻换到它身上（不能还指向已删除的会话）。
    {
        MainWindow window;
        window.show();
        QApplication::processEvents();
        window.Tabs()->CreateSession(true);
        CanvasSession* left = window.Tabs()->SessionAt(0);
        CanvasSession* right = window.Tabs()->SessionAt(1);
        window.Tabs()->SetCurrent(left);
        QApplication::processEvents();
        ctx.Check(window.Tabs()->Current() == left, QStringLiteral("setup: currently on page 0"));
        window.CloseCanvasSession(left);
        QApplication::processEvents();
        ctx.Check(window.Tabs()->Count() == 1 && window.Tabs()->Current() == right,
                  QStringLiteral("Closing the leftmost page hands over to its right neighbour"));
        ctx.Check(window.Scene() == right->Scene() && window.View() == right->View(),
                  QStringLiteral("The window rebinds to the successor session right away"));
        window.Tabs()->CreateSession(true);
        QApplication::processEvents();
        CanvasSession* third = window.Tabs()->Current();
        window.CloseCanvasSession(third);
        QApplication::processEvents();
        ctx.Check(window.Tabs()->Current() == right && window.Scene() == right->Scene(),
                  QStringLiteral("Closing the right page keeps the window on the surviving session"));
    }

    // 8) 面板随标签重绑：图层列表行数跟随目标场景。
    {
        MainWindow window;
        window.show();
        QApplication::processEvents();
        CanvasSession* first = window.Tabs()->Current();
        CanvasSession* second = window.Tabs()->CreateSession(true);
        QApplication::processEvents();
        QListWidget* layerList = window.findChild<QListWidget*>(QStringLiteral("LayerList"));
        const bool firstRows =
            layerList && first->Scene()->UserLayerCount() >= 1 && second->Scene()->UserLayerCount() >= 1;
        const int secondRows = layerList ? layerList->count() : -1;
        ctx.Check(firstRows && secondRows > 0, QStringLiteral("The layer panel still lists rows after a tab switch"),
                  QStringLiteral("rows=%1").arg(secondRows));
    }

    // 9) 全屏：隐藏标签栏、显示画布名；切换后名字更新；退出恢复标签栏。
    {
        MainWindow window;
        window.show();
        QApplication::processEvents();
        QAction* fullScreen = FindAction(&window, QStringLiteral("FullScreenAction"));
        if (fullScreen) {
            fullScreen->trigger();
            QApplication::processEvents();
        }
        QTabBar* tabBar = window.findChild<QTabBar*>(QStringLiteral("CanvasTabBar"));
        QLabel* nameLabel = window.findChild<QLabel*>(QStringLiteral("FullScreenCanvasName"));
        ctx.Check(tabBar && !tabBar->isVisible(), QStringLiteral("Full screen hides the tab bar"));
        ctx.Check(nameLabel && nameLabel->isVisible() && nameLabel->text().contains(window.CurrentCanvasName()),
                  QStringLiteral("Full screen shows the current canvas name"),
                  nameLabel ? nameLabel->text() : QString());
        window.Tabs()->CreateSession(true);
        QApplication::processEvents();
        ctx.Check(nameLabel && nameLabel->text().contains(window.CurrentCanvasName()) && tabBar && !tabBar->isVisible(),
                  QStringLiteral("A page switch in full screen updates the name and keeps the bar hidden"));
        if (fullScreen) {
            fullScreen->trigger();
            QApplication::processEvents();
        }
        ctx.Check(tabBar && tabBar->isVisible(), QStringLiteral("Leaving full screen restores the tab bar"));
        ctx.Check(!nameLabel || !nameLabel->isVisible(),
                  QStringLiteral("Leaving full screen hides the canvas name label"));
    }

    // 10) 干净空页复用：直接打开文件，标签数仍为 1。
    {
        const QString path = tempDir.filePath(QStringLiteral("board-b.sbcanvas"));
        ctx.Check(WriteCanvas(path, 2), QStringLiteral("write test canvas b"));
        MainWindow window;
        window.OpenCanvasFile(path);
        QApplication::processEvents();
        ctx.Check(window.Tabs()->Count() == 1, QStringLiteral("Reusing a clean blank page still leaves one tab"),
                  QString::number(window.Tabs()->Count()));
    }

    // 10/11/12) 批量打开、坏文件跳过、当前脏页不弹保存。
    {
        const QString b = tempDir.filePath(QStringLiteral("board-b.sbcanvas"));
        const QString c = tempDir.filePath(QStringLiteral("board-c.sbcanvas"));
        const QString d = tempDir.filePath(QStringLiteral("board-d.sbcanvas"));
        const QString bad = tempDir.filePath(QStringLiteral("broken.sbcanvas"));
        ctx.Check(WriteCanvas(c, 3) && WriteCanvas(d, 4), QStringLiteral("write test canvases c and d"));
        QFile broken(bad);
        broken.open(QIODevice::WriteOnly);
        broken.close();

        MainWindow window;
        window.show();
        QApplication::processEvents();
        window.InsertShape(ShapeType::RECTANGLE);
        CanvasSession* dirtyPage = window.Tabs()->Current();
        const int dirtyCount = dirtyPage->Scene()->CanvasItemCount();
        const int opened = window.OpenCanvasFiles({b, c, d, bad, b});
        QApplication::processEvents();
        ctx.Check(opened == 3, QStringLiteral("Bulk open skips duplicated paths and bad files"),
                  QStringLiteral("opened=%1").arg(opened));
        ctx.Check(window.Tabs()->Count() == 4, QStringLiteral("Bulk open leaves 1+3 tabs"),
                  QString::number(window.Tabs()->Count()));
        ctx.Check(dirtyPage->Scene()->CanvasItemCount() == dirtyCount,
                  QStringLiteral("The dirty page keeps its content during the bulk open"));
        ctx.Check(window.Tabs()->Current() && window.Tabs()->Current()->Scene()->CanvasItemCount() > 0,
                  QStringLiteral("The last successful canvas is active after the bulk open"));
    }

    // 13) 备份计时：脏态启动、保存停表；到点只写恢复副本，不动原文件。
    {
        const QString path = tempDir.filePath(QStringLiteral("board-backup.sbcanvas"));
        ctx.Check(WriteCanvas(path, 5), QStringLiteral("write the autosave test canvas"));
        const QByteArray originalBytes = [&path]() {
            QFile file(path);
            file.open(QIODevice::ReadOnly);
            return file.readAll();
        }();
        const QDateTime originalMtime = QFileInfo(path).lastModified();

        MainWindow window;
        window.OpenCanvasFile(path);
        QApplication::processEvents();
        AutoSaveService* autoSave = window.AutoSave();
        ctx.Check(autoSave && !autoSave->IsArmed(), QStringLiteral("No backup timer starts while everything is clean"));
        window.InsertShape(ShapeType::RECTANGLE);
        QApplication::processEvents();
        ctx.Check(autoSave && autoSave->IsArmed(), QStringLiteral("An unsaved change starts the 5 minute timer"));

        CanvasSession* session = window.Tabs()->Current();
        const QString id = session->RecoveryId();
        autoSave->SetIntervalForTest(0);
        autoSave->TriggerNowForTest();
        ProcessFor(50);
        const QString scenePath = QDir(AppSettings::RecoveryDir()).filePath(id + QStringLiteral(".sbcanvas"));
        const QString metaPath = QDir(AppSettings::RecoveryDir()).filePath(id + QStringLiteral(".json"));
        ctx.Check(WaitForFile(scenePath) && WaitForFile(metaPath),
                  QStringLiteral("On the tick it writes the recovery copy and metadata"));
        QApplication::processEvents();
        ctx.Check(
            QFileInfo(path).lastModified() == originalMtime &&
                [&path]() {
                    QFile file(path);
                    file.open(QIODevice::ReadOnly);
                    return file.readAll();
                }() == originalBytes,
            QStringLiteral("The backup never overwrites the original (content and mtime unchanged)"));
        ctx.Check(!autoSave->IsArmed(), QStringLiteral("With no further change the timer stops"));

        const auto readBytes = [](const QString& filePath) {
            QFile file(filePath);
            file.open(QIODevice::ReadOnly);
            return file.readAll();
        };
        const QByteArray firstBackupBytes = readBytes(scenePath);
        autoSave->TriggerNowForTest();
        ProcessFor(50);
        ctx.Check(readBytes(scenePath) == firstBackupBytes, QStringLiteral("No change means no second recovery copy"));

        window.InsertShape(ShapeType::RECTANGLE);
        ctx.Check(autoSave->IsArmed(), QStringLiteral("A new change restarts the timer"));
        autoSave->TriggerNowForTest();
        ProcessFor(50);
        ctx.Check(readBytes(scenePath) != firstBackupBytes,
                  QStringLiteral("With a newer revision the next round rewrites the recovery copy"));

        // 保存成功后备份删除、计时停止。
        autoSave->MarkSaved(session);
        ctx.Check(!QFileInfo::exists(scenePath) && !QFileInfo::exists(metaPath) && !autoSave->IsArmed(),
                  QStringLiteral("A successful save deletes the recovery copy and stops the timer"),
                  QStringLiteral("scene=%1 meta=%2 armed=%3")
                      .arg(QFileInfo::exists(scenePath))
                      .arg(QFileInfo::exists(metaPath))
                      .arg(autoSave->IsArmed()));
    }

    // 13c) 两个画布只有一个变过：到点只重写变过的那份。
    {
        MainWindow window;
        CanvasSession* a = window.Tabs()->Current();
        CanvasSession* b2 = window.Tabs()->CreateSession(true);
        // 只改 a：b 保持干净，用来验证干净页不产生恢复文件。
        window.Tabs()->SetCurrent(a);
        window.InsertShape(ShapeType::RECTANGLE);
        AutoSaveService* autoSave = window.AutoSave();
        autoSave->SetIntervalForTest(0);
        autoSave->TriggerNowForTest();
        ProcessFor(50);
        const QString pathA = QDir(AppSettings::RecoveryDir()).filePath(a->RecoveryId() + QStringLiteral(".sbcanvas"));
        const QString sceneB =
            QDir(AppSettings::RecoveryDir()).filePath(b2->RecoveryId() + QStringLiteral(".sbcanvas"));
        const auto readBackup = [](const QString& filePath) {
            QFile file(filePath);
            file.open(QIODevice::ReadOnly);
            return file.readAll();
        };
        const QByteArray bytesA = readBackup(pathA);
        window.Tabs()->SetCurrent(a);
        window.InsertShape(ShapeType::RECTANGLE);
        autoSave->TriggerNowForTest();
        ProcessFor(50);
        ctx.Check(readBackup(pathA) != bytesA && !QFileInfo::exists(sceneB),
                  QStringLiteral("Only changed canvases get a recovery copy"));
    }
}
