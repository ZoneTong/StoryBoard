#include "canvas/controllers/CanvasStrokeController.h"

#include "app/LifecycleLog.h"
#include "app/LogLevel.h"
#include "app/LogService.h"
#include "canvas/CanvasView.h"
#include "canvas/controllers/ClosedStrokeConversion.h"
#include "items/CanvasItem.h"
#include "items/lines/CurveItem.h"
#include "items/lines/StraightLineItem.h"
#include "items/polygon/PolygonItem.h"
#include "items/shapes/ShapeAbstractItem.h"
#include "scene/CanvasScene.h"

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QJsonObject>
#include <QLineF>
#include <QVector>
#include <QtMath>

namespace {
QString TrView(const char* text)
{
    return QCoreApplication::translate("CanvasView", text);
}

// 需求 8：笔画拟合出的节点几乎共线时视作直线。阈值放宽到约笔画宽度的一半，
// 手绘轻微抖动的直线不会被误判成曲线；折返笔画（来回描）按曲线保留。
bool StrokeLooksLinear(const LineAbstractItem* stroke)
{
    const QVector<QPointF> knots = stroke->StrokePoints();
    if (knots.size() < 2) {
        return false;
    }
    const QLineF axis(knots.first(), knots.last());
    const qreal length = axis.length();
    if (length < 2.0) {
        return false;
    }
    const qreal tolerance = qMax(1.5, stroke->StrokeWidth() * 0.5);
    qreal drawn = 0.0;
    for (const QPointF& knot : knots) {
        if (axis.dx() == 0.0 && axis.dy() == 0.0) {
            return false;
        }
        // 点到首尾连线的距离：叉积除以底边长。
        const qreal cross = axis.dx() * (knot.y() - knots.first().y()) - axis.dy() * (knot.x() - knots.first().x());
        if (qAbs(cross) / length > tolerance) {
            return false;
        }
    }
    for (int i = 1; i < knots.size(); ++i) {
        drawn += QLineF(knots.at(i - 1), knots.at(i)).length();
    }
    // 累计弧长明显超过首尾距（≥1.15 倍）说明笔画有折返或绕行，不算直线。
    return drawn <= length * 1.15;
}
} // namespace

CanvasStrokeController::CanvasStrokeController(CanvasView* view, CanvasScene* scene) : m_view(view), m_scene(scene) {}

void CanvasStrokeController::SetBrushColor(const QColor& color)
{
    if (color.isValid()) {
        m_brushColor = color;
    }
}

void CanvasStrokeController::SetBrushWidth(qreal width)
{
    m_brushWidth = qBound<qreal>(0.5, width, 64.0);
}

void CanvasStrokeController::SetStrokeSmoothing(qreal tolerance)
{
    m_strokeSmoothing = qBound<qreal>(0.0, tolerance, 20.0);
}

bool CanvasStrokeController::BeginStroke(const QPoint& viewportPos)
{
    if (!m_scene->IsActiveLayerWritable()) {
        emit m_view->statusMessage(
            TrView("The current layer is locked or hidden; drawing is unavailable. Unlock or switch "
                   "layers in the layer panel first."));
        return false;
    }

    auto* stroke = new CurveItem();
    // Keep the in-progress stroke on top while drawing. The final layer
    // and height are assigned when the stroke is committed.
    stroke->setZValue(1.0e12);
    stroke->BeginStroke(m_view->mapToScene(viewportPos), m_brushColor, m_brushWidth);
    m_scene->addItem(stroke);
    m_activeStroke = stroke;
    m_startTargetUid.clear();
    m_lastViewportPos = viewportPos;
    // 起笔落在图形上或紧贴图形边缘：记下目标 uid，收笔成直线时把这一端绑上去。
    if (CanvasItem* target = m_scene->BindableShapeAt(m_view->mapToScene(viewportPos), 12.0)) {
        m_startTargetUid = target->Uid();
        m_scene->SetBindingHighlight(target);
    } else {
        m_scene->SetBindingHighlight(nullptr);
    }
    m_scene->clearSelection();
    return true;
}

void CanvasStrokeController::AppendPoint(const QPoint& viewportPos)
{
    if (!m_activeStroke) {
        return;
    }
    m_activeStroke->AppendScenePoint(m_view->mapToScene(viewportPos));
    m_lastViewportPos = viewportPos;
    m_scene->SetBindingHighlight(m_scene->BindableShapeAt(m_view->mapToScene(viewportPos), 12.0));
    m_view->viewport()->update();
}

