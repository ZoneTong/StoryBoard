#include "app/I18n.h"
#include "app/Settings.h"
#include "canvas/CanvasView.h"
#include "io/CustomShapeTemplates.h"
#include "items/CanvasTypes.h"
#include "items/lines/CurveItem.h"
#include "items/lines/StraightLineItem.h"
#include "items/polygon/PolygonItem.h"
#include "items/shapes/ShapeAbstractItem.h"
#include "items/shapes/ShapeFactory.h"
#include "items/text/TextItem.h"
#include "lineart/LineArtConverter.h"
#include "lineart/LineArtDialog.h"
#include "lineart/LineArtPresets.h"
#include "ops/Alignment.h"
#include "ops/BoolOps.h"
#include "scene/CanvasScene.h"
#include "scene/Commands.h"
#include "selftest/core/SelfTestContext.h"
#include "selftest/core/SelftestEntries.h"
#include "selftest/core/SelftestHelpers.h"
#include "ui/dialogs/ExportDialog.h"
#include "ui/mainwindow/MainWindow.h"
#include "ui/panels/layers/LayerPanel.h"
#include "ui/panels/properties/PropertiesPanel.h"
#include "ui/settings/SettingsDialog.h"

#include <QAction>
#include <QApplication>
#include <QBuffer>
#include <QCheckBox>
#include <QComboBox>
#include <QContextMenuEvent>
#include <QCoreApplication>
#include <QDialogButtonBox>
#include <QDir>
#include <QDockWidget>
#include <QDoubleSpinBox>
#include <QFile>
#include <QFileInfo>
#include <QFont>
#include <QGroupBox>
#include <QImage>
#include <QImageWriter>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QLineF>
#include <QLinearGradient>
#include <QListWidget>
#include <QListWidgetItem>
#include <QMarginsF>
#include <QMenu>
#include <QMenuBar>
#include <QMouseEvent>
#include <QPageLayout>
#include <QPageSize>
#include <QPainter>
#include <QPainterPath>
#include <QPdfWriter>
#include <QPixmap>
#include <QPlainTextEdit>
#include <QPolygonF>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QSet>
#include <QSize>
#include <QSpinBox>
#include <QStandardPaths>
#include <QStringConverter>
#include <QTextEdit>
#include <QTextStream>
#include <QTimer>
#include <QToolBar>
#include <QToolButton>
#include <QUndoStack>
#include <QWheelEvent>
#include <QWidget>
#include <QWidgetAction>
#include <QtMath>
#include <cstdlib>


