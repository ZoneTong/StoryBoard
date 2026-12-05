#include "canvas/CanvasView.h"
#include "ops/FormulaItemBuilder.h"
#include "ops/FormulaPlot.h"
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
    FunctionPlotDialog dialog(this);
    if (dialog.exec() != QDialog::Accepted) {
        return;
    }
    InsertFunctionPlot(dialog.FormulaText(), dialog.ScaleFactor());
}

// 落图元本体：文本与倍率已经拿到，不再碰对话框，自检可以直接驱动到成组与撤销。
void MainWindow::InsertFunctionPlot(const QString& formulaText, qreal scaleFactor)
{
    if (!m_scene->IsActiveLayerWritable()) {
        statusBar()->showMessage(tr("The current layer is locked or hidden; unlock it before inserting."), 5000);
        return;
    }
    const FunctionPlot::Result result = FunctionPlot::Sample(formulaText);
    if (!result.ok) {
        statusBar()->showMessage(tr("The function could not be sampled."), 5000);
        return;
    }

    // 样式口径：描线、填充各自为空即不画；两色皆空时描线退回深灰。
    FormulaItems::Style style;
    style.stroke = m_brushColor.alpha() < 8 ? QColor() : m_brushColor;
    style.fill = m_fillStyle == FillStyle::NONE ? QColor() : m_fillColor;
    if (!style.stroke.isValid() && !style.fill.isValid()) {
        style.stroke = QColor(QStringLiteral("#1E293B"));
    }
    style.fillStyle = m_fillStyle;
    style.strokeWidth = qMax<qreal>(0.5, m_brushWidth);

    // 预览与落图元共用一个基准：整条曲线宽 2 格（128px），再乘对话框里的缩放倍率。
    FormulaItems::Placement placement;
    placement.scale = FormulaItems::BaseScale(result) * scaleFactor;
    const QPointF center = m_view->mapToScene(m_view->viewport()->rect().center());
    placement.origin = center - result.bounds.center() * placement.scale;

    const QList<CanvasItem*> items = FormulaItems::Build(result, placement, style);
    if (items.isEmpty()) {
        statusBar()->showMessage(tr("Nothing to insert: the function produced no visible geometry."), 5000);
        return;
    }

    // 来源标注：每次生成都覆盖写入，用户之后改这段文字不会被再翻译一次。
    QString remark = tr("Inserted: function (%1 chains) | %2").arg(result.chains.size()).arg(result.canonical);
    if (result.scaled && result.scale > 0.0) {
        // 振幅超限被等比压过：注明压缩比，免得用户以为公式算错了。
        remark += tr(" (scaled 1:%1)").arg(qRound(1.0 / result.scale));
    }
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
