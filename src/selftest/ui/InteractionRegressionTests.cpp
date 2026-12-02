// 三条只能靠“真实操作顺序”暴露的回归，改成进程内事件断言：
// 1) 双击图形建容器文字后按 Esc，不应留下空文字块与撤销记录（审查 14）；
// 2) 插入自定义图形失败时不得把用户从当前工具拽到编辑模式（审查 10）；
// 3) 曲线刀线的切口宽度必须等于看得见的笔迹宽度，缩放过的刀不能切成细缝（审查 5）。
#include "canvas/CanvasView.h"
#include "items/CanvasItem.h"
#include "items/lines/CurveItem.h"
#include "items/polygon/PolygonItem.h"
#include "items/shapes/ShapeFactory.h"
#include "items/shapes/StarItem.h"
#include "items/text/TextItem.h"
#include "ops/LineSplitOps.h"
#include "scene/CanvasScene.h"
#include "selftest/core/SelfTestContext.h"
#include "selftest/core/SelftestEntries.h"
#include "ui/mainwindow/MainWindow.h"

#include <QApplication>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPolygonF>
#include <QTextEdit>
#include <QThread>
#include <QUndoStack>
#include <QVector>
#include <QtMath>
#include <algorithm>
#include <cstdio>

namespace {

void SendDoubleClick(CanvasView* view, const QPoint& position)
{
    QMouseEvent event(QEvent::MouseButtonDblClick, QPointF(position), QPointF(view->viewport()->mapToGlobal(position)),
                      Qt::LeftButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(view->viewport(), &event);
    QApplication::processEvents();
}

void SendMouse(QWidget* target, QEvent::Type type, const QPoint& position, Qt::MouseButton button = Qt::LeftButton,
               Qt::MouseButtons buttons = Qt::LeftButton)
{
    QMouseEvent event(type, QPointF(position), QPointF(target->mapToGlobal(position)), button, buttons, Qt::NoModifier);
    QApplication::sendEvent(target, &event);
    QApplication::processEvents();
}

void SendEscape(QWidget* target)
{
    if (!target) {
        return;
    }
    QKeyEvent event(QEvent::KeyPress, Qt::Key_Escape, Qt::NoModifier);
    QApplication::sendEvent(target, &event);
    QApplication::processEvents();
}

int TextItemCount(CanvasScene* scene)
{
    int count = 0;
    for (CanvasItem* item : scene->CanvasItems()) {
        if (qobject_cast<TextItem*>(item)) {
            ++count;
        }
    }
    return count;
}

// 多边形碎片在场景里的可见轮廓包围盒。
QRectF FragmentBounds(PolygonItem* fragment)
{
    QPainterPath painted;
    for (const PolygonItem::Layer& layer : fragment->Layers()) {
        painted.addPath(fragment->mapToScene(fragment->MapLayerPath(layer.path)));
    }
    return painted.boundingRect();
}

// 写出两份模板：一份合法（星形），一份坏 JSON；外加一个不存在的路径。
QString WriteProbeTemplate(const QString& directory, bool valid)
{
    QDir().mkpath(directory);
    const QString path = QDir(directory).filePath(valid ? QStringLiteral("probe-star.sbcanvas")
                                                        : QStringLiteral("probe-broken.sbcanvas"));
    QFile file(path);
    if (!file.open(QIODevice::WriteOnly)) {
        return QString();
    }
    if (!valid) {
        file.write("{ this is not a canvas }");
        file.close();
        return path;
    }
    StarItem star;
    star.setPos(QPointF(12.0, 18.0));
    star.SetContentSize(QSizeF(160.0, 100.0));
    QJsonObject root;
    root.insert(QStringLiteral("format"), QStringLiteral("StoryBoardCanvas"));
    root.insert(QStringLiteral("items"), QJsonArray{star.ToJson()});
    file.write(QJsonDocument(root).toJson(QJsonDocument::Indented));
    file.close();
    return path;
}

} // namespace

void selftest::RunInteractionRegressionTests(Context& ctx)
{
    MainWindow window;
    window.resize(1200, 800);
    window.show();
    QApplication::processEvents();

    CanvasView* view = window.View();
    CanvasScene* scene = window.Scene();
    if (!view || !scene) {
        ctx.Check(false, QStringLiteral("The interaction checks have a view and a scene"));
        return;
    }

    // 审查 14：双击图形建出来的容器文字是“草稿”，Esc 应当整份收回。
    {
        window.SetToolMode(ToolMode::EDIT);
        auto* rect = ShapeFactory::Create(ShapeType::RECTANGLE);
        rect->SetContentSize(QSizeF(180.0, 120.0));
        rect->setPos(QPointF(240.0, 240.0));
        scene->AddItemsWithUndo({rect}, QStringLiteral("Add rect"));
        view->centerOn(rect->mapRectToScene(rect->ContentRect()).center());
        QApplication::processEvents();

        const int itemsBefore = scene->CanvasItemCount();
        const int undoBefore = scene->UndoStack() ? scene->UndoStack()->count() : 0;

        SendDoubleClick(view, view->mapFromScene(rect->mapRectToScene(rect->ContentRect()).center()));
        QTextEdit* edit = view->viewport()->findChild<QTextEdit*>(QStringLiteral("CanvasTextEditor"));
        const bool draftOpened = edit && view->IsTextEditing();
        ctx.Check(draftOpened && scene->CanvasItemCount() == itemsBefore + 1 && TextItemCount(scene) == 1,
                  QStringLiteral("Double-clicking a shape opens an empty container text draft"),
                  QStringLiteral("editing=%1 items=%2 texts=%3")
                      .arg(view->IsTextEditing() ? 1 : 0)
                      .arg(scene->CanvasItemCount())
                      .arg(TextItemCount(scene)));

        SendEscape(edit);
        ctx.Check(!view->IsTextEditing() && scene->CanvasItemCount() == itemsBefore && TextItemCount(scene) == 0 &&
                      (scene->UndoStack() ? scene->UndoStack()->count() : 0) == undoBefore,
                  QStringLiteral("Escape throws the draft away without an undo record"),
                  QStringLiteral("editing=%1 items=%2 texts=%3 undo=%4")
                      .arg(view->IsTextEditing() ? 1 : 0)
                      .arg(scene->CanvasItemCount())
                      .arg(TextItemCount(scene))
                      .arg(scene->UndoStack() ? scene->UndoStack()->count() : -1));

        // 同一入口输入正文再提交：文字留下，且只补一条撤销记录。
        SendDoubleClick(view, view->mapFromScene(rect->mapRectToScene(rect->ContentRect()).center()));
        edit = view->viewport()->findChild<QTextEdit*>(QStringLiteral("CanvasTextEditor"));
        if (edit) {
            edit->setPlainText(QStringLiteral("Container"));
            QApplication::processEvents();
        }
        view->EndTextEdit();
        QApplication::processEvents();
        TextItem* container = nullptr;
        for (CanvasItem* item : scene->CanvasItems()) {
            if (auto* text = qobject_cast<TextItem*>(item)) {
                container = text;
            }
        }
        ctx.Check(container && container->ContainerUid() == rect->Uid() &&
                      container->Text() == QStringLiteral("Container") &&
                      (scene->UndoStack() ? scene->UndoStack()->count() : 0) == undoBefore + 1,
                  QStringLiteral("Typed container text stays bound to its shape with one undo record"),
                  QStringLiteral("texts=%1 bound=%2 undo=%3")
                      .arg(TextItemCount(scene))
                      .arg(container && container->ContainerUid() == rect->Uid() ? 1 : 0)
                      .arg(scene->UndoStack() ? scene->UndoStack()->count() : -1));
    }

    // 审查 10：插入自定义图形先校验、后切模式；失败路径不许改用户的工具。
    {
        const QString shapesDir = QDir(ctx.workDirectory).filePath(QStringLiteral("interaction-shapes"));
        const QString validTemplate = WriteProbeTemplate(shapesDir, true);
        const QString brokenTemplate = WriteProbeTemplate(shapesDir, false);
        const QString missingTemplate = QDir(shapesDir).filePath(QStringLiteral("no-such-shape.sbcanvas"));

        window.SetToolMode(ToolMode::BRUSH);
        const int itemsBefore = scene->CanvasItemCount();

        window.InsertCustomShape(missingTemplate);
        QApplication::processEvents();
        ctx.Check(view->mode() == ToolMode::BRUSH && scene->CanvasItemCount() == itemsBefore,
                  QStringLiteral("A missing custom shape leaves the tool and the canvas alone"),
                  QStringLiteral("mode=%1 items=%2").arg(static_cast<int>(view->mode())).arg(scene->CanvasItemCount()));

        window.InsertCustomShape(brokenTemplate);
        QApplication::processEvents();
        ctx.Check(view->mode() == ToolMode::BRUSH && scene->CanvasItemCount() == itemsBefore,
                  QStringLiteral("A broken custom shape leaves the tool and the canvas alone"),
                  QStringLiteral("mode=%1 items=%2").arg(static_cast<int>(view->mode())).arg(scene->CanvasItemCount()));

        if (!validTemplate.isEmpty()) {
            window.InsertCustomShape(validTemplate);
            QApplication::processEvents();
            ctx.Check(
                view->mode() == ToolMode::EDIT && scene->CanvasItemCount() > itemsBefore,
                QStringLiteral("A readable custom shape still switches to editing"),
                QStringLiteral("mode=%1 items=%2").arg(static_cast<int>(view->mode())).arg(scene->CanvasItemCount()));
        }
        QDir(shapesDir).removeRecursively();
    }

    // 审查 5：曲线刀线的切口宽度 = 可见笔迹宽度；笔迹被内容尺寸放大后，切口同步变宽。
    {
        CanvasScene knifeScene;
        knifeScene.ApplyCanvasSize(QSizeF(800.0, 600.0));
        knifeScene.SetMode(ToolMode::EDIT);
        QUndoStack undo;
        knifeScene.SetUndoStack(&undo);

        auto* target = ShapeFactory::Create(ShapeType::RECTANGLE);
        target->SetContentSize(QSizeF(200.0, 200.0));
        target->setPos(QPointF(110.0, 150.0));
        target->SetFill(QColor(QStringLiteral("#2563EB")), FillStyle::SOLID);
        knifeScene.AddItemsWithUndo({target}, QStringLiteral("Add rect"));

        auto* knife = new CurveItem();
        const qreal baseWidth = 8.0;
        knife->SetStrokePoints({QPointF(80.0, 250.0), QPointF(320.0, 250.0)}, QColor(QStringLiteral("#1E293B")),
                               baseWidth);
        // 把内容尺寸放大一倍：按“基坐标描边、再按内容尺寸缩放”的绘制链，可见笔宽也翻倍。
        const QSizeF baseContent = knife->ContentSize();
        knife->SetContentSize(QSizeF(baseContent.width() * 2.0, baseContent.height() * 2.0));
        const QRectF knifeBox = knife->mapRectToScene(knife->ContentRect());
        knife->setPos(knife->pos() + QPointF(190.0 - knifeBox.center().x(), 250.0 - knifeBox.center().y()));
        knifeScene.AddItemsWithUndo({knife}, QStringLiteral("Add knife"));

        const qreal paintedWidth = knife->mapToScene(knife->PaintedShape()).boundingRect().height();
        ctx.Check(paintedWidth > baseWidth * 1.5, QStringLiteral("Scaling the knife scales the painted stroke width"),
                  QStringLiteral("painted=%1 base=%2").arg(paintedWidth).arg(baseWidth));

        knifeScene.clearSelection();
        target->setSelected(true);
        knife->setSelected(true);
        const bool split = LineSplitOps::Apply(&knifeScene, QStringLiteral("Split along line"));
        QList<QRectF> pieces;
        for (CanvasItem* item : knifeScene.CanvasItems()) {
            if (auto* fragment = dynamic_cast<PolygonItem*>(item)) {
                pieces.append(FragmentBounds(fragment));
            }
        }
        std::sort(pieces.begin(), pieces.end(),
                  [](const QRectF& a, const QRectF& b) { return a.center().y() < b.center().y(); });
        const qreal gap = pieces.size() == 2 ? pieces.at(1).top() - pieces.at(0).bottom() : -1.0;
        ctx.Check(split && pieces.size() == 2 && qAbs(gap - paintedWidth) <= 1.5,
                  QStringLiteral("The cut gap matches the visible brush width, not the unscaled stroke"),
                  QStringLiteral("pieces=%1 gap=%2 painted=%3 base=%4")
                      .arg(pieces.size())
                      .arg(gap)
                      .arg(paintedWidth)
                      .arg(baseWidth));
    }

    // 单选多边形时，轮廓上画出来的每个小方块都必须能拖动；拖动也要能撤销回原样。
    {
        window.SetToolMode(ToolMode::EDIT);
        QPolygonF hexagon;
        for (int i = 0; i < 6; ++i) {
            const qreal angle = M_PI / 3.0 * i - M_PI / 6.0;
            hexagon << QPointF(100.0 + 80.0 * qCos(angle), 100.0 + 80.0 * qSin(angle));
        }
        auto makePolygon = [&hexagon]() {
            QPainterPath path;
            path.addPolygon(hexagon);
            path.closeSubpath();
            PolygonItem::Layer layer;
            layer.path = path;
            layer.fill = QColor(QStringLiteral("#93C5FD"));
            layer.stroke = QColor(QStringLiteral("#1E3A8A"));
            layer.strokeWidth = 2.0;
            layer.filled = true;
            return new PolygonItem({layer}, FillStyle::SOLID, Qt::SolidLine);
        };

        auto* polygon = makePolygon();
        scene->AddItemsWithUndo({polygon}, QStringLiteral("Add polygon"));
        view->centerOn(polygon->mapRectToScene(polygon->ContentRect()).center());
        scene->clearSelection();
        polygon->setSelected(true);
        QApplication::processEvents();

        const HandleSpecList knobs = polygon->CustomHandles();
        const PolygonPathState baseline = polygon->PathState();
        QStringList unreachable;
        for (const HandleSpec& knob : knobs) {
            // 每轮先把几何复位：顶点拖动会归一化路径并改基准尺寸，残留会让下一轮判定失真。
            polygon->ApplyPathState(baseline);
            scene->clearSelection();
            polygon->setSelected(true);
            QApplication::processEvents();

            QPointF knobLocal = knob.position;
            for (const HandleSpec& fresh : polygon->CustomHandles()) {
                if (fresh.id == knob.id) {
                    knobLocal = fresh.position;
                }
            }
            const QPointF knobScene = polygon->mapToScene(knobLocal);
            const QPoint viewPos = view->mapFromScene(knobScene);
            const PolygonPathState before = polygon->PathState();
            SendMouse(view->viewport(), QEvent::MouseButtonPress, viewPos);
            SendMouse(view->viewport(), QEvent::MouseMove, viewPos + QPoint(9, 9), Qt::NoButton, Qt::LeftButton);
            SendMouse(view->viewport(), QEvent::MouseButtonRelease, viewPos + QPoint(9, 9), Qt::LeftButton,
                      Qt::NoButton);
            if (polygon->PathState().paths == before.paths) {
                unreachable << QStringLiteral("%1(local=%2,%3)")
                                   .arg(knob.id)
                                   .arg(qRound(knobLocal.x()))
                                   .arg(qRound(knobLocal.y()));
            }
            QThread::msleep(1200);
            QApplication::processEvents();
        }
        ctx.Check(!knobs.isEmpty() && unreachable.isEmpty(),
                  QStringLiteral("Every polygon vertex knob on the outline can be dragged"),
                  QStringLiteral("knobs=%1 stuck=%2").arg(knobs.size()).arg(unreachable.join(QStringLiteral(","))));

        // 顶点拖动会归一化路径并改基准尺寸，撤销必须把几何原样还回来。
        polygon->ApplyPathState(baseline);
        scene->clearSelection();
        polygon->setSelected(true);
        QApplication::processEvents();
        const HandleSpecList undoKnobs = polygon->CustomHandles();
        const PolygonPathState undoBaseline = polygon->PathState();
        const QPoint viewTarget = view->mapFromScene(polygon->mapToScene(undoKnobs.first().position));
        const int undoBefore = scene->UndoStack() ? scene->UndoStack()->count() : 0;
        SendMouse(view->viewport(), QEvent::MouseButtonPress, viewTarget);
        SendMouse(view->viewport(), QEvent::MouseMove, viewTarget + QPoint(11, 7), Qt::NoButton, Qt::LeftButton);
        SendMouse(view->viewport(), QEvent::MouseButtonRelease, viewTarget + QPoint(11, 7), Qt::LeftButton,
                  Qt::NoButton);
        const bool recorded = scene->UndoStack() && scene->UndoStack()->count() > undoBefore;
        if (recorded) {
            scene->UndoStack()->undo();
        }
        const PolygonPathState restored = polygon->PathState();
        ctx.Check(recorded && restored.paths == undoBaseline.paths && restored.pos == undoBaseline.pos &&
                      restored.contentSize == undoBaseline.contentSize && restored.baseSize == undoBaseline.baseSize,
                  QStringLiteral("Undoing a vertex drag restores the polygon geometry exactly"),
                  QStringLiteral("recorded=%1 content=%2,%3 base=%4,%5")
                      .arg(recorded ? 1 : 0)
                      .arg(restored.contentSize.width())
                      .arg(restored.contentSize.height())
                      .arg(restored.baseSize.width())
                      .arg(restored.baseSize.height()));
    }
}