void selftest::RunViewInteractionTests(Context& ctx)
{
    CanvasScene& viewScene = ctx.viewScene;
    QUndoStack& viewUndo = ctx.viewUndo;

    viewScene.SetUndoStack(&viewUndo);
    viewScene.ApplyCanvasSize(QSizeF(1200, 800));
    viewScene.SetShowGrid(false);

    ctx.view = std::make_unique<CanvasView>(&viewScene);
    CanvasView& view = *ctx.view;
    view.resize(1000, 700);
    view.show();
    QApplication::processEvents();

    ctx.Check(view.metaObject()->indexOfSignal("editTextRequested(TextItem*)") < 0,
              QStringLiteral("右键独立编辑文字入口信号已移除"));
    ctx.Check(view.mode() == ToolMode::VIEW, QStringLiteral("默认模式为查看模式"));
    view.FitAll();
    QApplication::processEvents();

    view.SetBrushColor(QColor(QStringLiteral("#2563EB")));
    view.SetBrushWidth(7.0);
    view.SetMode(ToolMode::BRUSH);

    const QPoint brushStart = view.mapFromScene(QPointF(300, 300));
    const QPoint brushEnd = view.mapFromScene(QPointF(700, 500));
    SendMouseEvent(view.viewport(), QEvent::MouseButtonPress, brushStart, Qt::LeftButton, Qt::LeftButton);
    for (int i = 1; i <= 12; ++i) {
        // 加一点手抖，保持这条笔画是「曲线」样本（笔直笔画按需求 8 会归为直线图元）。
        const int jitter = (i % 2 == 0) ? 3 : -3;
        const QPoint point(brushStart.x() + (brushEnd.x() - brushStart.x()) * i / 12,
                           brushStart.y() + (brushEnd.y() - brushStart.y()) * i / 12 + jitter);
        SendMouseEvent(view.viewport(), QEvent::MouseMove, point, Qt::NoButton, Qt::LeftButton);
    }
    SendMouseEvent(view.viewport(), QEvent::MouseButtonRelease, brushEnd, Qt::LeftButton, Qt::NoButton);
    QApplication::processEvents();

    ctx.Check(viewScene.CanvasItemCount() == 1, QStringLiteral("鼠标绘制生成曲线"));
    CanvasItem* drawnItem = viewScene.CanvasItems().value(0);
    auto* drawnStroke = dynamic_cast<CurveItem*>(drawnItem);
    ctx.Check(drawnStroke != nullptr, QStringLiteral("绘制图元类型为曲线"));
    if (drawnStroke) {
        ctx.Check(drawnStroke->StrokeColor() == QColor(QStringLiteral("#2563EB")),
                  QStringLiteral("画笔颜色应用到图元"));
        ctx.Check(qAbs(drawnStroke->StrokeWidth() - 7.0) < 0.01, QStringLiteral("画笔粗细应用到图元"));
        ctx.Check(drawnStroke->LayerId() == viewScene.ActiveLayerId() && drawnStroke->ZOrder() == 1,
                  QStringLiteral("鼠标绘制落入当前图层"));
        ctx.Check(drawnStroke->ContentSize().width() > 300.0 && drawnStroke->ContentSize().height() > 150.0,
                  QStringLiteral("绘制曲线内容尺寸覆盖曲线范围"),
                  GeometryText(drawnStroke->pos(), drawnStroke->ContentSize()));
    }
    ctx.Check(viewUndo.count() == 1, QStringLiteral("鼠标绘制进入撤销栈"));
    viewUndo.undo();
    ctx.Check(viewScene.CanvasItemCount() == 0, QStringLiteral("撤销鼠标绘制"));
    viewUndo.redo();
    ctx.Check(viewScene.CanvasItemCount() == 1, QStringLiteral("重做鼠标绘制"));

    {
        // 需求 8：笔直的笔画收笔后直接落成直线类型图元。
        view.SetBrushColor(QColor(QStringLiteral("#DC2626")));
        view.SetBrushWidth(5.0);
        const QPoint lineStart = view.mapFromScene(QPointF(120, 620));
        const QPoint lineEnd = view.mapFromScene(QPointF(520, 620));
        SendMouseEvent(view.viewport(), QEvent::MouseButtonPress, lineStart, Qt::LeftButton, Qt::LeftButton);
        for (int i = 1; i <= 10; ++i) {
            const QPoint point(lineStart.x() + (lineEnd.x() - lineStart.x()) * i / 10, lineStart.y());
            SendMouseEvent(view.viewport(), QEvent::MouseMove, point, Qt::NoButton, Qt::LeftButton);
        }
        SendMouseEvent(view.viewport(), QEvent::MouseButtonRelease, lineEnd, Qt::LeftButton, Qt::NoButton);
        QApplication::processEvents();

        ctx.Check(viewScene.CanvasItemCount() == 2, QStringLiteral("笔直笔画收笔后新增一个图元"),
                  QString::number(viewScene.CanvasItemCount()));
        CanvasItem* straightItem = viewScene.CanvasItems().value(1);
        auto* lineShape = dynamic_cast<StraightLineItem*>(straightItem);
        ctx.Check(lineShape != nullptr, QStringLiteral("笔直笔画归为直线图元（曲线族的直线子型）"));
        if (lineShape) {
            ctx.Check(lineShape->StrokeColor() == QColor(QStringLiteral("#DC2626")) &&
                          qAbs(lineShape->StrokeWidth() - 5.0) < 0.01,
                      QStringLiteral("直线图元沿用画笔颜色与粗细"));
            // 需求 20：直线必须落在落笔位置——两个端点回到场景坐标后要对上起笔 / 收笔点。
            const QRectF lineBounds = lineShape->sceneBoundingRect();
            const QPointF boundsCenter = lineBounds.center();
            const QVector<QPointF> knots = lineShape->StrokePoints();
            const QPointF startScene = knots.isEmpty() ? QPointF() : lineShape->mapToScene(knots.constFirst());
            const QPointF endScene = knots.isEmpty() ? startScene : lineShape->mapToScene(knots.constLast());
            ctx.Check(qAbs(boundsCenter.x() - 320.0) < 8.0 && qAbs(boundsCenter.y() - 620.0) < 8.0 &&
                          qAbs(startScene.x() - 120.0) < 6.0 && qAbs(startScene.y() - 620.0) < 6.0 &&
                          qAbs(endScene.x() - 520.0) < 6.0 && qAbs(endScene.y() - 620.0) < 6.0,
                      QStringLiteral("直线图元落在落笔位置"),
                      QStringLiteral("center=(%1,%2) start=(%3,%4) end=(%5,%6) bounds=(%7,%8,%9,%10)")
                          .arg(boundsCenter.x())
                          .arg(boundsCenter.y())
                          .arg(startScene.x())
                          .arg(startScene.y())
                          .arg(endScene.x())
                          .arg(endScene.y())
                          .arg(lineBounds.left())
                          .arg(lineBounds.top())
                          .arg(lineBounds.right())
                          .arg(lineBounds.bottom()));
        }
        viewUndo.undo();
        ctx.Check(viewScene.CanvasItemCount() == 1, QStringLiteral("直线图元可撤销"));
    }

    {
        // 画笔图元只由自己画过的轨迹决定：收笔压在图形边上也不吸附、不写绑定。
        auto* rect = ShapeFactory::Create(ShapeType::RECTANGLE);
        rect->SetContentSize(QSizeF(160.0, 120.0));
        rect->setPos(QPointF(300.0, 150.0));
        viewScene.AddItemsWithUndo({rect}, QStringLiteral("Add rect"));

        view.SetBrushWidth(3.0);
        const QPoint touchStart = view.mapFromScene(QPointF(120.0, 620.0));
        const QPoint touchEnd = view.mapFromScene(QPointF(455.0, 210.0));
        SendMouseEvent(view.viewport(), QEvent::MouseButtonPress, touchStart, Qt::LeftButton, Qt::LeftButton);
        QPoint lastPoint = touchStart;
        for (int i = 1; i <= 10; ++i) {
            const int jitter = (i % 2 == 0) ? 4 : -4;
            lastPoint = QPoint(touchStart.x() + (touchEnd.x() - touchStart.x()) * i / 10,
                               touchStart.y() + (touchEnd.y() - touchStart.y()) * i / 10 + jitter);
            SendMouseEvent(view.viewport(), QEvent::MouseMove, lastPoint, Qt::NoButton, Qt::LeftButton);
        }
        SendMouseEvent(view.viewport(), QEvent::MouseButtonRelease, touchEnd, Qt::LeftButton, Qt::NoButton);
        QApplication::processEvents();

        auto* touching = dynamic_cast<CurveItem*>(viewScene.CanvasItems().constLast());
        ctx.Check(touching != nullptr, QStringLiteral("压着图形收笔仍落成曲线"),
                  QString::number(viewScene.CanvasItemCount()));
        if (touching) {
            const QVector<QPointF> knots = touching->StrokePoints();
            const QPointF endScene = knots.isEmpty() ? QPointF() : touching->mapToScene(knots.constLast());
            const QPointF drawnEnd = view.mapToScene(lastPoint);
            ctx.Check(touching->StartBinding().isEmpty() && touching->EndBinding().isEmpty(),
                      QStringLiteral("画笔图元不绑定旁边的图形"));
            ctx.Check(QLineF(endScene, drawnEnd).length() < 2.0, QStringLiteral("收笔停在画到的位置，不被吸到轮廓"),
                      QStringLiteral("end=(%1,%2) drawn=(%3,%4)")
                          .arg(endScene.x())
                          .arg(endScene.y())
                          .arg(drawnEnd.x())
                          .arg(drawnEnd.y()));
        }
        viewUndo.undo();
        viewUndo.undo();
        ctx.Check(viewScene.CanvasItemCount() == 1, QStringLiteral("画笔与图形测试清理干净"),
                  QString::number(viewScene.CanvasItemCount()));
    }

    {
        // 顶点旋钮只属于被选中的多边形：即使别的图元压在方块上，按下也要落到旋钮上。
        QPainterPath knobPath;
        knobPath.setFillRule(Qt::OddEvenFill);
        knobPath.addPolygon(
            QPolygonF({QPointF(0.0, 0.0), QPointF(200.0, 0.0), QPointF(200.0, 160.0), QPointF(0.0, 160.0)}));
        knobPath.closeSubpath();
        PolygonItem::Layer knobLayer;
        knobLayer.path = knobPath;
        knobLayer.fill = QColor(QStringLiteral("#2563EB"));
        knobLayer.stroke = QColor(QStringLiteral("#0F172A"));
        knobLayer.strokeWidth = 4.0;
        knobLayer.filled = true;
        knobLayer.role = PolygonItem::LayerRole::FILLED_AREA;
        const int knobCountBefore = viewScene.CanvasItemCount();
        auto* knobPolygon = new PolygonItem({knobLayer}, FillStyle::SOLID, Qt::SolidLine);
        knobPolygon->setPos(QPointF(420.0, 300.0));
        view.SetMode(ToolMode::EDIT);
        viewScene.AddItemsWithUndo({knobPolygon}, QStringLiteral("Add polygon"));
        viewScene.clearSelection();
        knobPolygon->setSelected(true);
        QApplication::processEvents();

        const HandleSpecList knobSpecs = knobPolygon->CustomHandles();
        ctx.Check(knobSpecs.size() == 4, QStringLiteral("方框多边形有四个顶点旋钮"), QString::number(knobSpecs.size()));
        if (knobSpecs.size() == 4) {
            const QPointF knobScene = knobPolygon->mapToScene(knobSpecs.constFirst().position);
            // 压住这个旋钮的图元后加，Z 序在上。
            auto* cover = ShapeFactory::Create(ShapeType::RECTANGLE);
            cover->SetContentSize(QSizeF(120.0, 120.0));
            cover->setPos(knobScene - QPointF(60.0, 60.0));
            viewScene.AddItemsWithUndo({cover}, QStringLiteral("Add rect"));
            viewScene.clearSelection();
            knobPolygon->setSelected(true);
            QApplication::processEvents();
            const QPointF coverBefore = cover->pos();
            const PolygonPathState knobBefore = knobPolygon->PathState();

            ctx.Check(knobPolygon->HandleAtScene(knobScene) ==
                          static_cast<CanvasItem::Handle>(knobSpecs.constFirst().id),
                      QStringLiteral("顶点旋钮在场景坐标处可命中"),
                      QStringLiteral("hit=%1 selected=%2 选中数=%3")
                          .arg(static_cast<int>(knobPolygon->HandleAtScene(knobScene)))
                          .arg(knobPolygon->isSelected() ? 1 : 0)
                          .arg(viewScene.selectedItems().size()));
            const QPoint from = view.mapFromScene(knobScene);
            SendMouseEvent(view.viewport(), QEvent::MouseButtonPress, from, Qt::LeftButton, Qt::LeftButton);
            SendMouseEvent(view.viewport(), QEvent::MouseMove, from + QPoint(16, 16), Qt::NoButton, Qt::LeftButton);
            SendMouseEvent(view.viewport(), QEvent::MouseButtonRelease, from + QPoint(16, 16), Qt::LeftButton,
                           Qt::NoButton);
            QApplication::processEvents();

            const PolygonPathState knobAfter = knobPolygon->PathState();
            ctx.Check(knobAfter.paths != knobBefore.paths, QStringLiteral("压着别的图元时顶点旋钮照样拖动"),
                      QStringLiteral("paths=%1").arg(knobAfter.paths == knobBefore.paths ? 0 : 1));
            ctx.Check(cover->pos() == coverBefore, QStringLiteral("上层的其它图元没有抢走手柄按下"));
            ctx.Check(knobPolygon->isSelected(), QStringLiteral("拖动顶点后多边形保持选中"));

            viewScene.clearSelection();
            for (int guard = 0; guard < 6 && viewScene.CanvasItemCount() > knobCountBefore && viewUndo.canUndo();
                 ++guard) {
                viewUndo.undo();
            }
            view.SetMode(ToolMode::BRUSH);
            QApplication::processEvents();
        } else {
            viewScene.clearSelection();
            for (int guard = 0; guard < 6 && viewScene.CanvasItemCount() > knobCountBefore && viewUndo.canUndo();
                 ++guard) {
                viewUndo.undo();
            }
            view.SetMode(ToolMode::BRUSH);
            QApplication::processEvents();
        }
    }

    {
        // 填充为「无」也把闭合笔画落成多边形：只是不填色，描线照旧。
        view.SetFillStyle(FillStyle::NONE);
        const QVector<QPointF> loop{QPointF(300.0, 300.0), QPointF(460.0, 300.0), QPointF(460.0, 440.0),
                                    QPointF(300.0, 440.0), QPointF(300.0, 300.0)};
        const QPoint loopStart = view.mapFromScene(loop.constFirst());
        SendMouseEvent(view.viewport(), QEvent::MouseButtonPress, loopStart, Qt::LeftButton, Qt::LeftButton);
        for (int i = 1; i < loop.size(); ++i) {
            SendMouseEvent(view.viewport(), QEvent::MouseMove, view.mapFromScene(loop.at(i)), Qt::NoButton,
                           Qt::LeftButton);
        }
        SendMouseEvent(view.viewport(), QEvent::MouseButtonRelease, view.mapFromScene(loop.constLast()), Qt::LeftButton,
                       Qt::NoButton);
        QApplication::processEvents();

        auto* noFillPolygon = dynamic_cast<PolygonItem*>(viewScene.CanvasItems().constLast());
        ctx.Check(noFillPolygon != nullptr, QStringLiteral("无填充的闭合笔画也落成多边形"),
                  QString::number(viewScene.CanvasItemCount()));
        if (noFillPolygon) {
            ctx.Check(noFillPolygon->fillStyle() == FillStyle::NONE, QStringLiteral("无填充多边形沿用工具栏填充样式"));
        }
        viewUndo.undo();
        ctx.Check(viewScene.CanvasItemCount() == 1, QStringLiteral("无填充多边形可撤销"),
                  QString::number(viewScene.CanvasItemCount()));
    }

    {
        // 需求 7：画笔模式按 Esc 退出回编辑模式，正在画的笔画被取消不落库。
        view.SetMode(ToolMode::BRUSH);
        const QPoint escStrokeStart = view.mapFromScene(QPointF(200, 200));
        SendMouseEvent(view.viewport(), QEvent::MouseButtonPress, escStrokeStart, Qt::LeftButton, Qt::LeftButton);
        QApplication::processEvents();
        QKeyEvent escWhileStroke(QEvent::KeyPress, Qt::Key_Escape, Qt::NoModifier);
        QApplication::sendEvent(&view, &escWhileStroke);
        QApplication::processEvents();
        ctx.Check(view.mode() == ToolMode::EDIT, QStringLiteral("画笔模式按 Esc 退出到编辑模式"),
                  QStringLiteral("mode=%1").arg(static_cast<int>(view.mode())));
        ctx.Check(viewScene.CanvasItemCount() == 1, QStringLiteral("Esc 取消进行中的笔画不落库"),
                  QString::number(viewScene.CanvasItemCount()));

        // 空闲画笔模式按 Esc 同样退出。
        view.SetMode(ToolMode::BRUSH);
        QKeyEvent escIdle(QEvent::KeyPress, Qt::Key_Escape, Qt::NoModifier);
        QApplication::sendEvent(&view, &escIdle);
        QApplication::processEvents();
        ctx.Check(view.mode() == ToolMode::EDIT, QStringLiteral("空闲画笔模式按 Esc 也退出到编辑模式"));
    }

    {
        // 画笔收尾自动平滑：轻微手抖的直线收敛成两点，曲线保留形状但点集被简化。
        CurveItem jitterLine;
        jitterLine.BeginStroke(QPointF(100, 100), QColor(QStringLiteral("#111827")), 4.0);
        for (int i = 0; i < 40; ++i) {
            const qreal x = 100.0 + i * 5.0;
            const qreal y = 100.0 + (i % 2 == 0 ? 1.5 : -1.5);
            jitterLine.AppendScenePoint(QPointF(x, y));
        }
        jitterLine.EndStroke(4.0);
        ctx.Check(jitterLine.StrokePoints().size() == 2, QStringLiteral("自动平滑将手绘直线收敛为两点"),
                  QString::number(jitterLine.StrokePoints().size()));

        CurveItem rawLine;
        rawLine.BeginStroke(QPointF(100, 100), QColor(QStringLiteral("#111827")), 4.0);
        for (int i = 0; i < 40; ++i) {
            const qreal x = 100.0 + i * 5.0;
            const qreal y = 100.0 + (i % 2 == 0 ? 1.5 : -1.5);
            rawLine.AppendScenePoint(QPointF(x, y));
        }
        rawLine.EndStroke(0.0);
        ctx.Check(rawLine.StrokePoints().size() == 41, QStringLiteral("平滑参数为 0 时关闭自动平滑"),
                  QString::number(rawLine.StrokePoints().size()));

        CurveItem rawCurve;
        rawCurve.BeginStroke(QPointF(100, 200), QColor(QStringLiteral("#111827")), 4.0);
        CurveItem smoothCurve;
        smoothCurve.BeginStroke(QPointF(100, 200), QColor(QStringLiteral("#111827")), 4.0);
        for (int i = 0; i < 60; ++i) {
            const qreal x = 100.0 + i * 4.0;
            const qreal y = 200.0 + 24.0 * qSin(i * 0.35) + (i % 2 == 0 ? 1.2 : -1.2);
            rawCurve.AppendScenePoint(QPointF(x, y));
            smoothCurve.AppendScenePoint(QPointF(x, y));
        }
        rawCurve.EndStroke(0.0);
        smoothCurve.EndStroke(4.0);
        ctx.Check(smoothCurve.StrokePoints().size() >= 3 &&
                      (smoothCurve.StrokePoints().size() != rawCurve.StrokePoints().size() ||
                       smoothCurve.StrokePoints() != rawCurve.StrokePoints()),
                  QStringLiteral("自动平滑保留曲线并简化采样点"),
                  QStringLiteral("raw=%1 smooth=%2")
                      .arg(rawCurve.StrokePoints().size())
                      .arg(smoothCurve.StrokePoints().size()));

        CanvasScene manualScene;
        manualScene.ApplyCanvasSize(QSizeF(800, 600));
        manualScene.SetShowGrid(false);
        manualScene.SetMode(ToolMode::EDIT);
        QUndoStack manualUndo;
        manualScene.SetUndoStack(&manualUndo);
        auto* manualStroke = new CurveItem();
        manualStroke->SetLayerId(manualScene.ActiveLayerId());
        manualStroke->BeginStroke(QPointF(120, 240), QColor(QStringLiteral("#111827")), 4.0);
        for (int i = 0; i < 50; ++i) {
            const qreal x = 120.0 + i * 4.0;
            const qreal y = 240.0 + 18.0 * qSin(i * 0.4);
            manualStroke->AppendScenePoint(QPointF(x, y));
        }
        manualStroke->EndStroke(0.0);
        manualScene.AttachItem(manualStroke);
        manualStroke->setSelected(true);
        const QVector<QPointF> beforeSmooth = manualStroke->StrokePoints();
        const int manuallySmoothed = manualScene.SmoothSelectedStrokes(4.0);
        const QVector<QPointF> afterSmooth = manualStroke->StrokePoints();
        ctx.Check(manuallySmoothed == 1 && manualUndo.count() == 1, QStringLiteral("选中曲线可手动平滑并进入撤销栈"),
                  QStringLiteral("changed=%1 undo=%2").arg(manuallySmoothed).arg(manualUndo.count()));
        manualUndo.undo();
        ctx.Check(manualStroke->StrokePoints() == beforeSmooth, QStringLiteral("撤销手动平滑恢复曲线采样点"));
        manualUndo.redo();
        ctx.Check(manualStroke->StrokePoints() == afterSmooth, QStringLiteral("重做手动平滑恢复平滑结果"));
    }

    const QPointF viewPosBefore = drawnStroke ? drawnStroke->pos() : QPointF();
    const QSizeF viewSizeBefore = drawnStroke ? drawnStroke->ContentSize() : QSizeF();

    view.SetMode(ToolMode::VIEW);
    QApplication::processEvents();
    const QRectF visibleScene = view.mapToScene(view.viewport()->rect()).boundingRect();
    ctx.Check(visibleScene.contains(viewScene.ContentRect()), QStringLiteral("查看模式自动包含全部图元"),
              QStringLiteral("visible=%1,%2 %3x%4 content=%5,%6 %7x%8")
                  .arg(visibleScene.x())
                  .arg(visibleScene.y())
                  .arg(visibleScene.width())
                  .arg(visibleScene.height())
                  .arg(viewScene.ContentRect().x())
                  .arg(viewScene.ContentRect().y())
                  .arg(viewScene.ContentRect().width())
                  .arg(viewScene.ContentRect().height()));

    const QPointF centerBefore = view.mapToScene(view.viewport()->rect().center());
    const QPoint panStart = view.viewport()->rect().center();
    const QPointF panAnchor = view.mapToScene(panStart);
    SendMouseEvent(view.viewport(), QEvent::MouseButtonPress, panStart, Qt::LeftButton, Qt::LeftButton);

    // 连续小幅拖动：按下点在场景里的位置必须始终留在鼠标下方。若平移用“按下时的
    // 场景锚点”去和随视图移动后的 mapToScene 相减，位移会被反复累加，画面抖动。
    qreal maxPanDrift = 0.0;
    for (int step = 1; step <= 6; ++step) {
        const QPoint cursor = panStart + QPoint(step * 10, step * 6);
        SendMouseEvent(view.viewport(), QEvent::MouseMove, cursor, Qt::NoButton, Qt::LeftButton);
        QApplication::processEvents();
        maxPanDrift = qMax(maxPanDrift, QLineF(view.mapToScene(cursor), panAnchor).length());
    }
    ctx.Check(maxPanDrift < 3.0, QStringLiteral("拖拽平移时图元紧跟鼠标，不会来回抖动"),
              QStringLiteral("maxDrift=%1").arg(maxPanDrift));

    // 拖回起点：视图应回到原位，不残留位移。
    SendMouseEvent(view.viewport(), QEvent::MouseMove, panStart, Qt::NoButton, Qt::LeftButton);
    QApplication::processEvents();
    ctx.Check(QLineF(view.mapToScene(view.viewport()->rect().center()), centerBefore).length() < 3.0,
              QStringLiteral("来回拖拽后视图回到原位，不累积漂移"));

    SendMouseEvent(view.viewport(), QEvent::MouseMove, panStart + QPoint(60, 40), Qt::NoButton, Qt::LeftButton);
    SendMouseEvent(view.viewport(), QEvent::MouseButtonRelease, panStart + QPoint(60, 40), Qt::LeftButton,
                   Qt::NoButton);
    const QPointF centerAfter = view.mapToScene(view.viewport()->rect().center());
    ctx.Check(QLineF(centerBefore, centerAfter).length() > 1.0, QStringLiteral("查看模式拖拽平移整体视图"));
    if (drawnStroke) {
        ctx.Check(drawnStroke->pos() == viewPosBefore && drawnStroke->ContentSize() == viewSizeBefore,
                  QStringLiteral("查看模式平移不修改图元坐标"));
    }

    const qreal zoomBefore = view.Zoom();
    QWheelEvent wheel(QPointF(view.viewport()->rect().center()),
                      QPointF(view.viewport()->mapToGlobal(view.viewport()->rect().center())), QPoint(), QPoint(0, 120),
                      Qt::NoButton, Qt::NoModifier, Qt::ScrollUpdate, false);
    QApplication::sendEvent(view.viewport(), &wheel);
    ctx.Check(view.Zoom() > zoomBefore, QStringLiteral("滚轮缩放整体视图"),
              QStringLiteral("before=%1 after=%2").arg(zoomBefore).arg(view.Zoom()));
    if (drawnStroke) {
        ctx.Check(drawnStroke->pos() == viewPosBefore && drawnStroke->ContentSize() == viewSizeBefore,
                  QStringLiteral("查看模式缩放不修改图元坐标"));
    }

    view.SetMode(ToolMode::EDIT);
    view.FitAll();
    QApplication::processEvents();

    const QPointF midScene(500.0, 400.0);
    const QPoint midStroke = view.mapFromScene(midScene);
    SendMouseEvent(view.viewport(), QEvent::MouseButtonPress, midStroke, Qt::LeftButton, Qt::LeftButton);
    SendMouseEvent(view.viewport(), QEvent::MouseMove, midStroke + QPoint(55, 35), Qt::NoButton, Qt::LeftButton);
    SendMouseEvent(view.viewport(), QEvent::MouseButtonRelease, midStroke + QPoint(55, 35), Qt::LeftButton,
                   Qt::NoButton);
    QApplication::processEvents();
    ctx.Check(drawnStroke && drawnStroke->isSelected(), QStringLiteral("编辑模式点选图元"));
    if (drawnStroke) {
        ctx.Check(drawnStroke->pos() != viewPosBefore, QStringLiteral("编辑模式拖动移动图元"),
                  GeometryText(drawnStroke->pos(), drawnStroke->ContentSize()));
        viewUndo.undo();
        ctx.Check(drawnStroke->pos() == viewPosBefore, QStringLiteral("撤销拖动移动图元"));
        viewUndo.redo();
        ctx.Check(drawnStroke->pos() != viewPosBefore, QStringLiteral("重做拖动移动图元"));
    }

    {
        // Ctrl 在编辑模式下只负责加选/减选，不再用来拖动平移整体视图。
        const QPointF ctrlDragItemBefore = drawnStroke ? drawnStroke->pos() : QPointF();
        const QPoint ctrlDragStart =
            view.mapFromScene(drawnStroke ? drawnStroke->SceneContentRect().center() : QPointF(500.0, 400.0));
        SendMouseEvent(view.viewport(), QEvent::MouseButtonPress, ctrlDragStart, Qt::LeftButton, Qt::LeftButton,
                       Qt::ControlModifier);
        SendMouseEvent(view.viewport(), QEvent::MouseMove, ctrlDragStart + QPoint(70, 45), Qt::NoButton, Qt::LeftButton,
                       Qt::ControlModifier);
        SendMouseEvent(view.viewport(), QEvent::MouseButtonRelease, ctrlDragStart + QPoint(70, 45), Qt::LeftButton,
                       Qt::NoButton, Qt::ControlModifier);
        QApplication::processEvents();
        ctx.Check(drawnStroke && drawnStroke->pos() == ctrlDragItemBefore,
                  QStringLiteral("编辑模式 Ctrl 拖动不移动图元"));
    }

    if (drawnStroke) {
        // Ctrl 只是点击（没有拖动）时仍按点选处理，保留原有的“Ctrl 点击切换选中”。
        const bool ctrlClickSelectedBefore = drawnStroke->isSelected();
        const QPoint ctrlClickPoint = view.mapFromScene(drawnStroke->SceneContentRect().center());
        SendMouseEvent(view.viewport(), QEvent::MouseButtonPress, ctrlClickPoint, Qt::LeftButton, Qt::LeftButton,
                       Qt::ControlModifier);
        SendMouseEvent(view.viewport(), QEvent::MouseButtonRelease, ctrlClickPoint, Qt::LeftButton, Qt::NoButton,
                       Qt::ControlModifier);
        QApplication::processEvents();
        ctx.Check(drawnStroke->isSelected() != ctrlClickSelectedBefore,
                  QStringLiteral("编辑模式 Ctrl 点击切换图元选中"));

        // Ctrl + 滚轮缩放整体视图，且尺寸不随缩放改变。
        const qreal ctrlWheelZoomBefore = view.Zoom();
        const QSizeF ctrlWheelSizeBefore = drawnStroke->ContentSize();
        const QPoint wheelCenter = view.viewport()->rect().center();
        QWheelEvent ctrlWheel(QPointF(wheelCenter), QPointF(view.viewport()->mapToGlobal(wheelCenter)), QPoint(),
                              QPoint(0, 120), Qt::NoButton, Qt::ControlModifier, Qt::ScrollUpdate, false);
        QApplication::sendEvent(view.viewport(), &ctrlWheel);
        QApplication::processEvents();
        ctx.Check(view.Zoom() > ctrlWheelZoomBefore, QStringLiteral("编辑模式 Ctrl 滚轮缩放整体视图"),
                  QStringLiteral("before=%1 after=%2").arg(ctrlWheelZoomBefore).arg(view.Zoom()));
        ctx.Check(drawnStroke->ContentSize() == ctrlWheelSizeBefore,
                  QStringLiteral("编辑模式 Ctrl 滚轮缩放不修改图元尺寸"));
    }

    if (drawnStroke && drawnStroke->StrokePoints().size() >= 3) {
        // 曲线不再有外接框：选中后拖中间拐点调整形状，撤销 / 重做回到拖前几何。
        viewScene.clearSelection();
        drawnStroke->setSelected(true);
        QApplication::processEvents();
        const int curveKnotCount = drawnStroke->StrokePoints().size();
        const QPointF knotBefore = drawnStroke->mapToScene(drawnStroke->StrokePoints().at(1));
        const QPoint handleScreen = view.mapFromScene(knotBefore);
        SendMouseEvent(view.viewport(), QEvent::MouseButtonPress, handleScreen, Qt::LeftButton, Qt::LeftButton);
        SendMouseEvent(view.viewport(), QEvent::MouseMove, handleScreen + QPoint(45, 35), Qt::NoButton, Qt::LeftButton);
        SendMouseEvent(view.viewport(), QEvent::MouseButtonRelease, handleScreen + QPoint(45, 35), Qt::LeftButton,
                       Qt::NoButton);
        QApplication::processEvents();
        const QPointF knotAfter = drawnStroke->mapToScene(drawnStroke->StrokePoints().at(1));
        ctx.Check(QLineF(knotBefore, knotAfter).length() > 1.0 && drawnStroke->StrokePoints().size() == curveKnotCount,
                  QStringLiteral("编辑模式拖动曲线拐点调整形状"),
                  QStringLiteral("before=(%1,%2) after=(%3,%4)")
                      .arg(knotBefore.x())
                      .arg(knotBefore.y())
                      .arg(knotAfter.x())
                      .arg(knotAfter.y()));
        viewUndo.undo();
        ctx.Check(QLineF(drawnStroke->mapToScene(drawnStroke->StrokePoints().at(1)), knotBefore).length() < 1.0,
                  QStringLiteral("撤销曲线拐点拖动"));
        viewUndo.redo();
        ctx.Check(QLineF(drawnStroke->mapToScene(drawnStroke->StrokePoints().at(1)), knotBefore).length() > 1.0,
                  QStringLiteral("重做曲线拐点拖动"));

        auto* secondStroke = new CurveItem();
        secondStroke->BeginStroke(QPointF(900, 160), QColor(QStringLiteral("#0F766E")), 5.0);
        secondStroke->AppendScenePoint(QPointF(1000, 220));
        secondStroke->AppendScenePoint(QPointF(1100, 170));
        secondStroke->EndStroke();
        viewScene.AddItemsWithUndo({secondStroke}, QStringLiteral("添加曲线"));
        view.FitAll();
        QApplication::processEvents();
        viewScene.SelectAllItems();
        ctx.Check(viewScene.selectedItems().size() == 2, QStringLiteral("编辑模式多选图元"));

        const QPointF firstBefore = drawnStroke->pos();
        const QPointF secondBefore = secondStroke->pos();
        const QPoint multiDragStart = view.mapFromScene(QPointF(900, 160));
        SendMouseEvent(view.viewport(), QEvent::MouseButtonPress, multiDragStart, Qt::LeftButton, Qt::LeftButton);
        SendMouseEvent(view.viewport(), QEvent::MouseMove, multiDragStart + QPoint(45, 30), Qt::NoButton,
                       Qt::LeftButton);
        SendMouseEvent(view.viewport(), QEvent::MouseButtonRelease, multiDragStart + QPoint(45, 30), Qt::LeftButton,
                       Qt::NoButton);
        QApplication::processEvents();
        const QPointF firstDelta = drawnStroke->pos() - firstBefore;
        const QPointF secondDelta = secondStroke->pos() - secondBefore;
        ctx.Check(QLineF(firstDelta, QPointF()).length() > 1.0, QStringLiteral("多选拖动移动图元"));
        ctx.Check(QLineF(firstDelta, secondDelta).length() < 0.01, QStringLiteral("多选图元位移一致"));
        viewUndo.undo();
        ctx.Check(drawnStroke->pos() == firstBefore && secondStroke->pos() == secondBefore,
                  QStringLiteral("撤销多选移动"));
        viewUndo.redo();
        ctx.Check(drawnStroke->pos() != firstBefore && secondStroke->pos() != secondBefore,
                  QStringLiteral("重做多选移动"));
    }

    QFont doubleClickFont(QStringLiteral("Microsoft YaHei UI"));
    doubleClickFont.setPointSize(28);
    auto* doubleClickText = new TextItem();
    doubleClickText->SetTextFormat(QStringLiteral("双击编辑"), doubleClickFont, QColor(QStringLiteral("#7C3AED")));
    doubleClickText->setPos(QPointF(180, 620));
    viewScene.AddItemsWithUndo({doubleClickText}, QStringLiteral("添加文字"));
    view.FitAll();
    QApplication::processEvents();
    const QPoint doubleClickPoint = view.mapFromScene(doubleClickText->SceneContentRect().center());
    QMouseEvent doubleClickEvent(QEvent::MouseButtonDblClick, QPointF(doubleClickPoint),
                                 QPointF(view.viewport()->mapToGlobal(doubleClickPoint)), Qt::LeftButton,
                                 Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(view.viewport(), &doubleClickEvent);
    QApplication::processEvents();
    ctx.Check(QApplication::activeModalWidget() == nullptr, QStringLiteral("双击文字不弹窗"));
    ctx.Check(doubleClickText->isSelected() && viewScene.selectedItems().size() == 1,
              QStringLiteral("双击文字只单选该图元"));

    // 输入过程实时写回图元；提交后一次撤销回到打开编辑前的正文。
    if (QTextEdit* inlineEditor = view.viewport()->findChild<QTextEdit*>(QStringLiteral("CanvasTextEditor"))) {
        inlineEditor->setPlainText(QStringLiteral("实时预览文字"));
        QApplication::processEvents();
        ctx.Check(doubleClickText->TextContent() == QStringLiteral("实时预览文字"),
                  QStringLiteral("文字编辑实时写回图元"), doubleClickText->TextContent());
        view.EndTextEdit();
        QApplication::processEvents();
        viewUndo.undo();
        QApplication::processEvents();
        ctx.Check(doubleClickText->TextContent() == QStringLiteral("双击编辑"),
                  QStringLiteral("文字编辑提交后可一次撤销回原文"), doubleClickText->TextContent());
    }

    // Excalidraw 口径：双击图形直接进入容器文字编辑，没有容器文字就新建一段并绑定。
    {
        auto* containerShape = ShapeFactory::Create(ShapeType::RECTANGLE);
        containerShape->SetContentSize(QSizeF(160.0, 100.0));
        containerShape->setPos(QPointF(420.0, 600.0));
        viewScene.AddItemsWithUndo({containerShape}, QStringLiteral("添加容器图形"));
        view.FitAll();
        QApplication::processEvents();
        const QPoint shapePoint = view.mapFromScene(containerShape->SceneContentRect().center());
        QMouseEvent shapeDoubleClick(QEvent::MouseButtonDblClick, QPointF(shapePoint),
                                     QPointF(view.viewport()->mapToGlobal(shapePoint)), Qt::LeftButton, Qt::LeftButton,
                                     Qt::NoModifier);
        QApplication::sendEvent(view.viewport(), &shapeDoubleClick);
        QApplication::processEvents();
        TextItem* boundText = nullptr;
        for (CanvasItem* item : viewScene.CanvasItems()) {
            TextItem* candidate = dynamic_cast<TextItem*>(item);
            if (candidate && candidate->ContainerUid() == containerShape->Uid()) {
                boundText = candidate;
                break;
            }
        }
        ctx.Check(boundText != nullptr && view.IsTextEditing(), QStringLiteral("双击图形新建并编辑容器文字"),
                  QStringLiteral("bound=%1 editing=%2")
                      .arg(boundText ? QStringLiteral("yes") : QStringLiteral("no"))
                      .arg(view.IsTextEditing() ? QStringLiteral("yes") : QStringLiteral("no")));
    }

    // 查看模式下双击同样只变换选择，不弹任何窗。
    view.SetMode(ToolMode::VIEW);
    view.FitAll();
    QApplication::processEvents();
    const QPoint viewDoubleClickPoint = view.mapFromScene(doubleClickText->SceneContentRect().center());
    QMouseEvent viewDoubleClickEvent(QEvent::MouseButtonDblClick, QPointF(viewDoubleClickPoint),
                                     QPointF(view.viewport()->mapToGlobal(viewDoubleClickPoint)), Qt::LeftButton,
                                     Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(view.viewport(), &viewDoubleClickEvent);
    QApplication::processEvents();
    ctx.Check(QApplication::activeModalWidget() == nullptr, QStringLiteral("查看模式双击不打开任何对话框"));
    view.SetMode(ToolMode::EDIT);

    ctx.doubleClickText = doubleClickText;
}
