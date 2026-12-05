#include "canvas/CanvasView.h"
#include "items/lines/ArcItem.h"
#include "items/lines/CurveItem.h"
#include "items/lines/StraightLineItem.h"
#include "items/polygon/PolygonItem.h"
#include "items/shapes/ShapeAbstractItem.h"
#include "items/shapes/ShapeFactory.h"
#include "ops/FormulaPlot.h"
#include "ops/FormulaRegions.h"
#include "ops/FormulaShapeClassifier.h"
#include "scene/CanvasScene.h"
#include "ui/dialogs/FunctionPlotDialog.h"
#include "ui/mainwindow/MainWindow.h"

#include <QColor>
#include <QList>
#include <QPainterPath>
#include <QStatusBar>
#include <QUndoStack>

// 函数生成图元：每段采样链一段线，闭合链再加一个无描线的填充面，多件自动成组。
void MainWindow::InsertFunctionPlot()
{
    if (!m_scene->IsActiveLayerWritable()) {
        statusBar()->showMessage(tr("The current layer is locked or hidden; unlock it before inserting."), 5000);
        return;
    }

    FunctionPlotDialog dialog(this);
    if (dialog.exec() != QDialog::Accepted) {
        return;
    }
    const FunctionPlot::Result result = FunctionPlot::Sample(dialog.FormulaText());
    if (!result.ok) {
        statusBar()->showMessage(tr("The function could not be sampled."), 5000);
        return;
    }

    // 样式口径：描线、填充各自为空即不画；两色皆空时描线退回深灰。
    QColor stroke = m_brushColor.alpha() < 8 ? QColor() : m_brushColor;
    const QColor fill = m_fillStyle == FillStyle::NONE ? QColor() : m_fillColor;
    if (!stroke.isValid() && !fill.isValid()) {
        stroke = QColor(QStringLiteral("#1E293B"));
    }
    const qreal strokeWidth = qMax<qreal>(0.5, m_brushWidth);

    // 预览与落图元共用一个基准：整条曲线宽 2 格（128px），再乘对话框里的缩放倍率。
    const qreal span = result.bounds.width() > 1.0 ? result.bounds.width() : result.bounds.height();
    const qreal baseScale = span > 1.0 ? 128.0 / span : 1.0;
    const qreal scale = baseScale * dialog.ScaleFactor();
    const QPointF center = m_view->mapToScene(m_view->viewport()->rect().center());
    const QPointF origin = center - result.bounds.center() * scale;

    QList<CanvasItem*> items;
    for (const FunctionPlot::Chain& chain : result.chains) {
        QVector<QPointF> points;
        QPainterPath path;
        points.reserve(chain.points.size());
        for (int i = 0; i < chain.points.size(); ++i) {
            const QPointF point = origin + chain.points.at(i) * scale;
            points.append(point);
            if (i == 0) {
                path.moveTo(point);
            } else {
                path.lineTo(point);
            }
        }

        if (points.size() < 2) {
            continue;
        }

        // 闭合先认面族：命中就整条换成图形（自带描线与填充），不再叠同形曲线。
        if (chain.closed) {
            const FunctionPlot::ShapeGuess face = FunctionPlot::ClassifyFace(points);
            ShapeType shapeType = ShapeType::POLYGON;
            switch (face.kind) {
            case FunctionPlot::ShapeKind::ELLIPSE:
                shapeType = ShapeType::ELLIPSE;
                break;
            case FunctionPlot::ShapeKind::RECTANGLE:
                shapeType = ShapeType::RECTANGLE;
                break;
            case FunctionPlot::ShapeKind::TRIANGLE:
                shapeType = ShapeType::TRIANGLE;
                break;
            case FunctionPlot::ShapeKind::PARALLELOGRAM:
                shapeType = ShapeType::PARALLELOGRAM;
                break;
            case FunctionPlot::ShapeKind::DIAMOND:
                shapeType = ShapeType::DIAMOND;
                break;
            case FunctionPlot::ShapeKind::HEXAGON:
                shapeType = ShapeType::HEXAGON;
                break;
            default:
                break;
            }
            if (shapeType != ShapeType::POLYGON) {
                auto* shape = static_cast<ShapeAbstractItem*>(ShapeFactory::Create(shapeType));
                shape->SetStyle(stroke.isValid() ? stroke : QColor(Qt::transparent),
                                fill.isValid() ? fill : QColor(Qt::transparent), strokeWidth);
                shape->SetPropertyValue(ItemProperty::POSITION, origin + face.box.topLeft() * scale);
                shape->SetPropertyValue(ItemProperty::SIZE, face.box.size() * scale);
                if (!qFuzzyIsNull(face.rotation)) {
                    shape->SetPropertyValue(ItemProperty::ROTATION, face.rotation);
                }
                items.append(shape);
                continue;
            }
        }

        // 开口链认直线与圆弧；认不出就落曲线。
        if (!chain.closed) {
            const FunctionPlot::ShapeGuess line = FunctionPlot::ClassifyLine(points);
            if (line.kind == FunctionPlot::ShapeKind::LINE && stroke.isValid()) {
                auto* straight = new StraightLineItem();
                straight->SetEndpoints(origin + line.start * scale, origin + line.end * scale, stroke, strokeWidth);
                items.append(straight);
                continue;
            }
            if (line.kind == FunctionPlot::ShapeKind::ARC && stroke.isValid()) {
                auto* arc = new ArcItem();
                arc->SetArcGeometry(origin + line.box.topLeft() * scale, line.box.size() * scale, line.startAngle,
                                    line.sweep, stroke, strokeWidth);
                items.append(arc);
                continue;
            }
        }

        if (stroke.isValid()) {
            auto* curve = new CurveItem();
            curve->SetStrokePoints(points, stroke, strokeWidth, 0.0, true);
            items.append(curve);
        }

        // 闭合才补填充面，且自交换出的每一块各落一个图元；面不带描线，避免和曲线叠出双描边。
        // 曲线本身保留：函数路径不替换采样线，只在需要的地方补面。
        if (fill.isValid() && chain.closed) {
            for (const QPainterPath& region : FormulaRegions::FromRing(points)) {
                PolygonItem::Layer layer;
                layer.path = region;
                layer.fill = fill;
                layer.stroke = QColor(Qt::transparent);
                layer.strokeWidth = 0.5;
                layer.filled = true;
                layer.role = PolygonItem::LayerRole::FILLED_AREA;
                items.append(new PolygonItem({layer}, m_fillStyle, Qt::SolidLine));
            }
        }
    }

    if (items.isEmpty()) {
        statusBar()->showMessage(tr("Nothing to insert: the function produced no visible geometry."), 5000);
        return;
    }

    // 来源标注：每次生成都覆盖写入，用户之后改这段文字不会被再翻译一次。
    const QString remark = tr("Inserted: function (%1 chains) | %2").arg(result.chains.size()).arg(result.canonical);
    for (CanvasItem* item : std::as_const(items)) {
        item->SetRemark(remark);
    }

    const QString insertText = tr("Insert function");
    QUndoStack* undoStack = m_scene->UndoStack();
    const bool groupable = items.size() >= 2;
    if (groupable && undoStack) {
        undoStack->beginMacro(insertText);
    }
    m_scene->AddItemsWithUndo(items, insertText);
    for (CanvasItem* item : std::as_const(items)) {
        item->setSelected(true);
    }
    if (groupable) {
        GroupFailureReason reason = GroupFailureReason::NONE;
        m_scene->AssignNewGroupWithUndo(items, &reason, tr("Function: %1").arg(result.canonical.left(20)), insertText);
    }
    if (groupable && undoStack) {
        undoStack->endMacro();
    }
}