void CanvasStrokeController::FinishStroke()
{
    if (!m_activeStroke) {
        return;
    }

    m_scene->SetBindingHighlight(nullptr);
    CurveItem* stroke = m_activeStroke;
    m_activeStroke = nullptr;
    stroke->EndStroke(m_strokeSmoothing);

    if (stroke->IsEmpty()) {
        m_scene->removeItem(stroke);
        delete stroke;
        m_view->RefreshCursor();
        return;
    }

    // 闭合笔画的面积转换：落成多边形后原笔画与其余连通块都不保留。
    if (TryConvertClosedStroke(stroke)) {
        return;
    }

    // 起笔 / 收笔各自落在图形内或贴边 12px 内时建立绑定；起止落在同一个图形里不当连接。
    CanvasItem* startTarget = m_scene->ItemByUid(m_startTargetUid);
    CanvasItem* endTarget = m_scene->BindableShapeAt(m_view->mapToScene(m_lastViewportPos), 12.0);
    if (startTarget == endTarget) {
        endTarget = nullptr;
    }
    m_startTargetUid.clear();
    auto bindingFor = [](const CanvasItem* target, const QPointF& attached) {
        QJsonObject binding;
        binding.insert(QStringLiteral("elementId"), target->Uid());
        binding.insert(QStringLiteral("focus"), CanvasScene::OutlineFocusForPoint(target, attached));
        binding.insert(QStringLiteral("gap"), 4.0);
        return binding;
    };
    // 把两端吸附到目标真实轮廓并写入绑定；每端按自己的落点找最近的轮廓点，
    // 矩形四角、椭圆弧和多边形边都能吸，两端都不靠图形时不动。
    auto attachEnds = [&](LineAbstractItem* line, QPointF start, QPointF end) {
        if (startTarget) {
            start = CanvasScene::AttachmentPoint(startTarget, start, 4.0);
            line->MoveEndpoint(true, start);
            line->SetStartBinding(bindingFor(startTarget, start));
        }
        if (endTarget) {
            end = CanvasScene::AttachmentPoint(endTarget, end, 4.0);
            line->MoveEndpoint(false, end);
            line->SetEndBinding(bindingFor(endTarget, end));
        }
    };

    // 需求 8：画笔模式画出的近似直线的笔画直接落成直线类型图元。
    // 需求 20：笔画收尾后节点已被平移到图元局部坐标，必须经 mapToScene
    // 换回场景坐标再落位，否则直线会跑到画布原点附近"消失"。
    if (stroke->StrokeSource() == CurveSource::HAND_DRAWN && StrokeLooksLinear(stroke)) {
        const QVector<QPointF> knots = stroke->StrokePoints();
        const QPointF a = stroke->mapToScene(knots.first());
        const QPointF b = stroke->mapToScene(knots.last());
        // 直线是曲线族的两点线性子型：端点直接决定几何，不再用旋转角摆放细长条。
        auto* line = new StraightLineItem();
        line->SetEndpoints(a, b, stroke->StrokeColor(), stroke->StrokeWidth());
        line->SetStrokePattern(stroke->strokePattern());
        attachEnds(line, a, b);
        m_scene->removeItem(stroke);
        delete stroke;
        m_scene->CommitNewItem(line, TrView("Add stroke"));
        m_view->RefreshCursor();
        return;
    }

    // 曲线同样只绑两端：起笔与收笔靠图形时贴到边缘，中间节点不受影响。
    const QVector<QPointF> knots = stroke->StrokePoints();
    if (knots.size() >= 2) {
        attachEnds(stroke, stroke->mapToScene(knots.constFirst()), stroke->mapToScene(knots.constLast()));
    }
    m_scene->CommitNewItem(stroke, TrView("Add stroke"));
    m_view->RefreshCursor();
}

bool CanvasStrokeController::TryConvertClosedStroke(CurveItem* stroke)
{
    // 只有手绘笔画参与转换：图片线稿化的曲线是程序生成的几何，不该被"闭合"改写。
    if (!stroke || stroke->StrokeSource() != CurveSource::HAND_DRAWN) {
        return false;
    }
    // 填充为"无"时不产出图元；此时只有 EVENT 日志开着才值得算一遍区域供校准。
    const bool fillEnabled = m_fillStyle != FillStyle::NONE;
    if (!fillEnabled && !LogService::ShouldLog(LogLevel::LOG_EVENT)) {
        return false;
    }

    QElapsedTimer timer;
    timer.start();
    ClosedStroke::Style style;
    style.fillColor = m_fillColor;
    style.fillStyle = m_fillStyle;
    style.strokeColor = stroke->StrokeColor();
    style.strokeWidth = stroke->StrokeWidth();
    style.strokeStyle = m_strokeStyle;
    ClosedStroke::Result result = ClosedStroke::Convert(*stroke, style);

    if (!fillEnabled) {
        // 能转但不转：日志里记 fillNone，和"未闭合"区分开。
        delete result.item;
        result.item = nullptr;
        if (QStringLiteral("ok") == result.reason) {
            result.reason = QStringLiteral("fillNone");
        }
    }

    if (LogService::ShouldLog(LogLevel::LOG_EVENT)) {
        LifecycleLog::LogEdit(
            m_scene->LogUid(), m_scene->LogLabel(), QStringLiteral("Closed stroke conversion"),
            ClosedStroke::Describe(result) +
                QStringLiteral(" ms=%1 fill=%2").arg(timer.elapsed()).arg(static_cast<int>(m_fillStyle)));
    }
    if (!result.item) {
        return false;
    }

    m_scene->removeItem(stroke);
    delete stroke;
    m_scene->CommitNewItem(result.item, TrView("Add polygon"));
    m_view->RefreshCursor();
    return true;
}

void CanvasStrokeController::CancelStroke()
{
    if (!m_activeStroke) {
        return;
    }

    CurveItem* stroke = m_activeStroke;
    m_activeStroke = nullptr;
    m_scene->removeItem(stroke);
    delete stroke;
    m_scene->SetBindingHighlight(nullptr);
    m_view->RefreshCursor();
}
