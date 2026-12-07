// 就地编辑框要跟着画布走：缩放后字号按倍率换算、框子重新贴合图元；滚轮平移后
// 框子跟着图元一起移动。这两条任一失效，用户看到的都是“两份文字、一份还漂着”。
#include "canvas/CanvasView.h"
#include "items/text/TextItem.h"
#include "scene/CanvasScene.h"
#include "selftest/core/SelfTestContext.h"
#include "selftest/core/SelftestEntries.h"
#include "ui/mainwindow/MainWindow.h"

#include <QApplication>
#include <QMouseEvent>
#include <QScrollBar>
#include <QTextEdit>

namespace {

void SendDoubleClick(CanvasView* view, const QPoint& position)
{
    QMouseEvent event(QEvent::MouseButtonDblClick, QPointF(position), QPointF(view->viewport()->mapToGlobal(position)),
                      Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(view->viewport(), &event);
    QApplication::processEvents();
}

// 输入框左上角与图元内容框左上角的偏移只应剩输入框那圈 4px 余量。
int EditorAnchorDrift(CanvasView* view, TextItem* text, QTextEdit* edit)
{
    const QRect box = view->mapFromScene(text->mapRectToScene(text->ContentRect())).boundingRect();
    const QPoint expected = box.topLeft() - QPoint(4, 4);
    const QPoint actual = edit->geometry().topLeft();
    return qMax(qAbs(expected.x() - actual.x()), qAbs(expected.y() - actual.y()));
}

} // namespace

void selftest::RunTextEditFollowTests(Context& ctx)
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
    text->SetTextFormat(QStringLiteral("Follow me"), text->TextFont(), QColor(QStringLiteral("#1E293B")));
    text->setPos(QPointF(160.0, 160.0));
    scene->AddItemsWithUndo({text}, QStringLiteral("Add text"));
    view->centerOn(text->mapRectToScene(text->ContentRect()).center());
    QApplication::processEvents();

    SendDoubleClick(view, view->mapFromScene(text->mapRectToScene(text->ContentRect()).center()));
    QTextEdit* edit = view->viewport()->findChild<QTextEdit*>(QStringLiteral("CanvasTextEditor"));
    if (!edit || !view->IsTextEditing()) {
        ctx.Check(false, QStringLiteral("The in-place editor opens on double-click"));
        view->EndTextEdit();
        return;
    }
    ctx.Check(EditorAnchorDrift(view, text, edit) <= 2, QStringLiteral("The editor starts glued to the text"),
              QStringLiteral("drift=%1").arg(EditorAnchorDrift(view, text, edit)));

    // 一、放大：字号按倍率变大，框子重新贴合，不漂。
    // 不同平台字体度量与缩放档位不同，单档可能恰好取整到同一像素，这里放大到字号真的变了为止。
    const int pixelBefore = edit->font().pixelSize();
    const qreal zoomBefore = view->Zoom();
    for (int attempt = 0; attempt < 4 && edit->font().pixelSize() == pixelBefore; ++attempt) {
        view->ZoomIn();
        QApplication::processEvents();
    }
    const int expectedPixel = qMax(8, qRound(qMax<qreal>(1.0, text->TextFont().pointSizeF()) * view->Zoom()));
    ctx.Check(view->Zoom() > zoomBefore, QStringLiteral("Zooming in during editing changes the zoom"),
              QStringLiteral("zoom=%1").arg(view->Zoom()));
    ctx.Check(edit->font().pixelSize() == expectedPixel, QStringLiteral("The editor font follows the zoom"),
              QStringLiteral("pixel=%1 expected=%2 zoom=%3")
                  .arg(edit->font().pixelSize())
                  .arg(expectedPixel)
                  .arg(view->Zoom()));
    ctx.Check(EditorAnchorDrift(view, text, edit) <= 2, QStringLiteral("The editor stays glued after zooming"),
              QStringLiteral("drift=%1").arg(EditorAnchorDrift(view, text, edit)));
    ctx.Check(pixelBefore != expectedPixel, QStringLiteral("The font really changed with the zoom"),
              QStringLiteral("before=%1 after=%2 zoom=%3").arg(pixelBefore).arg(expectedPixel).arg(view->Zoom()));

    // 二、把视图挪走：框子跟着图元移动，而不是钉在原屏幕坐标。
    // centerOn 会被 sceneRect 夹住，窗口一适配就没得滚；直接推滚动条最稳。
    const QRect beforeScroll = edit->geometry();
    QScrollBar* vertical = view->verticalScrollBar();
    QScrollBar* horizontal = view->horizontalScrollBar();
    if (vertical && vertical->maximum() > vertical->minimum()) {
        vertical->setValue(vertical->maximum());
    } else if (horizontal && horizontal->maximum() > horizontal->minimum()) {
        horizontal->setValue(horizontal->maximum());
    }
    QApplication::processEvents();
    const bool scrollable = (vertical && vertical->maximum() > vertical->minimum()) ||
                            (horizontal && horizontal->maximum() > horizontal->minimum());
    if (scrollable) {
        ctx.Check(edit->geometry() != beforeScroll, QStringLiteral("The editor moves with the canvas scroll"),
                  QStringLiteral("before=%1,%2 after=%3,%4")
                      .arg(beforeScroll.x())
                      .arg(beforeScroll.y())
                      .arg(edit->geometry().x())
                      .arg(edit->geometry().y()));
    }
    ctx.Check(EditorAnchorDrift(view, text, edit) <= 2, QStringLiteral("The editor stays glued after scrolling"),
              QStringLiteral("drift=%1").arg(EditorAnchorDrift(view, text, edit)));

    // 三、窗口尺寸变化：缩到整张画板都放得下后内容在视口里居中，尺寸一变落点就变，
    // 只能靠 resize 钩子重新贴合（这条路没有滚动事件可借）。
    for (int step = 0; step < 6; ++step) {
        view->ZoomOut();
    }
    QApplication::processEvents();
    window.resize(900, 640);
    QApplication::processEvents();
    ctx.Check(EditorAnchorDrift(view, text, edit) <= 2, QStringLiteral("The editor follows a view resize"),
              QStringLiteral("drift=%1").arg(EditorAnchorDrift(view, text, edit)));

    view->EndTextEdit();
}
