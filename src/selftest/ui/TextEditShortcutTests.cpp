// 就地编辑文字时的快捷键归属：输入框居中的时候，Ctrl+A / Delete / Ctrl+Z 这些键
// 必须落在输入框里。否则打字想全选正文，结果把整张画布的图元全选中了；按 Delete
// 想删一个字，反而删掉了选中的图元——都是“看着像手滑、实际上是抢键”的难用 bug。
#include "canvas/CanvasView.h"
#include "items/shapes/ShapeAbstractItem.h"
#include "items/shapes/ShapeFactory.h"
#include "items/text/TextItem.h"
#include "scene/CanvasScene.h"
#include "selftest/core/SelfTestContext.h"
#include "selftest/core/SelftestEntries.h"
#include "ui/mainwindow/MainWindow.h"

#include <QApplication>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QTextCursor>
#include <QTextEdit>

namespace {

void SendDoubleClick(CanvasView* view, const QPoint& position)
{
    QMouseEvent event(QEvent::MouseButtonDblClick, QPointF(position), QPointF(view->viewport()->mapToGlobal(position)),
                      Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(view->viewport(), &event);
    QApplication::processEvents();
}

} // namespace

void selftest::RunTextEditShortcutTests(Context& ctx)
{
    MainWindow window;
    window.resize(1200, 800);
    window.show();
    QApplication::processEvents();

    CanvasView* view = window.View();
    CanvasScene* scene = window.Scene();
    if (!view || !scene) {
        ctx.Check(false, QStringLiteral("The main window has a view and a scene"));
        return;
    }
    view->SetMode(ToolMode::EDIT);

    auto* text = new TextItem();
    text->SetTextFormat(QStringLiteral("Draft text"), text->TextFont(), QColor(QStringLiteral("#1E293B")));
    text->setPos(QPointF(160.0, 160.0));
    scene->AddItemsWithUndo({text}, QStringLiteral("Add text"));
    // 再放一件别的图元：Ctrl+A 要是被画布抢走，选中数会从 1 涨到 2。
    auto* shape = ShapeFactory::Create(ShapeType::RECTANGLE);
    shape->setPos(QPointF(420.0, 160.0));
    scene->AddItemsWithUndo({shape}, QStringLiteral("Add shape"));
    scene->clearSelection();
    scene->UndoStack()->setClean();

    SendDoubleClick(view, view->mapFromScene(text->mapRectToScene(text->ContentRect()).center()));
    ctx.Check(view->IsTextEditing(), QStringLiteral("Double-clicking the text opens the in-place editor"),
              QStringLiteral("editing=%1").arg(view->IsTextEditing() ? QStringLiteral("yes") : QStringLiteral("no")));

    QTextEdit* edit = view->viewport()->findChild<QTextEdit*>(QStringLiteral("CanvasTextEditor"));
    if (!edit) {
        ctx.Check(false, QStringLiteral("The in-place editor exists"));
        view->EndTextEdit();
        return;
    }

    // 一、输入框声明自己要处理这些快捷键，快捷键系统就不会再把它们派给画布动作。
    QKeyEvent selectAllOverride(QEvent::ShortcutOverride, Qt::Key_A, Qt::ControlModifier);
    QApplication::sendEvent(edit, &selectAllOverride);
    ctx.Check(selectAllOverride.isAccepted(), QStringLiteral("Ctrl+A is claimed by the in-place editor"));

    QKeyEvent deleteOverride(QEvent::ShortcutOverride, Qt::Key_Delete, Qt::NoModifier);
    QApplication::sendEvent(edit, &deleteOverride);
    ctx.Check(deleteOverride.isAccepted(), QStringLiteral("Delete is claimed by the in-place editor"));

    QKeyEvent undoOverride(QEvent::ShortcutOverride, Qt::Key_Z, Qt::ControlModifier);
    QApplication::sendEvent(edit, &undoOverride);
    ctx.Check(undoOverride.isAccepted(), QStringLiteral("Ctrl+Z is claimed by the in-place editor"));

    // 输入框不再无差别认领所有键：窗口级动作（插入函数 Ctrl+F、保存 Ctrl+S）要照常触发。
    QKeyEvent functionOverride(QEvent::ShortcutOverride, Qt::Key_F, Qt::ControlModifier);
    QApplication::sendEvent(edit, &functionOverride);
    QKeyEvent saveOverride(QEvent::ShortcutOverride, Qt::Key_S, Qt::ControlModifier);
    QApplication::sendEvent(edit, &saveOverride);
    ctx.Check(!functionOverride.isAccepted() && !saveOverride.isAccepted(),
              QStringLiteral("Window shortcuts stay alive while typing"),
              QStringLiteral("ctrl+f=%1 ctrl+s=%2")
                  .arg(functionOverride.isAccepted() ? 1 : 0)
                  .arg(saveOverride.isAccepted() ? 1 : 0));

    // 二、这些键真正按下时落在正文上：正文被全选，画布选中集不受影响。
    QKeyEvent selectAllKey(QEvent::KeyPress, Qt::Key_A, Qt::ControlModifier);
    QApplication::sendEvent(edit, &selectAllKey);
    ctx.Check(edit->textCursor().hasSelection(), QStringLiteral("Ctrl+A selects the editor text"));
    const QList<CanvasItem*> selected = scene->SelectedCanvasItems();
    ctx.Check(selected.size() == 1 && selected.constFirst() != shape,
              QStringLiteral("Ctrl+A leaves the canvas selection alone"),
              QStringLiteral("selected=%1").arg(selected.size()));

    view->EndTextEdit();
    ctx.Check(!view->IsTextEditing(), QStringLiteral("Leaving the editor clears the editing state"));
}
