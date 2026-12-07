#include "app/I18n.h"
#include "app/Settings.h"
#include "canvas/CanvasView.h"
#include "canvas/controllers/CanvasItemHandles.h"
#include "canvas/controllers/CanvasItemInteraction.h"
#include "io/CustomShapeTemplates.h"
#include "items/CanvasTypes.h"
#include "items/geometry/EllipseGeometry.h"
#include "items/geometry/ShapeMeta.h"
#include "items/geometry/ShapePathBuilder.h"
#include "items/geometry/VertexAngleKnob.h"
#include "items/lines/ArcItem.h"
#include "items/lines/BraceItem.h"
#include "items/lines/CurveItem.h"
#include "items/lines/LineAbstractItem.h"
#include "items/lines/SineItem.h"
#include "items/lines/StraightLineItem.h"
#include "items/polygon/PolygonAccess.h"
#include "items/polygon/PolygonItem.h"
#include "items/properties/ArrowStyle.h"
#include "items/shapes/AllShapes.h"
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
#include "scene/SceneConstants.h"
#include "selftest/core/SelfTestContext.h"
#include "selftest/core/SelftestEntries.h"
#include "selftest/core/SelftestHelpers.h"
#include "ui/dialogs/ExportDialog.h"
#include "ui/icons/IconFactory.h"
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
#include <QRect>
#include <QScrollArea>
#include <QScrollBar>
#include <QSet>
#include <QSize>
#include <QSpinBox>
#include <QStandardPaths>
#include <QStringConverter>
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


void selftest::RunShapeItemTests(Context& ctx)
{
    // Shape items: common diagrams, quick insertion geometry and rendering.
    // ---------------------------------------------------------------
    CanvasScene shapeScene;
    QUndoStack shapeUndo;
    shapeUndo.setUndoLimit(100);
    shapeScene.SetUndoStack(&shapeUndo);
    shapeScene.ApplyCanvasSize(QSizeF(1000, 1000));
    shapeScene.SetShowGrid(false);

    const QList<ShapeType> menuShapeTypes = AllShapeTypes();
    // 菱形已是独立类型（DiamondItem，派生自平行四边形）；正六边形由 HexagonItem 提供。
    // 空心箭头已撤除、直角矩形与立方体退出菜单，常见图形保持 15 种。
    ctx.Check(menuShapeTypes.size() == 15,
              QStringLiteral("15 filled shape types (line/arc/sine folded into the curve family)"),
              QStringLiteral("count=%1").arg(menuShapeTypes.size()));
    // 直角矩形只是退出菜单，仍是未知类型的兜底类型；渲染与序列化用例继续覆盖它。
    QList<ShapeType> shapeTypes = menuShapeTypes;
    shapeTypes.append(ShapeType::RECTANGLE);

    // §3.5：正六边形按语义插在三角形之后、显示顺序放在菱形之后扇形之前。
    {
        ctx.Check(ShapeTypeToString(ShapeType::HEXAGON) == QStringLiteral("hexagon") &&
                      ShapeTypeFromString(QStringLiteral("hexagon")) == ShapeType::HEXAGON,
                  QStringLiteral("Hexagon enum key is hexagon"));
        ctx.Check(ShapeTypes::Name(ShapeType::HEXAGON) != QStringLiteral("Honeycomb"),
                  QStringLiteral("Hexagon key avoids the Honeycomb fill pattern"),
                  ShapeTypes::Name(ShapeType::HEXAGON));
        const QList<ShapeType> order = ShapeMeta::AllTypes();
        const int diamond = order.indexOf(ShapeType::DIAMOND);
        const int hexagon = order.indexOf(ShapeType::HEXAGON);
        const int sector = order.indexOf(ShapeType::SECTOR);
        ctx.Check(diamond >= 0 && hexagon == diamond + 1 && sector == hexagon + 1,
                  QStringLiteral("Hexagon sits after diamond and before sector"),
                  QStringLiteral("diamond=%1 hexagon=%2 sector=%3").arg(diamond).arg(hexagon).arg(sector));
        const QSizeF hexSize = DefaultShapeSize(ShapeType::HEXAGON);
        ctx.Check(qAbs(hexSize.width() - 128.0) < 0.01 && qAbs(hexSize.height() - 111.0) < 0.01,
                  QStringLiteral("Hexagon defaults to about 128×111"),
                  QStringLiteral("%1×%2").arg(hexSize.width()).arg(hexSize.height()));
        ctx.Check(ShapeTypeIsFilled(ShapeType::HEXAGON) && ShapeMeta::SupportsCenter(ShapeType::HEXAGON),
                  QStringLiteral("Hexagon is fillable and exposes a center point"));
        const QPainterPath hexPath = ShapePathBuilder::PathFor(ShapeType::HEXAGON, QRectF(0, 0, 128, 111), 0.0);
        // 平顶：上下两条水平边 + 左右两个尖角；moveTo 起点 + 5 次 lineTo 后闭合，共 7 个元素（6 个顶点）。
        ctx.Check(!hexPath.isEmpty() && hexPath.elementCount() == 7,
                  QStringLiteral("Hexagon outline has 6 vertices in flat-top form"),
                  QStringLiteral("elements=%1").arg(hexPath.elementCount()));
    }

    // 透明度统一为“内容透明度”：不压 QGraphicsItem，只压 PaintContent() 的像素。
    {
        CanvasScene opacityScene;
        opacityScene.ApplyCanvasSize(QSizeF(400, 300));
        opacityScene.SetShowGrid(false);
        ShapeAbstractItem* underRect = ShapeFactory::Create(ShapeType::RECTANGLE);
        underRect->SetFillColor(QColor(30, 80, 200));
        underRect->SetStrokeWidth(0.0);
        underRect->SetContentSize(QSizeF(80, 80));
        underRect->setPos(QPointF(20, 20));
        opacityScene.AddItemsWithUndo({underRect}, QStringLiteral("add lower rectangle"));

        ShapeAbstractItem* opacityRect = ShapeFactory::Create(ShapeType::RECTANGLE);
        opacityRect->SetFillColor(QColor(220, 38, 38));
        opacityRect->SetStrokeWidth(0.0);
        opacityRect->SetContentSize(QSizeF(80, 80));
        opacityRect->setPos(QPointF(20, 20));
        opacityRect->SetItemOpacity(0.4);
        opacityScene.AddItemsWithUndo({opacityRect}, QStringLiteral("add translucent rectangle"));

        const QImage rendered = opacityScene.RenderImage(opacityRect->SceneContentRect(), 1.0);
        const QColor center = rendered.pixelColor(rendered.width() / 2, rendered.height() / 2);
        ctx.Check(center.alpha() >= 245 && center.red() >= 80 && center.blue() >= 100 &&
                      qFuzzyCompare(opacityRect->opacity(), 1.0),
                  QStringLiteral("Shape opacity blends normally with the item below"),
                  QStringLiteral("rgba=%1,%2,%3,%4")
                      .arg(center.red())
                      .arg(center.green())
                      .arg(center.blue())
                      .arg(center.alpha()));
    }

    // 需求 6：填充 / 描线属性各自归入基类，有面积图形同时多继承两者，
    // 零面积描线只继承描线基类；属性面板按基类虚函数批量改选中图元。
    {
        ShapeAbstractItem* rect = ShapeFactory::Create(ShapeType::RECTANGLE);
        StraightLineItem line;
        CanvasItem* lineItem = &line;
        ctx.Check(dynamic_cast<FillAttributes*>(rect) != nullptr && dynamic_cast<StrokeAttributes*>(rect) != nullptr,
                  QStringLiteral("Filled shapes inherit both fill and stroke attribute bases"));
        ctx.Check(dynamic_cast<StrokeAttributes*>(lineItem) != nullptr &&
                      dynamic_cast<FillAttributes*>(lineItem) == nullptr,
                  QStringLiteral("Lines inherit only the stroke attribute base, not the fill base"));

        const QColor fill(239, 68, 68, 120);
        auto* fillAttrs = dynamic_cast<FillAttributes*>(rect);
        auto* strokeAttrs = dynamic_cast<StrokeAttributes*>(rect);
        fillAttrs->SetFillColor(fill);
        strokeAttrs->SetStrokeWidth(9.0);
        ctx.Check(rect->FillColor() == fill && qAbs(rect->StrokeWidth() - 9.0) < 0.01,
                  QStringLiteral("Fill color and stroke width write back through the attribute bases"),
                  QStringLiteral("fill=%1 width=%2").arg(rect->FillColor().name()).arg(rect->StrokeWidth()));

        // 多边形从内部图层取色：经 FillAttributes 虚函数写入时也要落到图层上。
        PolygonItem::Layer layer;
        layer.path.addRect(QRectF(0.0, 0.0, 40.0, 30.0));
        layer.fill = QColor(QStringLiteral("#3B82F6"));
        layer.stroke = QColor(QStringLiteral("#1E293B"));
        layer.filled = true;
        PolygonItem polygon({layer});
        auto* polygonFill = dynamic_cast<FillAttributes*>(&polygon);
        polygonFill->SetFillColor(fill);
        ctx.Check(polygonFill && polygon.FillColor() == fill,
                  QStringLiteral("Virtual fill setter on the base reaches per-layer colors for polygons"),
                  polygon.FillColor().name());

        // 遮挡口径按填充样式走：无填充的多边形只有描边带遮住下层，内部留空；
        // 纯色填充才整块遮挡（半透明上层由 paint 自行处理边缘）。
        PolygonItem hollow({layer}, FillStyle::NONE, Qt::SolidLine);
        const bool hollowCenter = hollow.PaintedShape().contains(QPointF(20.0, 15.0));
        ctx.Check(!hollowCenter, QStringLiteral("Polygon without fill does not block items below"),
                  QStringLiteral("contains=%1").arg(hollowCenter));
        ctx.Check(hollow.PaintedShape().contains(QPointF(0.0, 15.0)),
                  QStringLiteral("Polygon stroke still takes part in hit testing"));
        PolygonItem solid({layer}, FillStyle::SOLID, Qt::SolidLine);
        ctx.Check(solid.PaintedShape().contains(QPointF(20.0, 15.0)),
                  QStringLiteral("Solid-filled polygon blocks the whole interior"));
        delete rect;
    }

    // 需求 5：三角形不再暴露底边长度属性，只保留两个底角。
    {
        TriangleItem triangle;
        const ItemPropertySet properties = triangle.Properties();
        // 17 = 公共属性 8 条（名称 / 备注 / 图层 / 层高 / 位置 / 尺寸 / 旋转 / 透明度）+ 三角形自有 9 条。
        ctx.Check(properties.Size() == 17 && properties.Contains(ItemProperty::BOTTOM_ANGLE1) &&
                      properties.Contains(ItemProperty::BOTTOM_ANGLE2),
                  QStringLiteral("Triangle properties keep only the two base angles (base length removed)"),
                  QStringLiteral("size=%1").arg(properties.Size()));
    }
    // 需求 9：平行四边形默认 60° 内角、底边 2 格（需求 16 起 1 格 64px，2 格 = 128px）。
    {
        GeneralParallelogramItem para;
        const QSizeF paraSize = DefaultShapeSize(ShapeType::PARALLELOGRAM);
        const QPainterPath defaultPath = para.CurrentPath(QRectF(0.0, 0.0, paraSize.width(), paraSize.height()));
        const qreal defaultBase = QLineF(defaultPath.elementAt(0), defaultPath.elementAt(1)).length();
        ctx.Check(qAbs(defaultBase - 128.0) < 0.1 && qAbs(paraSize.height() - 128.0) < 0.1,
                  QStringLiteral("Parallelogram defaults to 128px base and 128px height"),
                  QStringLiteral("%1×%2 base=%3").arg(paraSize.width()).arg(paraSize.height()).arg(defaultBase));
        ctx.Check(qAbs(para.ParallelogramAngle() - 60.0) < 0.01,
                  QStringLiteral("Parallelogram defaults to a 60° interior angle"),
                  QStringLiteral("angle=%1").arg(para.ParallelogramAngle()));
        para.SetParallelogramAngle(20.0);
        const QPainterPath acute = para.CurrentPath(QRectF(0.0, 0.0, paraSize.width(), paraSize.height()));
        const QPainterPath blunt =
            ShapePathBuilder::ParallelogramPath(QRectF(0.0, 0.0, paraSize.width(), paraSize.height()), 120.0);
        ctx.Check(acute.elementCount() >= 4 && blunt.elementCount() >= 4 &&
                      qAbs(acute.boundingRect().width() - paraSize.width()) < 1.0,
                  QStringLiteral("Parallelogram produces a closed outline for acute and obtuse angles"),
                  QStringLiteral("acute=%1 blunt=%2").arg(acute.elementCount()).arg(blunt.elementCount()));
        para.SetParallelogramAngle(170.0);
        ctx.Check(qAbs(para.ParallelogramAngle() - 170.0) < 0.01,
                  QStringLiteral("Parallelogram keeps a 170° interior angle"),
                  QStringLiteral("angle=%1").arg(para.ParallelogramAngle()));
        const ShapeItemState paraState = para.State();
        const qreal paraStateAngle = paraState.propertyExtras.value(ItemProperty::PARALLELOGRAM_ANGLE, -1.0).toDouble();
        ctx.Check(qAbs(paraStateAngle - 170.0) < 0.01, QStringLiteral("Parallelogram angle enters the state snapshot"),
                  QStringLiteral("angle=%1").arg(paraStateAngle));
    }
    // 需求：内角旋钮贴着左下内角顶点（三种图元同一口径），绕顶点拖动改 A；
    // 底边长度全程不变，锐角 / 钝角连续，拖过 90° 时旋钮跟着顶点走。
    {
        GeneralParallelogramItem para;
        auto knobLocal = [&para]() {
            const HandleSpecList specs = para.CustomHandles();
            return specs.isEmpty() ? QPointF() : specs.constFirst().position;
        };
        auto hasSkewKnob = [&para]() {
            const HandleSpecList specs = para.CustomHandles();
            return !specs.isEmpty() && specs.constFirst().id == CanvasItem::CUSTOM_1 &&
                   specs.constFirst().behavior == HandleBehavior::SKEW;
        };
        auto bottomLength = [&para]() {
            const QPainterPath path = para.CurrentPath(para.ContentRect());
            return QLineF(path.elementAt(0), path.elementAt(1)).length();
        };
        para.SetParallelogramAngle(60.0);
        const QPointF pivot60 = para.BottomLeftVertex();
        const QRectF acuteRect = para.ContentRect();
        const QPainterPath acutePath = para.CurrentPath(acuteRect);
        const qreal baseLength = bottomLength();
        const QPointF acuteKnob = knobLocal();
        para.SetParallelogramAngle(90.0);
        const QPointF pivot90 = para.BottomLeftVertex();
        const qreal rightBase = bottomLength();
        const QPointF rightKnob = knobLocal();
        para.SetParallelogramAngle(120.0);
        const QPointF pivot120 = para.BottomLeftVertex();
        const qreal obtuseBase = bottomLength();
        const QPointF obtuseKnob = knobLocal();
        const qreal gap = VertexAngleKnob::GapPixels();
        ctx.Check(hasSkewKnob() && qAbs(QLineF(pivot60, acuteKnob).length() - gap) < 0.5 &&
                      qAbs(QLineF(pivot90, rightKnob).length() - gap) < 0.5 &&
                      qAbs(QLineF(pivot120, obtuseKnob).length() - gap) < 0.5,
                  QStringLiteral("Parallelogram angle knob sits at the bottom-left vertex at a fixed offset"),
                  QStringLiteral("gap=%1/%2/%3")
                      .arg(QLineF(pivot60, acuteKnob).length())
                      .arg(QLineF(pivot90, rightKnob).length())
                      .arg(QLineF(pivot120, obtuseKnob).length()));
        ctx.Check(qAbs(baseLength - rightBase) < 0.01 && qAbs(baseLength - obtuseBase) < 0.01,
                  QStringLiteral("Changing the bottom-left angle keeps the base length"),
                  QStringLiteral("60=%1 90=%2 120=%3").arg(baseLength).arg(rightBase).arg(obtuseBase));
        ctx.Check(acutePath.contains(acuteKnob) && acuteKnob.y() > acuteRect.top() + 12.0 &&
                      acuteKnob.x() > acuteRect.left() + 12.0,
                  QStringLiteral("Angle knob falls inside the corner, not on the top edge midpoint"),
                  QStringLiteral("knob=%1,%2").arg(acuteKnob.x()).arg(acuteKnob.y()));
        // 角度是真相：89°/91° 都落在同一内容框宽度内，说明 90° 前后没有断档或跳变。
        para.SetParallelogramAngle(89.0);
        const QPainterPath steepPath = para.CurrentPath(para.ContentRect());
        para.SetParallelogramAngle(91.0);
        const QPainterPath bluntPath = para.CurrentPath(para.ContentRect());
        ctx.Check(
            qAbs(steepPath.boundingRect().width() - para.ContentSize().width()) < 1.0 &&
                qAbs(bluntPath.boundingRect().width() - para.ContentSize().width()) < 1.0,
            QStringLiteral("Parallelogram outline stays inside its content box around 90°"),
            QStringLiteral("89=%1 91=%2").arg(steepPath.boundingRect().width()).arg(bluntPath.boundingRect().width()));
    }
    {
        // 命中与拖拽手感：指针压在旋钮上归旋钮、压在角手柄上仍是缩放，25% 缩放不丢命中；
        // 按下不动不跳角，绕顶点再转 30° 时 A 恰好 +30°；读数底片挂在顶点下方。
        CanvasScene scene;
        scene.SetMode(ToolMode::EDIT);
        CanvasView view(&scene);
        view.resize(480, 360);
        GeneralParallelogramItem para;
        scene.AttachItem(&para);
        para.setSelected(true);
        CanvasItemHandles handles(&para);
        CanvasItemInteraction drag(&para);
        const HandleSpecList specs = para.CustomHandles();
        const QPointF knob = specs.isEmpty() ? QPointF() : specs.constFirst().position;
        const QPointF pivot = para.BottomLeftVertex();
        const int hitCenter = handles.HitAt(knob);
        const int hitNear = handles.HitAt(knob + QPointF(10.0, 5.0));
        const int hitCorner = handles.HitAt(pivot);
        const qreal angleBefore = para.ParallelogramAngle();
        drag.BeginResize(CanvasItem::CUSTOM_1, para.mapToScene(knob));
        drag.ApplyResize(para.mapToScene(knob), Qt::NoModifier);
        const qreal angleStill = para.ParallelogramAngle();
        const QPointF pivotScene = para.mapToScene(pivot);
        const qreal radius = QLineF(pivotScene, para.mapToScene(knob)).length();
        const qreal pointerStart = qRadiansToDegrees(
            qAtan2(pivotScene.y() - para.mapToScene(knob).y(), para.mapToScene(knob).x() - pivotScene.x()));
        const qreal pointerTarget = pointerStart + 30.0;
        drag.ApplyResize(pivotScene + QPointF(radius * qCos(qDegreesToRadians(pointerTarget)),
                                              -radius * qSin(qDegreesToRadians(pointerTarget))),
                         Qt::NoModifier);
        const qreal angleRotated = para.ParallelogramAngle();
        view.setTransform(QTransform::fromScale(0.25, 0.25));
        const HandleSpecList scaledSpecs = para.CustomHandles();
        const int hitZoomed =
            scaledSpecs.isEmpty() ? CanvasItem::NO_HANDLE : handles.HitAt(scaledSpecs.constFirst().position);
        para.SetAngleReadoutVisible(true);
        const QRectF content = para.ContentRect();
        const QRectF bounds = para.boundingRect();
        ctx.Check(hitCenter == CanvasItem::CUSTOM_1 && hitNear == CanvasItem::CUSTOM_1 &&
                      hitCorner == CanvasItem::BOTTOM_LEFT && hitZoomed == CanvasItem::CUSTOM_1,
                  QStringLiteral("Angle knob hit testing is stable at 25% zoom and corner handles still scale"),
                  QStringLiteral("center=%1 near=%2 corner=%3 zoomed=%4")
                      .arg(hitCenter)
                      .arg(hitNear)
                      .arg(hitCorner)
                      .arg(hitZoomed));
        ctx.Check(qAbs(angleStill - angleBefore) < 0.01 && qAbs(angleRotated - (angleBefore + 30.0)) < 1.0,
                  QStringLiteral("Angle knob press does not jump; rotating 30° around the vertex sets 30°"),
                  QStringLiteral("before=%1 still=%2 rotated=%3").arg(angleBefore).arg(angleStill).arg(angleRotated));
        ctx.Check(bounds.bottom() > content.bottom() + 18.0,
                  QStringLiteral("Parallelogram angle readout hangs below the bottom-left vertex"),
                  QStringLiteral("contentBottom=%1 boundsBottom=%2").arg(content.bottom()).arg(bounds.bottom()));
        para.SetAngleReadoutVisible(false);
        drag.FinishInteraction();
    }
    {
        // 菱形与平行四边形 / 三角形同一口径：左顶点 A 处也有旋转钮，绕顶点拖动改 A；
        // 宽与中心不动，只由 A 反算高，命中也不抢左中点的缩放手柄。
        CanvasScene scene;
        scene.SetMode(ToolMode::EDIT);
        CanvasView view(&scene);
        view.resize(480, 360);
        DiamondItem diamond;
        scene.AttachItem(&diamond);
        diamond.setSelected(true);
        CanvasItemHandles handles(&diamond);
        CanvasItemInteraction drag(&diamond);
        const HandleSpecList specs = diamond.CustomHandles();
        const QPointF leftVertex(diamond.ContentRect().left(), diamond.ContentRect().center().y());
        const bool specOk =
            specs.size() == 1 && specs.constFirst().id == CanvasItem::CUSTOM_1 &&
            specs.constFirst().behavior == HandleBehavior::SKEW &&
            qAbs(QLineF(leftVertex, specs.constFirst().position).length() - VertexAngleKnob::GapPixels()) < 0.5;
        const QPointF knob = specs.constFirst().position;
        const int hitKnob = handles.HitAt(knob);
        const int hitSide = handles.HitAt(leftVertex);
        const qreal angleBefore = diamond.ParallelogramAngle();
        const qreal widthBefore = diamond.ContentSize().width();
        const QPointF centerBefore = diamond.mapToScene(diamond.ContentRect().center());
        drag.BeginResize(CanvasItem::CUSTOM_1, diamond.mapToScene(knob));
        const QPointF pivotScene = diamond.mapToScene(leftVertex);
        const QPointF knobScene = diamond.mapToScene(knob);
        const qreal radius = QLineF(pivotScene, knobScene).length();
        const qreal pointerStart =
            qRadiansToDegrees(qAtan2(pivotScene.y() - knobScene.y(), knobScene.x() - pivotScene.x()));
        const qreal pointerTarget = pointerStart + 20.0;
        drag.ApplyResize(pivotScene + QPointF(radius * qCos(qDegreesToRadians(pointerTarget)),
                                              -radius * qSin(qDegreesToRadians(pointerTarget))),
                         Qt::NoModifier);
        const qreal angleAfter = diamond.ParallelogramAngle();
        const QPointF centerAfter = diamond.mapToScene(diamond.ContentRect().center());
        ctx.Check(specOk && hitKnob == CanvasItem::CUSTOM_1 && hitSide == CanvasItem::LEFT &&
                      qAbs(angleAfter - (angleBefore + 20.0)) < 1.0 &&
                      qAbs(diamond.ContentSize().width() - widthBefore) < 0.01 &&
                      QLineF(centerBefore, centerAfter).length() < 0.5,
                  QStringLiteral("Diamond left-vertex angle knob sets 20° while width and center stay fixed"),
                  QStringLiteral("gap=%1 hit=%2/%3 angle=%4->%5 width=%6->%7 center=%8,%9->%10,%11")
                      .arg(QLineF(leftVertex, knob).length())
                      .arg(hitKnob)
                      .arg(hitSide)
                      .arg(angleBefore)
                      .arg(angleAfter)
                      .arg(widthBefore)
                      .arg(diamond.ContentSize().width())
                      .arg(centerBefore.x())
                      .arg(centerBefore.y())
                      .arg(centerAfter.x())
                      .arg(centerAfter.y()));
        drag.FinishInteraction();
    }
    // 矩形锁 90°，不能继承平行四边形的内角旋钮：那个旋钮在矩形里落在中心，
    // 拖动只会调用锁 90° 的写入，视觉上是一个没有用途的图标。
    {
        RectangleItem rect;
        ctx.Check(rect.CustomHandles().isEmpty(),
                  QStringLiteral("Rectangle shows neither angle knob nor vertex handles"));
    }
    {
        // §2.2 自定义句柄只推一条属性撤销记录：三角形顶点拖拽的撤销 / 重做要能回放角度。
        TriangleItem* triangle = new TriangleItem;
        triangle->setPos(QPointF(20.0, 20.0));
        triangle->SetContentSize(QSizeF(120.0, 90.0));
        CanvasScene scene;
        QUndoStack undo;
        scene.SetUndoStack(&undo);
        scene.AddItemsWithUndo({triangle}, QStringLiteral("Add triangle"));
        const qreal angle1Before = triangle->BottomAngle1();
        const qreal angle2Before = triangle->BottomAngle2();
        CanvasItemInteraction apexDrag(triangle);
        const QPointF aBefore = triangle->mapToScene(triangle->triangleVertex(ShapeAbstractItem::TriangleVertex::A));
        const QPointF cBefore = triangle->mapToScene(triangle->triangleVertex(ShapeAbstractItem::TriangleVertex::C));
        apexDrag.BeginResize(CanvasItem::CUSTOM_0, cBefore);
        apexDrag.ApplyResize(QPointF(aBefore.x() - 30.0, cBefore.y() - 45.0), Qt::NoModifier);
        apexDrag.FinishInteraction();
        const qreal angle1Dragged = triangle->BottomAngle1();
        ctx.Check(undo.count() == 2, QStringLiteral("Vertex handle drag lands a single undo record"),
                  QStringLiteral("undo=%1 angle1=%2").arg(undo.count()).arg(angle1Dragged));
        undo.undo();
        ctx.Check(qAbs(triangle->BottomAngle1() - angle1Before) < 0.5 &&
                      qAbs(triangle->BottomAngle2() - angle2Before) < 0.5,
                  QStringLiteral("Undo restores both base angles after a vertex drag"),
                  QStringLiteral("angles=%1/%2 before=%3/%4")
                      .arg(triangle->BottomAngle1())
                      .arg(triangle->BottomAngle2())
                      .arg(angle1Before)
                      .arg(angle2Before));
        undo.redo();
        ctx.Check(qAbs(triangle->BottomAngle1() - angle1Dragged) < 0.5,
                  QStringLiteral("Redo restores the dragged angles"),
                  QStringLiteral("angle1=%1 dragged=%2").arg(triangle->BottomAngle1()).arg(angle1Dragged));
    }
    // 需求 4：菱形独立成类，派生自平行四边形，四边恒等且创建时一条对角线水平。
    {
        DiamondItem diamond;
        const QSizeF diamondSize = DefaultShapeSize(ShapeType::DIAMOND);
        const QPainterPath path = diamond.CurrentPath(QRectF(0.0, 0.0, diamondSize.width(), diamondSize.height()));
        const QPointF top(path.elementAt(0).x, path.elementAt(0).y);
        const QPointF right(path.elementAt(1).x, path.elementAt(1).y);
        const QPointF bottom(path.elementAt(2).x, path.elementAt(2).y);
        const QPointF left(path.elementAt(3).x, path.elementAt(3).y);
        const qreal sideTop = QLineF(top, right).length();
        const qreal sideRight = QLineF(right, bottom).length();
        const qreal sideBottom = QLineF(bottom, left).length();
        const qreal sideLeft = QLineF(left, top).length();
        ShapeAbstractItem* diamondBase = &diamond;
        ctx.Check(dynamic_cast<ParallelogramAbstractItem*>(diamondBase) != nullptr &&
                      diamond.shapeType() == ShapeType::DIAMOND,
                  QStringLiteral("Diamond derives from the parallelogram family with its own type"),
                  QStringLiteral("type=%1").arg(static_cast<int>(diamond.shapeType())));
        ctx.Check(qAbs(sideTop - sideRight) < 0.01 && qAbs(sideRight - sideBottom) < 0.01 &&
                      qAbs(sideBottom - sideLeft) < 0.01,
                  QStringLiteral("Diamond has four equal sides"),
                  QStringLiteral("%1/%2/%3/%4").arg(sideTop).arg(sideRight).arg(sideBottom).arg(sideLeft));
        // 左右顶点等高 ⇒ 一条对角线水平；上下顶点等宽 ⇒ 另一条竖直。
        ctx.Check(qAbs(right.y() - left.y()) < 0.01 && qAbs(top.x() - bottom.x()) < 0.01 &&
                      qAbs(diamondSize.width() - 128.0) < 0.01 && qAbs(diamondSize.height() - 72.0) < 0.01,
                  QStringLiteral("Diamond inserts with its horizontal diagonal as width, 128×72 by default"),
                  QStringLiteral("w=%1 h=%2").arg(diamondSize.width()).arg(diamondSize.height()));
        // §3.2：菱形复用内角 A，A = 2·atan(h/w) 由宽高派生（128×72 ⇒ ≈58.72°）。
        ctx.Check(diamond.Properties().Contains(ItemProperty::PARALLELOGRAM_ANGLE) &&
                      qAbs(diamond.ParallelogramAngle() - 58.72) < 0.05,
                  QStringLiteral("Diamond exposes derived angle A"),
                  QStringLiteral("angle=%1").arg(diamond.ParallelogramAngle()));
    }
    // 需求 4：弧线 / 正弦波这些曲线族子型同样能设两端箭头，箭头并入命中轮廓。
    {
        ArcItem arc;
        SineItem wave;
        arc.SetArcGeometry(QPointF(0.0, 0.0), QSizeF(120.0, 80.0), 15.0, 140.0, QColor(Qt::black), 2.0);
        wave.SetWaveGeometry(QPointF(0.0, 0.0), QSizeF(120.0, 80.0), QColor(Qt::black), 2.0);
        for (LineAbstractItem* line : {static_cast<LineAbstractItem*>(&arc), static_cast<LineAbstractItem*>(&wave)}) {
            line->SetArrowStyles(ArrowStyle::TRIANGLE_FILLED, ArrowStyle::OPEN_ARROW);
            const QRectF hit = line->PaintedShape().boundingRect();
            const QRectF plain = line->OutlineShape().boundingRect();
            ctx.Check(line->StartArrow() == ArrowStyle::TRIANGLE_FILLED && line->EndArrow() == ArrowStyle::OPEN_ARROW &&
                          !hit.isEmpty() && hit.width() >= plain.width(),
                      QStringLiteral("Line items take arrows at both ends and count them in hit shape"),
                      QStringLiteral("hit=%1,%2 plain=%3,%4")
                          .arg(hit.width())
                          .arg(hit.height())
                          .arg(plain.width())
                          .arg(plain.height()));
        }
    }
    // 箭头包围：实心三角的尖角描边是 Miter，外沿比几何轮廓多出一段；
    // 导出包围框必须算进去，否则自适应导出的图会在尖角处缺一角。
    {
        CanvasScene arrowScene;
        arrowScene.ApplyCanvasSize(QSizeF(400.0, 300.0));
        arrowScene.SetMode(ToolMode::EDIT);
        QUndoStack arrowUndo;
        arrowScene.SetUndoStack(&arrowUndo);
        auto* arc = new ArcItem;
        arc->SetArcGeometry(QPointF(200.0, 150.0), QSizeF(120.0, 80.0), 0.0, 180.0, QColor(20, 20, 20), 12.0);
        arc->SetArrowStyles(ArrowStyle::NONE, ArrowStyle::TRIANGLE_FILLED);
        arrowScene.AddItemsWithUndo({arc}, QStringLiteral("add arc with arrows"));

        const qreal pad = scene_constants::EXPORT_FIT_PADDING;
        const QRectF area = arrowScene.ContentRect().adjusted(-pad, -pad, pad, pad);
        const QImage image = arrowScene.RenderImage(area, 1.0);
        bool borderEmpty = !image.isNull();
        if (borderEmpty) {
            for (int x = 0; x < image.width() && borderEmpty; ++x) {
                borderEmpty =
                    image.pixelColor(x, 0).alpha() == 0 && image.pixelColor(x, image.height() - 1).alpha() == 0;
            }
            for (int y = 0; y < image.height() && borderEmpty; ++y) {
                borderEmpty =
                    image.pixelColor(0, y).alpha() == 0 && image.pixelColor(image.width() - 1, y).alpha() == 0;
            }
        }
        ctx.Check(borderEmpty,
                  QStringLiteral("Solid arrow tips count into the export bounds with padding on all sides"),
                  QStringLiteral("size=%1x%2 pad=%3").arg(image.width()).arg(image.height()).arg(pad));
    }
    ctx.Check(ShapeTypeFromString(QStringLiteral("circle")) == ShapeType::ELLIPSE &&
                  ShapeTypeFromString(QStringLiteral("roundrect")) == ShapeType::RECTANGLE &&
                  ShapeTypeFromString(QStringLiteral("double_arrow")) == ShapeType::DOUBLE_ARROW &&
                  ShapeTypeFromString(QStringLiteral("four_point_star")) == ShapeType::STAR4 &&
                  ShapeTypeFromString(QStringLiteral("love")) == ShapeType::HEART &&
                  ShapeTypeFromString(QStringLiteral("speech")) == ShapeType::CALLOUT,
              QStringLiteral("Shape type strings accept common aliases (rounded rectangle reads as rectangle)"));
    ctx.Check(ShapeTypeFromString(QStringLiteral("does-not-exist")) == ShapeType::RECTANGLE,
              QStringLiteral("Unknown shape type falls back to rectangle"));

    // G4：描述器表是唯一元数据源，落盘字符串、别名与能力标记都查同一张表。
    {
        bool roundTrip = true;
        for (const ShapeFactory::Entry& entry : ShapeFactory::Entries()) {
            roundTrip =
                roundTrip && ShapeTypeFromString(ShapeTypeToString(entry.descriptor.type)) == entry.descriptor.type;
        }
        ctx.Check(roundTrip, QStringLiteral("Every shape serializes to a key that reads back to the same type"));
        ctx.Check(!ShapeMeta::SupportsCenter(ShapeType::STAR) && ShapeMeta::SupportsCenter(ShapeType::STAR4),
                  QStringLiteral("Center-point support follows the descriptor flag (star does not support it)"));
        ctx.Check(ShapeMeta::IsFilled(ShapeType::DIAMOND) && !ShapeMeta::IsFilled(ShapeType::POLYGON),
                  QStringLiteral("Fill support follows the descriptor flag (POLYGON placeholder has no area)"));
    }

    // G5：多边形按层取几何统一走 VisitPolygon，不再由调用方强转叶子类。
    {
        PolygonItem polygon;
        CanvasItem* asItem = &polygon;
        ctx.Check(PolygonAccess::As(asItem) == &polygon && PolygonAccess::Is(asItem),
                  QStringLiteral("Polygons are recognized through VisitPolygon"));
        RectangleItem rectangle;
        ctx.Check(PolygonAccess::As(&rectangle) == nullptr && !PolygonAccess::Is(&rectangle),
                  QStringLiteral("Plain shapes are never mistaken for polygons"));
    }

    // 需求 5：圆角矩形并入矩形后，旧 rounded_rectangle 文件读成「矩形 + 自动圆角」。
    {
        RectangleItem legacyRounded;
        QJsonObject legacyJson = legacyRounded.ToJson();
        legacyJson.insert(QStringLiteral("shapeType"), QStringLiteral("rounded_rectangle"));
        legacyJson.remove(QStringLiteral("cornerRadius"));
        RectangleItem loadedRounded;
        loadedRounded.FromJson(legacyJson);
        ctx.Check(loadedRounded.shapeType() == ShapeType::RECTANGLE && loadedRounded.CornerRadius() > 0.0,
                  QStringLiteral("Legacy rounded_rectangle reads as an explicit rounded rectangle"));
    }

    // 矩形 JSON 重载锁 90°：旧文件 / 复制粘贴带的 parallelogramAngle 不能把矩形拖成斜四边形。
    {
        RectangleItem legacyRect;
        QJsonObject legacyJson = legacyRect.ToJson();
        legacyJson.insert(QStringLiteral("parallelogramAngle"), 60.0);
        RectangleItem loadedRect;
        loadedRect.FromJson(legacyJson);
        ctx.Check(loadedRect.shapeType() == ShapeType::RECTANGLE &&
                      qFuzzyCompare(loadedRect.ParallelogramAngle() + 2.0, 92.0),
                  QStringLiteral("Rectangle keeps a locked 90° angle after a JSON round trip"),
                  QStringLiteral("angle=%1").arg(loadedRect.ParallelogramAngle()));
    }

    bool shapePathsOk = true;
    for (ShapeType type : shapeTypes) {
        if (ShapeAbstractItem::PathFor(type, QRectF(0, 0, 140, 90)).isEmpty() || ShapeTypes::Name(type).isEmpty()) {
            shapePathsOk = false;
        }
    }
    ctx.Check(shapePathsOk, QStringLiteral("Every shape produces a valid path and name"));

    ctx.Check(DefaultShapeSize(ShapeType::RECTANGLE).width() == DefaultShapeSize(ShapeType::RECTANGLE).height(),
              QStringLiteral("Rectangle inserts as a square by default"),
              QStringLiteral("size=%1x%2")
                  .arg(DefaultShapeSize(ShapeType::RECTANGLE).width())
                  .arg(DefaultShapeSize(ShapeType::RECTANGLE).height()));
    ctx.Check(ShapeTypeFromString(QStringLiteral("sector")) == ShapeType::SECTOR &&
                  ShapeTypeIsFilled(ShapeType::SECTOR),
              QStringLiteral("Sector is recognized and fillable (arc moved into the curve family)"));
    {
        SectorItem sector;
        sector.SetContentSize(QSizeF(200.0, 200.0));
        sector.SetArcAngles(0.0, 90.0);
        const QPainterPath sectorPath = sector.CurrentPath(sector.ContentRect());
        // 弧线几何与椭圆共用 EllipseGeometry，纯几何可直接验证角度采样。
        const QPainterPath arcPath = EllipseGeometry(QRectF(0.0, 0.0, 200.0, 200.0)).Arc(15.0, 140.0);
        ctx.Check(!sectorPath.isEmpty() && !arcPath.isEmpty() && sectorPath.boundingRect().width() <= 202.0 &&
                      arcPath.boundingRect().width() <= 202.0,
                  QStringLiteral("Sector and arc build paths from angles; bounds follow the content rect"));
        const QRectF ovalBounds = EllipseGeometry(QRectF(0.0, 0.0, 240.0, 120.0)).Arc(0.0, 90.0).boundingRect();
        ctx.Check(qAbs(ovalBounds.width() - 120.0) < 2.0 && qAbs(ovalBounds.height() - 60.0) < 2.0,
                  QStringLiteral("Sector and arc derive from an ellipse and follow item stretching"));
        SectorItem copy;
        copy.FromJson(sector.ToJson());
        ctx.Check(copy.shapeType() == ShapeType::SECTOR && qFuzzyCompare(copy.SweepAngle() + 2.0, 92.0),
                  QStringLiteral("Sector angles persist with the canvas; the radius field is gone"));

        // 需求 6 扩展：扇形、弧线、角度线共用 SectorBase，角度语义只有一份。
        SectorBase* sectorAngles = dynamic_cast<SectorBase*>(&sector);
        sectorAngles->SetStartAngle(45.0);
        ctx.Check(sectorAngles && qFuzzyCompare(sector.StartAngle() + 2.0, 47.0) &&
                      qFuzzyCompare(sector.SweepAngle() + 2.0, 92.0),
                  QStringLiteral("Sector reads and writes its start angle through the angle attribute base"),
                  QStringLiteral("start=%1 sweep=%2").arg(sector.StartAngle()).arg(sector.SweepAngle()));
        ArcItem baseArc;
        baseArc.SetArcAngles(45.0, 0.0);
        QJsonObject arcJson = baseArc.ToJson();
        ArcItem loadedArc;
        loadedArc.FromJson(arcJson);
        ctx.Check(qFuzzyCompare(baseArc.StartAngle() + 2.0, 47.0) && qFuzzyCompare(baseArc.SweepAngle() + 2.0, 122.0) &&
                      arcJson.contains(QStringLiteral("startAngle")) &&
                      qFuzzyCompare(loadedArc.StartAngle() + 2.0, 47.0) &&
                      qFuzzyCompare(loadedArc.SweepAngle() + 2.0, 122.0),
                  QStringLiteral("Arc falls back to the angle base for sweep while staying JSON compatible"),
                  QStringLiteral("start=%1 sweep=%2").arg(loadedArc.StartAngle()).arg(loadedArc.SweepAngle()));
    }
    {
        // §D12：扇形与弧线都是“椭圆上截出的部分”，选框必须是生成它们的那个椭圆的外接框，
        // 可见轮廓的最小覆盖矩形不参与；起止角变化不影响框。
        SectorItem sector;
        sector.SetContentSize(QSizeF(200.0, 200.0));
        sector.SetArcAngles(0.0, 100.0);
        const QRectF sectorFrame = sector.FrameRect();
        const QRectF sectorContent = sector.ContentRect();
        sector.SetArcAngles(200.0, 30.0);
        const QRectF sectorFrameAfter = sector.FrameRect();

        ArcItem arc;
        arc.SetArcGeometry(QPointF(0.0, 0.0), QSizeF(200.0, 200.0), 15.0, 140.0, QColor(Qt::black), 2.0);
        const QRectF arcFrame = arc.FrameRect();
        const QSizeF arcEllipse = arc.EllipseSize();
        arc.SetArcAngles(15.0, 30.0);
        const QRectF arcFrameAfter = arc.FrameRect();

        ctx.Check(qAbs(sectorFrame.width() - sectorContent.width()) < 0.5 &&
                      qAbs(sectorFrame.height() - sectorContent.height()) < 0.5 &&
                      qAbs(arcFrame.width() - arcEllipse.width()) < 0.5 &&
                      qAbs(arcFrame.height() - arcEllipse.height()) < 0.5,
                  QStringLiteral("Sector and arc selection boxes equal the generating ellipse bounds"),
                  QStringLiteral("sector=%1x%2 content=%3x%4 arc=%5x%6 ellipse=%7x%8")
                      .arg(sectorFrame.width())
                      .arg(sectorFrame.height())
                      .arg(sectorContent.width())
                      .arg(sectorContent.height())
                      .arg(arcFrame.width())
                      .arg(arcFrame.height())
                      .arg(arcEllipse.width())
                      .arg(arcEllipse.height()));
        ctx.Check(qAbs(sectorFrame.width() - sectorFrameAfter.width()) < 0.01 &&
                      qAbs(sectorFrame.height() - sectorFrameAfter.height()) < 0.01 &&
                      qAbs(arcFrame.width() - arcFrameAfter.width()) < 0.01 &&
                      qAbs(arcFrame.height() - arcFrameAfter.height()) < 0.01,
                  QStringLiteral("Changing start or end angle keeps the sector/arc selection box"),
                  QStringLiteral("sector=%1x%2→%3x%4 arc=%5x%6→%7x%8")
                      .arg(sectorFrame.width())
                      .arg(sectorFrame.height())
                      .arg(sectorFrameAfter.width())
                      .arg(sectorFrameAfter.height())
                      .arg(arcFrame.width())
                      .arg(arcFrame.height())
                      .arg(arcFrameAfter.width())
                      .arg(arcFrameAfter.height()));
        const QRectF arcFrameNow = arc.FrameRect();
        ctx.Check(QLineF(arc.RotationOrigin(), arcFrameNow.center()).length() < 0.01,
                  QStringLiteral("Arc rotates around the ellipse center"),
                  QStringLiteral("origin=%1,%2 frameCenter=%3,%4")
                      .arg(arc.RotationOrigin().x())
                      .arg(arc.RotationOrigin().y())
                      .arg(arcFrameNow.center().x())
                      .arg(arcFrameNow.center().y()));
    }
    {
        // §D10：简化按“用户看到的尺寸”算容差，并且不把用户调过的尺寸重置回 1:1。
        CurveItem curve;
        QVector<QPointF> points;
        for (int i = 0; i < 60; ++i) {
            points.append(QPointF(i * 6.0, (i % 2 == 0 ? 4.0 : -4.0) + i * 0.2));
        }
        curve.SetStrokePoints(points, QColor(Qt::black), 2.0, 0.0, false);
        const QSizeF sizeBefore = curve.ContentSize();
        const QPointF posBefore = curve.pos();
        const QVector<QPointF> knotsBefore = curve.StrokePoints();
        const QSizeF scaled(sizeBefore.width() * 0.25, sizeBefore.height() * 0.25);
        curve.SetContentSize(scaled);

        const bool changed = curve.SimplifyCurve(6.0);
        const QSizeF sizeAfter = curve.ContentSize();
        ctx.Check(changed && sizeAfter.width() < sizeBefore.width() * 0.45 &&
                      sizeAfter.height() < sizeBefore.height() * 0.45 && qAbs(curve.pos().x() - posBefore.x()) < 40.0 &&
                      qAbs(curve.pos().y() - posBefore.y()) < 40.0 && curve.StrokePoints().size() < knotsBefore.size(),
                  QStringLiteral("Simplified curve samples the scaled result and keeps the user size"),
                  QStringLiteral("changed=%1 size=%2x%3 before=%4x%5 knots=%6→%7 pos=%8,%9→%10,%11")
                      .arg(changed)
                      .arg(sizeAfter.width())
                      .arg(sizeAfter.height())
                      .arg(sizeBefore.width())
                      .arg(sizeBefore.height())
                      .arg(knotsBefore.size())
                      .arg(curve.StrokePoints().size())
                      .arg(posBefore.x())
                      .arg(posBefore.y())
                      .arg(curve.pos().x())
                      .arg(curve.pos().y()));
    }
    {
        // §D11：描线族的 shape() 必须并入手柄命中区，否则旋转钮、弧线端点这些
        // 落在描线之外的句柄点不到（曲线旋转钮失效的根因）。
        ArcItem* arc = new ArcItem;
        arc->SetArcGeometry(QPointF(0.0, 0.0), QSizeF(200.0, 200.0), 20.0, 100.0, QColor(Qt::black), 2.0);
        CanvasScene scene;
        QUndoStack undo;
        scene.SetUndoStack(&undo);
        // 编辑模式下图元才可编辑，选中态才会带上手柄命中区。
        scene.SetMode(ToolMode::EDIT);
        scene.AddItemsWithUndo({arc}, QStringLiteral("Add arc"));
        arc->setFlag(QGraphicsItem::ItemIsSelectable, true);
        arc->setSelected(true);
        const QPointF rotationKnob = arc->HandleCenter(CanvasItem::ROTATION);
        const HandleSpecList endpoints = arc->CustomHandles();
        const QPointF firstEndpoint = endpoints.isEmpty() ? QPointF() : endpoints.constFirst().position;
        const QPainterPath hitShape = arc->shape();
        ctx.Check(!rotationKnob.isNull() && hitShape.contains(rotationKnob) && !firstEndpoint.isNull() &&
                      hitShape.contains(firstEndpoint),
                  QStringLiteral("Stroke-family rotation knob and custom endpoints are part of the hit shape"),
                  QStringLiteral("rot=%1,%2 in=%3 endpoint=%4,%5 in=%6")
                      .arg(rotationKnob.x())
                      .arg(rotationKnob.y())
                      .arg(hitShape.contains(rotationKnob))
                      .arg(firstEndpoint.x())
                      .arg(firstEndpoint.y())
                      .arg(hitShape.contains(firstEndpoint)));
    }
    {
        // §3.3 弧端点手柄：扇形两端各一个端点手柄；拖起始端固定结束端、拖结束端固定起始端，
        // 只改 start / sweep（中心与半轴不动），一次拖拽只落一条属性撤销记录。
        SectorItem* sector = new SectorItem;
        sector->SetContentSize(QSizeF(200.0, 200.0));
        sector->SetArcAngles(0.0, 90.0);
        CanvasScene scene;
        QUndoStack undo;
        scene.SetUndoStack(&undo);
        scene.AddItemsWithUndo({sector}, QStringLiteral("Add sector"));
        const QRectF frameBefore = sector->Frame();
        const HandleSpecList sectorSpecs = sector->CustomHandles();
        const bool sectorSpecsOk = sectorSpecs.size() == 2 && sectorSpecs.at(0).id == CanvasItem::CUSTOM_0 &&
                                   sectorSpecs.at(1).id == CanvasItem::CUSTOM_1 &&
                                   sectorSpecs.at(0).behavior == HandleBehavior::ARC_ENDPOINT &&
                                   sectorSpecs.at(1).behavior == HandleBehavior::ARC_ENDPOINT;
        const QPointF startHandle = sectorSpecs.isEmpty() ? QPointF() : sectorSpecs.constFirst().position;
        const QPointF expectedStart = EllipseGeometry::PointOnFrame(frameBefore, 0.0);
        ctx.Check(sectorSpecsOk && QLineF(startHandle, expectedStart).length() < 0.01,
                  QStringLiteral("Sector exposes start and end arc endpoint handles"),
                  QStringLiteral("count=%1 start=%2,%3 expected=%4,%5")
                      .arg(sectorSpecs.size())
                      .arg(startHandle.x())
                      .arg(startHandle.y())
                      .arg(expectedStart.x())
                      .arg(expectedStart.y()));

        // 拖结束端 90°→45°：起始端仍钉在 0°，扫过角收窄到 45°。
        CanvasItemInteraction endDrag(sector);
        const QPointF endTarget = sector->mapToScene(EllipseGeometry::PointOnFrame(frameBefore, 45.0));
        endDrag.BeginResize(CanvasItem::CUSTOM_1, sector->mapToScene(EllipseGeometry::PointOnFrame(frameBefore, 90.0)));
        endDrag.ApplyResize(endTarget, Qt::NoModifier);
        endDrag.FinishInteraction();
        const QRectF frameAfterEnd = sector->Frame();
        ctx.Check(qAbs(sector->StartAngle()) < 0.5 && qAbs(sector->SweepAngle() - 45.0) < 0.5 &&
                      QLineF(frameAfterEnd.center(), frameBefore.center()).length() < 0.5 &&
                      qAbs(frameAfterEnd.width() - frameBefore.width()) < 0.5 &&
                      qAbs(frameAfterEnd.height() - frameBefore.height()) < 0.5 && undo.count() == 2,
                  QStringLiteral("Dragging the sector end handle pins the start and only changes sweep"),
                  QStringLiteral("start=%1 sweep=%2 frame=%3x%4 undo=%5")
                      .arg(sector->StartAngle())
                      .arg(sector->SweepAngle())
                      .arg(frameAfterEnd.width())
                      .arg(frameAfterEnd.height())
                      .arg(undo.count()));

        // 拖起始端 0°→-45°：结束端仍钉在 45°，扫过角重新张开。
        CanvasItemInteraction startDrag(sector);
        startDrag.BeginResize(CanvasItem::CUSTOM_0,
                              sector->mapToScene(EllipseGeometry::PointOnFrame(frameAfterEnd, 0.0)));
        startDrag.ApplyResize(sector->mapToScene(EllipseGeometry::PointOnFrame(frameAfterEnd, -45.0)), Qt::NoModifier);
        ctx.Check(qAbs(sector->StartAngle() + 45.0) < 0.5 &&
                      qAbs(sector->StartAngle() + sector->SweepAngle() - 45.0) < 0.5,
                  QStringLiteral("Dragging the sector start handle pins the end"),
                  QStringLiteral("start=%1 sweep=%2 end=%3")
                      .arg(sector->StartAngle())
                      .arg(sector->SweepAngle())
                      .arg(sector->StartAngle() + sector->SweepAngle()));
        startDrag.FinishInteraction();
        undo.undo();
        ctx.Check(qAbs(sector->StartAngle()) < 0.5 && qAbs(sector->SweepAngle() - 45.0) < 0.5,
                  QStringLiteral("Undo restores start angle and sweep after an arc endpoint drag"),
                  QStringLiteral("start=%1 sweep=%2").arg(sector->StartAngle()).arg(sector->SweepAngle()));

        // 端点拖到与另一端重合：至少留 1°，不能出现 0° 的“空扇形”。
        CanvasItemInteraction overlapDrag(sector);
        overlapDrag.BeginResize(CanvasItem::CUSTOM_1,
                                sector->mapToScene(EllipseGeometry::PointOnFrame(sector->Frame(), 45.0)));
        overlapDrag.ApplyResize(sector->mapToScene(EllipseGeometry::PointOnFrame(sector->Frame(), 0.0)),
                                Qt::NoModifier);
        ctx.Check(qAbs(sector->SweepAngle() - 1.0) < 0.5,
                  QStringLiteral("Coincident arc endpoints keep a 1° minimum sweep"),
                  QStringLiteral("sweep=%1").arg(sector->SweepAngle()));
        overlapDrag.FinishInteraction();
    }
    {
        // 弧线端点手柄：位置取椭圆外接框上的角度点，拖动只改角度、椭圆尺寸不变。
        ArcItem arc;
        arc.SetArcGeometry(QPointF(10.0, 20.0), QSizeF(200.0, 100.0), 15.0, 140.0, QColor(Qt::black), 2.0);
        const QSizeF ellipseBefore = arc.EllipseSize();
        const QRectF arcFrame = arc.Frame();
        const HandleSpecList arcSpecs = arc.CustomHandles();
        ctx.Check(arcSpecs.size() == 2 && arcSpecs.at(0).id == CanvasItem::CUSTOM_0 &&
                      arcSpecs.at(1).id == CanvasItem::CUSTOM_1 &&
                      arcSpecs.at(0).behavior == HandleBehavior::ARC_ENDPOINT &&
                      arcSpecs.at(1).behavior == HandleBehavior::ARC_ENDPOINT,
                  QStringLiteral("Arc exposes start and end arc endpoint handles"),
                  QStringLiteral("count=%1").arg(arcSpecs.size()));
        CanvasItemInteraction arcDrag(&arc);
        arcDrag.BeginResize(CanvasItem::CUSTOM_1,
                            arc.mapToScene(arcSpecs.isEmpty() ? QPointF() : arcSpecs.at(1).position));
        // 结束端从 155° 拖到 100°：起始角 15° 钉住，扫过角变 85°。
        const QPointF arcTarget = EllipseGeometry::PointOnFrame(arcFrame, 100.0);
        arcDrag.ApplyResize(arcTarget, Qt::NoModifier);
        const QSizeF ellipseAfter = arc.EllipseSize();
        ctx.Check(qAbs(arc.StartAngle() - 15.0) < 0.5 && qAbs(arc.SweepAngle() - 85.0) < 0.5 &&
                      qAbs(ellipseAfter.width() - ellipseBefore.width()) < 3.0 &&
                      qAbs(ellipseAfter.height() - ellipseBefore.height()) < 3.0,
                  QStringLiteral("Dragging the arc end handle only changes sweep; bounds stay put"),
                  QStringLiteral("start=%1 sweep=%2 ellipse=%3x%4->%5x%6")
                      .arg(arc.StartAngle())
                      .arg(arc.SweepAngle())
                      .arg(ellipseBefore.width())
                      .arg(ellipseBefore.height())
                      .arg(ellipseAfter.width())
                      .arg(ellipseAfter.height()));
        arcDrag.FinishInteraction();
    }
    {
        // P3：弧角 / 正弦参数只按属性表暴露，普通描线不再带任何参数能力位。
        ArcItem arc;
        SineItem sine;
        StraightLineItem line;
        BraceItem brace;
        const bool arcOk = arc.Properties().Contains(ItemProperty::START_ANGLE) &&
                           arc.Properties().Contains(ItemProperty::SWEEP_ANGLE) &&
                           !arc.Properties().Contains(ItemProperty::SINE_CYCLES);
        const bool sineOk = sine.Properties().Contains(ItemProperty::SINE_CYCLES) &&
                            sine.Properties().Contains(ItemProperty::SINE_AMPLITUDE) &&
                            !sine.Properties().Contains(ItemProperty::START_ANGLE);
        const bool plainOk = !line.Properties().Contains(ItemProperty::START_ANGLE) &&
                             !line.Properties().Contains(ItemProperty::SWEEP_ANGLE) &&
                             !line.Properties().Contains(ItemProperty::SINE_CYCLES) &&
                             !brace.Properties().Contains(ItemProperty::SINE_AMPLITUDE);
        ctx.Check(arcOk && sineOk && plainOk,
                  QStringLiteral("Arc angle and sine parameters live in the property table; plain strokes have none"),
                  QStringLiteral("arc=%1 sine=%2 plain=%3").arg(arcOk).arg(sineOk).arg(plainOk));

        // 曲线简化只属于手绘曲线：直线即便有多个节点也不进入简化流程。
        CanvasScene smoothScene;
        smoothScene.SetMode(ToolMode::EDIT);
        QUndoStack smoothUndo;
        smoothScene.SetUndoStack(&smoothUndo);
        auto* straight = new StraightLineItem;
        straight->SetEndpoints(QPointF(10.0, 10.0), QPointF(90.0, 60.0), QColor(Qt::black), 3.0);
        smoothScene.AttachItem(straight);
        straight->setSelected(true);
        ctx.Check(!smoothScene.CanSmoothSelectedStrokes() && smoothScene.SmoothSelectedStrokes(4.0) == 0 &&
                      smoothUndo.count() == 0,
                  QStringLiteral("Lines are not simplifiable; only simplifiable curves enter the path"),
                  QStringLiteral("can=%1 changed=%2 undo=%3")
                      .arg(smoothScene.CanSmoothSelectedStrokes())
                      .arg(smoothScene.SmoothSelectedStrokes(4.0))
                      .arg(smoothUndo.count()));
    }
    {
        // 直线选中只留两端点方块：外接框、八个缩放手柄与旋转手柄都不画，也不参与命中。
        CanvasScene handleScene;
        handleScene.SetMode(ToolMode::EDIT);
        auto* handleLine = new StraightLineItem;
        handleLine->SetEndpoints(QPointF(10.0, 10.0), QPointF(90.0, 60.0), QColor(Qt::black), 3.0);
        handleScene.AttachItem(handleLine);
        handleLine->setSelected(true);
        CanvasItemHandles handles(handleLine);
        const QRectF handleFrame = handleLine->FrameRect();
        const QPointF frameCorner(handleFrame.right(), handleFrame.top());
        const bool frameGone = !handleLine->HasSelectionFrame() &&
                               handles.HitAt(frameCorner) == CanvasItem::NO_HANDLE &&
                               handles.HitAt(handles.Center(CanvasItem::ROTATION)) == CanvasItem::NO_HANDLE;
        const QPointF startCenter = handles.Center(CanvasItem::CUSTOM_0);
        const QPointF endCenter = handles.Center(CanvasItem::CUSTOM_1);
        const bool endpointsKept =
            handles.HitAt(startCenter) == CanvasItem::CUSTOM_0 && handles.HitAt(endCenter) == CanvasItem::CUSTOM_1;
        ctx.Check(frameGone && endpointsKept, QStringLiteral("Selected line hits only through its endpoint handles"),
                  QStringLiteral("frame=%1 corner=%2 rotation=%3 start=%4 end=%5")
                      .arg(frameGone)
                      .arg(handles.HitAt(frameCorner))
                      .arg(handles.HitAt(handles.Center(CanvasItem::ROTATION)))
                      .arg(handles.HitAt(startCenter))
                      .arg(handles.HitAt(endCenter)));

        // 面板角度就是直线走向：斜线读出角度，按绝对角度写回后端点跟着转正 / 转斜。
        StraightLineItem angleLine;
        angleLine.SetEndpoints(QPointF(0.0, 0.0), QPointF(80.0, 50.0), QColor(Qt::black), 2.0);
        const qreal slanted = angleLine.DisplayRotationAngle();
        const qreal slantedProperty = angleLine.PropertyValue(ItemProperty::ROTATION).toDouble();
        angleLine.SetPropertyValue(ItemProperty::ROTATION, 0.0);
        const QVector<QPointF> levelKnots = angleLine.StrokePoints();
        const QPointF levelStart = angleLine.mapToScene(levelKnots.constFirst());
        const QPointF levelEnd = angleLine.mapToScene(levelKnots.constLast());
        const bool leveled =
            qAbs(angleLine.DisplayRotationAngle()) < 0.02 && qAbs(levelStart.y() - levelEnd.y()) < 0.02;
        angleLine.SetPropertyValue(ItemProperty::ROTATION, 45.0);
        const QVector<QPointF> tiltedKnots = angleLine.StrokePoints();
        const QPointF tiltedStart = angleLine.mapToScene(tiltedKnots.constFirst());
        const QPointF tiltedEnd = angleLine.mapToScene(tiltedKnots.constLast());
        const qreal tiltedDirection =
            qRadiansToDegrees(qAtan2(tiltedEnd.y() - tiltedStart.y(), tiltedEnd.x() - tiltedStart.x()));
        const bool tilted = qAbs(angleLine.DisplayRotationAngle() - 45.0) < 0.02 && qAbs(tiltedDirection - 45.0) < 0.02;
        ctx.Check(qAbs(slanted - 32.0) < 0.5 && qAbs(slantedProperty - slanted) < 0.01 && leveled && tilted,
                  QStringLiteral("Panel angle follows a slanted line; setting it rotates by the absolute angle"),
                  QStringLiteral("slanted=%1 property=%2 leveled=%3 tilted=%4 direction=%5")
                      .arg(slanted)
                      .arg(slantedProperty)
                      .arg(leveled)
                      .arg(tilted)
                      .arg(tiltedDirection));
    }
    {
        // P4：文字属性只按属性表暴露（TEXT_CONTENT / TEXT_COLOR / TEXT_FONT），
        // 非文字图元不带这些行；写入正文后自然尺寸随之重算。
        TextItem text;
        RectangleItem rect;
        const ItemPropertySet textProperties = text.Properties();
        const bool textOk = textProperties.Contains(ItemProperty::TEXT_CONTENT) &&
                            textProperties.Contains(ItemProperty::TEXT_COLOR) &&
                            textProperties.Contains(ItemProperty::TEXT_FONT) &&
                            text.PropertyValue(ItemProperty::TEXT_COLOR).value<QColor>().isValid();
        const bool plainOk = !rect.Properties().Contains(ItemProperty::TEXT_CONTENT) &&
                             !rect.Properties().Contains(ItemProperty::TEXT_COLOR) &&
                             !rect.Properties().Contains(ItemProperty::TEXT_FONT);
        ctx.Check(textOk && plainOk,
                  QStringLiteral("Text properties live in the property table; non-text items have none"),
                  QStringLiteral("text=%1 plain=%2").arg(textOk).arg(plainOk));

        text.SetPropertyValue(ItemProperty::TEXT_COLOR, QColor(QStringLiteral("#EF4444")));
        text.SetPropertyValue(ItemProperty::TEXT_CONTENT, QStringLiteral("attribute protocol text"));
        ctx.Check(text.PropertyValue(ItemProperty::TEXT_COLOR).value<QColor>() == QColor(QStringLiteral("#EF4444")) &&
                      text.PropertyValue(ItemProperty::TEXT_CONTENT).toString() ==
                          QStringLiteral("attribute protocol text") &&
                      text.ContentSize() ==
                          TextItem::Measure(QStringLiteral("attribute protocol text"),
                                            text.PropertyValue(ItemProperty::TEXT_FONT).value<QFont>()),
                  QStringLiteral("Text content and color write through the property protocol and re-measure"),
                  QStringLiteral("size=%1x%2").arg(text.ContentSize().width()).arg(text.ContentSize().height()));
    }
    {
        // §3.4 中心点派生属性：对称图形上报 CENTER，写回只平移位置。
        RectangleItem rectangle;
        rectangle.SetContentSize(QSizeF(200.0, 100.0));
        rectangle.setPos(QPointF(100.0, 80.0));
        const bool rectangleHasCenter = rectangle.Properties().Contains(ItemProperty::CENTER);
        const QPointF rectangleCenter = rectangle.PropertyValue(ItemProperty::CENTER).toPointF();
        EllipseItem ellipse;
        ellipse.SetContentSize(QSizeF(160.0, 80.0));
        ellipse.setPos(QPointF(40.0, 60.0));
        TriangleItem triangle;
        TextItem text;
        ctx.Check(rectangleHasCenter && ellipse.Properties().Contains(ItemProperty::CENTER) &&
                      !triangle.Properties().Contains(ItemProperty::CENTER) &&
                      !text.Properties().Contains(ItemProperty::CENTER),
                  QStringLiteral("Only symmetric shapes report a center point"));
        ctx.Check(qAbs(rectangleCenter.x() - 200.0) < 0.01 && qAbs(rectangleCenter.y() - 130.0) < 0.01,
                  QStringLiteral("Rectangle center is the content rect center"),
                  QStringLiteral("%1,%2").arg(rectangleCenter.x()).arg(rectangleCenter.y()));

        const QSizeF sizeBefore = rectangle.ContentSize();
        rectangle.SetPropertyValue(ItemProperty::CENTER, QPointF(300.0, 200.0));
        const QPointF centerAfter = rectangle.CenterScenePoint();
        ctx.Check(qAbs(centerAfter.x() - 300.0) < 0.01 && qAbs(centerAfter.y() - 200.0) < 0.01 &&
                      rectangle.ContentSize() == sizeBefore,
                  QStringLiteral("Setting the center only translates the item"),
                  QStringLiteral("pos=%1,%2").arg(rectangle.pos().x()).arg(rectangle.pos().y()));
    }
    {
        // §3.1 三角形自由缩放：尺寸按输入直接生效，A 不变，B 按新框宽高反算。
        TriangleItem triangle;
        triangle.SetContentSize(QSizeF(120.0, 90.0));
        const qreal angleA = triangle.BottomAngle1();
        const qreal cotA = 1.0 / qTan(qDegreesToRadians(angleA));
        triangle.SetContentSize(QSizeF(160.0, 90.0));
        const QSizeF size = triangle.ContentSize();
        const qreal expectedB = qRadiansToDegrees(qAtan2(1.0, 160.0 / 90.0 - cotA));
        ctx.Check(qAbs(size.width() - 160.0) < 0.01 && qAbs(size.height() - 90.0) < 0.01 &&
                      qAbs(triangle.BottomAngle1() - angleA) < 0.05 && qAbs(triangle.BottomAngle2() - expectedB) < 0.05,
                  QStringLiteral("Triangle keeps height and angle A while B is derived when width changes"),
                  QStringLiteral("size=%1x%2 angles=%3/%4 expectedB=%5")
                      .arg(size.width())
                      .arg(size.height())
                      .arg(triangle.BottomAngle1())
                      .arg(triangle.BottomAngle2())
                      .arg(expectedB));
    }
    {
        // §3.1 三角形拖包围框：四角 / 边走通用自由缩放，A 不变、B 反算，对面边钉住。
        TriangleItem triangle;
        triangle.setPos(QPointF(60.0, 40.0));
        triangle.SetContentSize(QSizeF(120.0, 90.0));
        const qreal angle1Before = triangle.BottomAngle1();
        const qreal cot1 = 1.0 / qTan(qDegreesToRadians(angle1Before));

        // 拖底边：高度是输入，宽度不变，A 不变，B 按新宽高反算。
        CanvasItemInteraction bottomDrag(&triangle);
        bottomDrag.BeginResize(CanvasItem::BOTTOM, triangle.pos() + QPointF(60.0, 90.0));
        bottomDrag.ApplyResize(triangle.pos() + QPointF(60.0, 120.0), Qt::NoModifier);
        const qreal bottomExpectedB = qRadiansToDegrees(qAtan2(1.0, 120.0 / 120.0 - cot1));
        ctx.Check(qAbs(triangle.ContentSize().width() - 120.0) < 0.01 &&
                      qAbs(triangle.ContentSize().height() - 120.0) < 0.01 &&
                      qAbs(triangle.BottomAngle1() - angle1Before) < 0.05 &&
                      qAbs(triangle.BottomAngle2() - bottomExpectedB) < 0.05,
                  QStringLiteral("Dragging the triangle base keeps width and A, derives B"),
                  QStringLiteral("size=%1x%2 angles=%3/%4 expectedB=%5")
                      .arg(triangle.ContentSize().width())
                      .arg(triangle.ContentSize().height())
                      .arg(triangle.BottomAngle1())
                      .arg(triangle.BottomAngle2())
                      .arg(bottomExpectedB));

        // 拖上边：底边钉住，高度是输入，宽度不变。
        TriangleItem topTriangle;
        topTriangle.setPos(QPointF(60.0, 40.0));
        topTriangle.SetContentSize(QSizeF(120.0, 90.0));
        const qreal topA1 = topTriangle.BottomAngle1();
        const QPointF topBaseMidBefore = topTriangle.pos() + QPointF(60.0, 90.0);
        CanvasItemInteraction topDrag(&topTriangle);
        topDrag.BeginResize(CanvasItem::TOP, topTriangle.pos() + QPointF(60.0, 0.0));
        topDrag.ApplyResize(topTriangle.pos() + QPointF(60.0, -30.0), Qt::NoModifier);
        const QPointF topBaseMidAfter =
            topTriangle.pos() + QPointF(topTriangle.ContentSize().width() / 2.0, topTriangle.ContentSize().height());
        ctx.Check(qAbs(topBaseMidAfter.x() - topBaseMidBefore.x()) < 0.5 &&
                      qAbs(topBaseMidAfter.y() - topBaseMidBefore.y()) < 0.5 &&
                      qAbs(topTriangle.ContentSize().width() - 120.0) < 0.01 &&
                      qAbs(topTriangle.ContentSize().height() - 120.0) < 0.01 &&
                      qAbs(topTriangle.BottomAngle1() - topA1) < 0.05,
                  QStringLiteral("Dragging the triangle top edge pins the base midpoint"),
                  QStringLiteral("baseMid=%1,%2->%3,%4 size=%5x%6")
                      .arg(topBaseMidBefore.x())
                      .arg(topBaseMidBefore.y())
                      .arg(topBaseMidAfter.x())
                      .arg(topBaseMidAfter.y())
                      .arg(topTriangle.ContentSize().width())
                      .arg(topTriangle.ContentSize().height()));

        // 拖左上角：右下角钉住，宽高自由变化（宽高比不再保持），A 不变、B 反算。
        TriangleItem cornerTriangle;
        cornerTriangle.setPos(QPointF(60.0, 40.0));
        cornerTriangle.SetContentSize(QSizeF(120.0, 90.0));
        const qreal cornerA1 = cornerTriangle.BottomAngle1();
        const QPointF cornerBefore(180.0, 130.0);
        CanvasItemInteraction cornerDrag(&cornerTriangle);
        cornerDrag.BeginResize(CanvasItem::TOP_LEFT, cornerTriangle.pos());
        cornerDrag.ApplyResize(cornerTriangle.pos() + QPointF(-20.0, -20.0), Qt::NoModifier);
        const QPointF cornerAfter =
            cornerTriangle.pos() + QPointF(cornerTriangle.ContentSize().width(), cornerTriangle.ContentSize().height());
        const qreal cornerExpectedB =
            qRadiansToDegrees(qAtan2(1.0, 140.0 / 110.0 - 1.0 / qTan(qDegreesToRadians(cornerA1))));
        ctx.Check(qAbs(cornerAfter.x() - cornerBefore.x()) < 0.5 && qAbs(cornerAfter.y() - cornerBefore.y()) < 0.5 &&
                      qAbs(cornerTriangle.ContentSize().width() - 140.0) < 0.01 &&
                      qAbs(cornerTriangle.ContentSize().height() - 110.0) < 0.01 &&
                      qAbs(cornerTriangle.BottomAngle1() - cornerA1) < 0.05 &&
                      qAbs(cornerTriangle.BottomAngle2() - cornerExpectedB) < 0.05,
                  QStringLiteral("Dragging the top-left corner pins the bottom-right and derives B"),
                  QStringLiteral("corner=%1,%2->%3,%4 size=%5x%6 angles=%7/%8 expectedB=%9")
                      .arg(cornerBefore.x())
                      .arg(cornerBefore.y())
                      .arg(cornerAfter.x())
                      .arg(cornerAfter.y())
                      .arg(cornerTriangle.ContentSize().width())
                      .arg(cornerTriangle.ContentSize().height())
                      .arg(cornerTriangle.BottomAngle1())
                      .arg(cornerTriangle.BottomAngle2())
                      .arg(cornerExpectedB));
    }
    {
        // 钝角三角形：拖顶点越过 A/B 的垂线后，底角可大于 90°，底边两端在场景中不动。
        TriangleItem triangle;
        triangle.setPos(QPointF(50.0, 50.0));
        triangle.SetContentSize(QSizeF(128.0, 111.0));
        const QPointF aBefore = triangle.mapToScene(triangle.triangleVertex(ShapeAbstractItem::TriangleVertex::A));
        const QPointF bBefore = triangle.mapToScene(triangle.triangleVertex(ShapeAbstractItem::TriangleVertex::B));
        const qreal height =
            qAbs(aBefore.y() - triangle.mapToScene(triangle.triangleVertex(ShapeAbstractItem::TriangleVertex::C)).y());
        CanvasItemInteraction apexDrag(&triangle);
        apexDrag.BeginResize(CanvasItem::CUSTOM_0,
                             triangle.mapToScene(triangle.triangleVertex(ShapeAbstractItem::TriangleVertex::C)));
        apexDrag.ApplyResize(aBefore + QPointF(-30.0, -height), Qt::NoModifier);
        const QPointF aAfter = triangle.mapToScene(triangle.triangleVertex(ShapeAbstractItem::TriangleVertex::A));
        const QPointF bAfter = triangle.mapToScene(triangle.triangleVertex(ShapeAbstractItem::TriangleVertex::B));
        ctx.Check(triangle.BottomAngle1() > 90.0 && triangle.BottomAngle1() < 175.0 &&
                      triangle.BottomAngle1() + triangle.BottomAngle2() <= 175.01 &&
                      QLineF(aAfter, aBefore).length() < 0.5 && QLineF(bAfter, bBefore).length() < 0.5 &&
                      triangle.AngleReadoutVisible(),
                  QStringLiteral("Triangle apex drag passes the perpendicular, keeps A/B and shows the readout"),
                  QStringLiteral("angles=%1/%2 A=%3,%4->%5,%6 B=%7,%8->%9,%10")
                      .arg(triangle.BottomAngle1())
                      .arg(triangle.BottomAngle2())
                      .arg(aBefore.x())
                      .arg(aBefore.y())
                      .arg(aAfter.x())
                      .arg(aAfter.y())
                      .arg(bBefore.x())
                      .arg(bBefore.y())
                      .arg(bAfter.x())
                      .arg(bAfter.y()));
        apexDrag.FinishInteraction();
        ctx.Check(!triangle.AngleReadoutVisible(),
                  QStringLiteral("Releasing the apex hides the triangle base-angle readout"));

        TriangleItem clampedTriangle;
        clampedTriangle.SetTriangleAngles(1.0, 179.0);
        ctx.Check(
            qAbs(clampedTriangle.BottomAngle1() - 5.0) < 0.01 && qAbs(clampedTriangle.BottomAngle2() - 170.0) < 0.01,
            QStringLiteral("Triangle angles clamp to 5° minimum and 175° summed base angles"),
            QStringLiteral("angles=%1/%2").arg(clampedTriangle.BottomAngle1()).arg(clampedTriangle.BottomAngle2()));
    }
    {
        // 三角形与平行四边形 / 菱形同一口径：旋钮贴着底角 A 的顶点在内侧平分线上，
        // 不再顶在顶点 C 处，也不再和角落缩放手柄抢位置。
        TriangleItem rightTriangle;
        rightTriangle.SetTriangleAngles(90.0, 45.0);
        const HandleSpecList apexSpecs = rightTriangle.CustomHandles();
        const bool apexOk = apexSpecs.size() == 1 && apexSpecs.constFirst().id == CanvasItem::CUSTOM_0 &&
                            apexSpecs.constFirst().behavior == HandleBehavior::ANGLE;
        const QPointF apexCenter = apexOk ? apexSpecs.constFirst().position : QPointF();
        const QPointF vertexA = rightTriangle.triangleVertex(ShapeAbstractItem::TriangleVertex::A);
        ctx.Check(apexOk && qAbs(QLineF(vertexA, apexCenter).length() - VertexAngleKnob::GapPixels()) < 0.5 &&
                      apexCenter.x() > rightTriangle.ContentRect().left() + 12.0 &&
                      apexCenter.y() < rightTriangle.ContentRect().bottom() - 12.0,
                  QStringLiteral("Triangle base-angle knob sits at the bottom-left vertex at a fixed offset"),
                  QStringLiteral("knob=%1,%2 vertexA=%3,%4 gap=%5")
                      .arg(apexCenter.x())
                      .arg(apexCenter.y())
                      .arg(vertexA.x())
                      .arg(vertexA.y())
                      .arg(QLineF(vertexA, apexCenter).length()));
    }
    {
        // B1：读数底片吊在底角顶点下方，命中区按屏幕尺寸保持稳定，三角形 A 角用水平双箭头。
        CanvasScene scene;
        scene.SetMode(ToolMode::EDIT);
        CanvasView view(&scene);
        view.resize(480, 360);
        TriangleItem triangle;
        scene.AttachItem(&triangle);
        triangle.setSelected(true);

        CanvasItemHandles handles(&triangle);
        const HandleSpecList specs = triangle.CustomHandles();
        const bool apexSpecOk = specs.size() == 1 && specs.constFirst().cursor == Qt::SizeHorCursor &&
                                qFuzzyCompare(specs.constFirst().hitPadding + 1.0, 17.0);
        const QPointF apex = apexSpecOk ? specs.constFirst().position : QPointF();
        const int hitAt100 = handles.HitAt(apex);
        const int hitCorner = handles.HitAt(triangle.triangleVertex(ShapeAbstractItem::TriangleVertex::A));
        view.setTransform(QTransform::fromScale(0.25, 0.25));
        const HandleSpecList scaledSpecs = triangle.CustomHandles();
        const QPointF scaledApex = scaledSpecs.isEmpty() ? QPointF() : scaledSpecs.constFirst().position;
        const int hitAt25 = handles.HitAt(scaledApex);
        const bool expandedAt25 = handles.HitRect(CanvasItem::CUSTOM_0).contains(scaledApex + QPointF(0.0, 44.0));
        ctx.Check(apexSpecOk && hitAt100 == CanvasItem::CUSTOM_0 && hitCorner == CanvasItem::BOTTOM_LEFT &&
                      hitAt25 == CanvasItem::CUSTOM_0 && expandedAt25,
                  QStringLiteral("Triangle knob is a horizontal double arrow with stable hits at 25% zoom"),
                  QStringLiteral("cursor=%1 padding=%2 hit100=%3 hitCorner=%4 hit25=%5 scale=%6 apex=%7,%8 editable=%9 "
                                 "selected=%10 rect=%11,%12,%13,%14")
                      .arg(static_cast<int>(specs.isEmpty() ? Qt::ArrowCursor : specs.constFirst().cursor))
                      .arg(specs.isEmpty() ? -1.0 : specs.constFirst().hitPadding)
                      .arg(hitAt100)
                      .arg(hitCorner)
                      .arg(hitAt25)
                      .arg(view.transform().m11())
                      .arg(scaledApex.x())
                      .arg(scaledApex.y())
                      .arg(triangle.IsEditable())
                      .arg(triangle.isSelected())
                      .arg(handles.HitRect(CanvasItem::CUSTOM_0).left())
                      .arg(handles.HitRect(CanvasItem::CUSTOM_0).top())
                      .arg(handles.HitRect(CanvasItem::CUSTOM_0).width())
                      .arg(handles.HitRect(CanvasItem::CUSTOM_0).height()));

        triangle.SetAngleReadoutVisible(true);
        const QRectF content = triangle.ContentRect();
        const QRectF bounds = triangle.boundingRect();
        ctx.Check(bounds.bottom() > content.bottom() + 20.0 && bounds.contains(triangle.shape().boundingRect()),
                  QStringLiteral("At 25% zoom the readout stays inside the bounds and off the base edge"),
                  QStringLiteral("contentBottom=%1 boundsBottom=%2").arg(content.bottom()).arg(bounds.bottom()));
        triangle.SetAngleReadoutVisible(false);
    }
    {
        // 三角形与平行四边形同一套拖拽：绕左下顶点把指针抬起 15°，A 就变 15°；
        // 底边与 A 点不动（B 由底边 / 高度反算），读数底片挂在 A、B 顶点下方。
        TriangleItem triangle;
        triangle.setPos(QPointF(20.0, 30.0));
        CanvasItemInteraction drag(&triangle);
        const HandleSpecList specs = triangle.CustomHandles();
        const QPointF knobScene = triangle.mapToScene(specs.constFirst().position);
        const QPointF pivot = triangle.mapToScene(triangle.triangleVertex(ShapeAbstractItem::TriangleVertex::A));
        const QPointF bBefore = triangle.mapToScene(triangle.triangleVertex(ShapeAbstractItem::TriangleVertex::B));
        const qreal radius = QLineF(pivot, knobScene).length();
        const qreal pointerStart = qRadiansToDegrees(qAtan2(pivot.y() - knobScene.y(), knobScene.x() - pivot.x()));
        const qreal pointerTarget = pointerStart + 15.0;
        drag.BeginResize(CanvasItem::CUSTOM_0, knobScene);
        drag.ApplyResize(pivot + QPointF(radius * qCos(qDegreesToRadians(pointerTarget)),
                                         -radius * qSin(qDegreesToRadians(pointerTarget))),
                         Qt::NoModifier);
        const QPointF aAfter = triangle.mapToScene(triangle.triangleVertex(ShapeAbstractItem::TriangleVertex::A));
        const QPointF bAfter = triangle.mapToScene(triangle.triangleVertex(ShapeAbstractItem::TriangleVertex::B));
        const QRectF content = triangle.ContentRect();
        const QRectF bounds = triangle.boundingRect();
        ctx.Check(qAbs(triangle.BottomAngle1() - 75.0) < 1.0 && qAbs(triangle.BottomAngle2() - 48.5) < 2.0 &&
                      QLineF(aAfter, pivot).length() < 0.5 && QLineF(bAfter, bBefore).length() < 0.5 &&
                      triangle.AngleReadoutVisible() && bounds.bottom() > content.bottom() + 20.0,
                  QStringLiteral("Rotating the A knob 15° sets 15° with a stable base and readout below the vertex"),
                  QStringLiteral("angles=%1/%2 A=%3,%4->%5,%6 B=%7,%8->%9,%10 bottom=%11->%12")
                      .arg(triangle.BottomAngle1())
                      .arg(triangle.BottomAngle2())
                      .arg(pivot.x())
                      .arg(pivot.y())
                      .arg(aAfter.x())
                      .arg(aAfter.y())
                      .arg(bBefore.x())
                      .arg(bBefore.y())
                      .arg(bAfter.x())
                      .arg(bAfter.y())
                      .arg(content.bottom())
                      .arg(bounds.bottom()));
        drag.FinishInteraction();
        ctx.Check(!triangle.AngleReadoutVisible(), QStringLiteral("Releasing the triangle A knob hides the readout"));
    }
    {
        // B2：平行四边形角度旋钮与弧线/扇形端点拖拽都按 1° 量化，弧线/扇形拖拽时显示读数。
        auto* parallelogram = ShapeFactory::Create(ShapeType::PARALLELOGRAM);
        parallelogram->setPos(QPointF(40.0, 40.0));
        CanvasItemInteraction skewDrag(parallelogram);
        const HandleSpecList skewSpecs = parallelogram->CustomHandles();
        const QPointF knobScene = parallelogram->mapToScene(skewSpecs.constFirst().position);
        skewDrag.BeginResize(CanvasItem::CUSTOM_1, knobScene);
        skewDrag.ApplyResize(knobScene + QPointF(37.3, 0.0), Qt::NoModifier);
        const qreal skewedAngle = parallelogram->PropertyValue(ItemProperty::PARALLELOGRAM_ANGLE).toDouble();
        ctx.Check(qAbs(skewedAngle - qRound(skewedAngle)) < 0.01 && parallelogram->AngleReadoutVisible(),
                  QStringLiteral("Parallelogram angle knob quantizes to 1° and shows a readout"),
                  QStringLiteral("angle=%1").arg(skewedAngle));
        skewDrag.FinishInteraction();
        ctx.Check(!parallelogram->AngleReadoutVisible(),
                  QStringLiteral("Releasing the parallelogram angle knob hides the readout"));
        delete parallelogram;

        ArcItem arc;
        arc.SetArcGeometry(QPointF(40.0, 30.0), QSizeF(120.0, 80.0), 30.0, 120.0, QColor(Qt::black), 2.0);
        CanvasItemInteraction arcDrag(&arc);
        const QPointF arcEndScene = arc.mapToScene(arc.CustomHandles().constLast().position);
        arcDrag.BeginResize(CanvasItem::CUSTOM_1, arcEndScene);
        arcDrag.ApplyResize(arcEndScene + QPointF(3.0, 7.0), Qt::NoModifier);
        const qreal arcSweep = arc.SweepAngle();
        ctx.Check(arc.AngleReadoutVisible() && qAbs(arcSweep - qRound(arcSweep)) < 0.01,
                  QStringLiteral("Arc endpoint drag shows a readout quantized to 1°"),
                  QStringLiteral("sweep=%1").arg(arcSweep));
        arcDrag.FinishInteraction();
        ctx.Check(!arc.AngleReadoutVisible(), QStringLiteral("Releasing the arc endpoint hides the readout"));

        SectorItem sector;
        sector.SetContentSize(QSizeF(120.0, 80.0));
        CanvasItemInteraction sectorDrag(&sector);
        const QPointF sectorEndScene = sector.mapToScene(sector.CustomHandles().constLast().position);
        sectorDrag.BeginResize(CanvasItem::CUSTOM_1, sectorEndScene);
        sectorDrag.ApplyResize(sectorEndScene + QPointF(4.0, 9.0), Qt::NoModifier);
        const qreal sectorSweep = sector.SweepAngle();
        ctx.Check(sector.AngleReadoutVisible() && qAbs(sectorSweep - qRound(sectorSweep)) < 0.01,
                  QStringLiteral("Sector endpoint drag shows a readout quantized to 1°"),
                  QStringLiteral("sweep=%1").arg(sectorSweep));
        sectorDrag.FinishInteraction();
        ctx.Check(!sector.AngleReadoutVisible(), QStringLiteral("Releasing the sector endpoint hides the readout"));

        // B3：弧线中心点按真实椭圆框计算，不能再叠一次 pos()。
        ArcItem centerArc;
        centerArc.SetArcGeometry(QPointF(40.0, 30.0), QSizeF(120.0, 80.0), 30.0, 120.0, QColor(Qt::black), 2.0);
        const QPointF ellipseCenter = centerArc.EllipseGeometry::Center();
        const QPointF arcCenter = centerArc.CenterScenePoint();
        ctx.Check(QLineF(arcCenter, ellipseCenter).length() < 0.01,
                  QStringLiteral("Arc center equals the true ellipse center"),
                  QStringLiteral("arc=%1,%2 ellipse=%3,%4")
                      .arg(arcCenter.x())
                      .arg(arcCenter.y())
                      .arg(ellipseCenter.x())
                      .arg(ellipseCenter.y()));

        DiamondItem diamond;
        diamond.setPos(QPointF(20.0, 20.0));
        diamond.SetContentSize(QSizeF(128.0, 72.0));
        CanvasItemInteraction sideDrag(&diamond);
        sideDrag.BeginResize(CanvasItem::BOTTOM, diamond.pos() + QPointF(64.0, 72.0));
        sideDrag.ApplyResize(diamond.pos() + QPointF(64.0, 95.0), Qt::NoModifier);
        const qreal sideAngle = diamond.ParallelogramAngle();
        ctx.Check(qAbs(sideAngle - qRound(sideAngle)) < 0.05, QStringLiteral("Diamond edge drag snaps to 1°"),
                  QStringLiteral("angle=%1").arg(sideAngle));
        sideDrag.FinishInteraction();

        DiamondItem cornerDiamond;
        cornerDiamond.setPos(QPointF(180.0, 40.0));
        cornerDiamond.SetContentSize(QSizeF(128.0, 72.0));
        CanvasItemInteraction cornerDrag(&cornerDiamond);
        cornerDrag.BeginResize(CanvasItem::TOP_LEFT, cornerDiamond.pos());
        cornerDrag.ApplyResize(cornerDiamond.pos() + QPointF(-13.0, -9.0), Qt::NoModifier);
        const qreal cornerAngle = cornerDiamond.ParallelogramAngle();
        ctx.Check(qAbs(cornerAngle - qRound(cornerAngle)) > 0.05,
                  QStringLiteral("Diamond corner drag keeps a free angle"),
                  QStringLiteral("angle=%1").arg(cornerAngle));
    }
    {
        // 平行四边形内角范围放开到 5–175°。
        auto* parallelogram = ShapeFactory::Create(ShapeType::PARALLELOGRAM);
        parallelogram->SetPropertyValue(ItemProperty::PARALLELOGRAM_ANGLE, 5.0);
        const qreal low = parallelogram->PropertyValue(ItemProperty::PARALLELOGRAM_ANGLE).toDouble();
        parallelogram->SetPropertyValue(ItemProperty::PARALLELOGRAM_ANGLE, 175.0);
        const qreal high = parallelogram->PropertyValue(ItemProperty::PARALLELOGRAM_ANGLE).toDouble();
        ctx.Check(qAbs(low - 5.0) < 0.01 && qAbs(high - 175.0) < 0.01,
                  QStringLiteral("Parallelogram angle reaches 5° and 175°"),
                  QStringLiteral("%1/%2").arg(low).arg(high));
        delete parallelogram;
    }
    QList<ShapeAbstractItem*> shapeItems;
    const QColor shapeStroke(QStringLiteral("#1D4ED8"));
    const QColor shapeFill(29, 78, 216, 40);
    for (int i = 0; i < shapeTypes.size(); ++i) {
        const ShapeType type = shapeTypes.at(i);
        auto* item = ShapeFactory::Create(type);

        QSizeF size(150, 90);
        if (type == ShapeType::DOUBLE_ARROW) {
            size = QSizeF(180, 80);
        } else if (type == ShapeType::STAR || type == ShapeType::TRIANGLE) {
            size = QSizeF(120, 110);
        }

        // 15 种图形 4 列排 4 行，行距 190 足够落在 1000 高的测试画布内。
        const int column = i % 4;
        const int row = i / 4;
        const QPointF cell(40.0 + column * 240.0, 40.0 + row * 190.0);
        item->setPos(cell + QPointF((220.0 - size.width()) / 2.0, (220.0 - size.height()) / 2.0));
        item->SetContentSize(size);
        item->SetStyle(shapeStroke, ShapeTypeIsFilled(type) ? shapeFill : QColor(Qt::transparent), 4.0);
        shapeScene.AddItemsWithUndo({item}, QStringLiteral("insert %1").arg(ShapeTypes::Name(type)));
        shapeItems.append(item);

        ctx.Check(
            item->Kind() == QStringLiteral("shape") && item->shapeType() == type &&
                item->LayerId() == shapeScene.ActiveLayerId() && item->ZOrder() == i + 1,
            QStringLiteral("Shape item %1 lands on the active layer with a unique height").arg(ShapeTypes::Name(type)),
            QStringLiteral("layer=%1 height=%2").arg(item->LayerId()).arg(item->ZOrder()));
    }
    ctx.Check(shapeScene.CanvasItemCount() == shapeTypes.size(),
              QStringLiteral("All common shapes are added to the scene"));
    ctx.Check(shapeScene.LayerHeightsUnique(shapeScene.ActiveLayerId()),
              QStringLiteral("Height is unique within the shape layer"));

    const QImage shapesRendered = shapeScene.RenderImage(shapeScene.CanvasRect(), 1.0);
    bool everyShapeVisible = !shapesRendered.isNull();
    QString invisibleShape;
    for (ShapeAbstractItem* item : shapeItems) {
        const QRect area =
            item->SceneContentRect().toAlignedRect().adjusted(-3, -3, 3, 3).intersected(shapesRendered.rect());
        int inkPixels = 0;
        for (int y = area.top(); y <= area.bottom(); ++y) {
            for (int x = area.left(); x <= area.right(); ++x) {
                if (shapesRendered.pixelColor(x, y).alpha() > 0) {
                    ++inkPixels;
                }
            }
        }
        if (inkPixels < 20) {
            everyShapeVisible = false;
            invisibleShape = ShapeTypes::Name(item->shapeType());
            break;
        }
    }
    ctx.Check(everyShapeVisible, QStringLiteral("Every shape actually renders onto the canvas"), invisibleShape);

    ShapeAbstractItem* lastShape = shapeItems.constLast();
    shapeUndo.undo();
    ctx.Check(shapeScene.CanvasItemCount() == shapeTypes.size() - 1, QStringLiteral("Undo the shape insert"));
    shapeUndo.redo();
    ctx.Check(shapeScene.CanvasItemCount() == shapeTypes.size() && lastShape->scene() == &shapeScene,
              QStringLiteral("Redo the shape insert"));

    ShapeAbstractItem* firstShape = shapeItems.constFirst();
    const QPointF shapePosBefore = firstShape->pos();
    const QSizeF shapeSizeBefore = firstShape->ContentSize();
    const ItemPlacement shapeBefore{firstShape, shapePosBefore, shapeSizeBefore};
    firstShape->setPos(shapePosBefore + QPointF(28, 20));
    firstShape->SetContentSize(shapeSizeBefore + QSizeF(24, 16));
    const ItemPlacement shapeAfter{firstShape, firstShape->pos(), firstShape->ContentSize()};
    shapeScene.PushGeometry({shapeBefore}, {shapeAfter}, QStringLiteral("scale shape"));
    shapeUndo.undo();
    ctx.Check(firstShape->pos() == shapePosBefore && firstShape->ContentSize() == shapeSizeBefore,
              QStringLiteral("Undo the shape move and scale"));
    shapeUndo.redo();
    ctx.Check(firstShape->pos() != shapePosBefore && firstShape->ContentSize() != shapeSizeBefore,
              QStringLiteral("Redo the shape move and scale"));

    ctx.Check(shapeScene.AdjustItemHeight(firstShape, 1), QStringLiteral("Shapes support in-layer height changes"));
    ctx.Check(firstShape->ZOrder() == 2 && shapeScene.LayerHeightsUnique(firstShape->LayerId()),
              QStringLiteral("Heights stay unique after a swap"));
    shapeUndo.undo();
    ctx.Check(firstShape->ZOrder() == 1, QStringLiteral("Undo the height change"));

    const QJsonObject shapeRoot = shapeScene.ToJson();
    const QByteArray shapeBytes = QJsonDocument(shapeRoot).toJson(QJsonDocument::Compact);
    ctx.Check(shapeBytes.contains("\"kind\":\"shape\"") && shapeBytes.contains("\"shapeType\":\"rectangle\"") &&
                  shapeBytes.contains("\"strokeColor\"") && shapeBytes.contains("\"fillColor\""),
              QStringLiteral("Canvas saves shape type, stroke and fill"));

    CanvasScene shapeLoaded;
    QUndoStack shapeLoadedUndo;
    shapeLoaded.SetUndoStack(&shapeLoadedUndo);
    QString shapeLoadError;
    ctx.Check(shapeLoaded.FromJson(shapeRoot, &shapeLoadError), QStringLiteral("Canvas deserializes shape items"),
              shapeLoadError);
    ctx.Check(shapeLoaded.CanvasItemCount() == shapeItems.size(), QStringLiteral("Canvas restores every shape"));
    ctx.Check(shapeLoaded.LayerHeightsUnique(shapeLoaded.ActiveLayerId()),
              QStringLiteral("Heights stay unique after restoring shapes"));
    QSet<QString> loadedShapeTypes;
    ShapeAbstractItem* loadedRectangle = nullptr;
    int loadedSineCurves = 0;
    for (CanvasItem* item : shapeLoaded.CanvasItems()) {
        if (auto* shape = dynamic_cast<ShapeAbstractItem*>(item)) {
            loadedShapeTypes.insert(ShapeTypeToString(shape->shapeType()));
            if (shape->shapeType() == ShapeType::RECTANGLE && !loadedRectangle) {
                loadedRectangle = shape;
            }
        } else if (dynamic_cast<CurveItem*>(item)) {
            ++loadedSineCurves;
        }
    }
    // 形状类型只剩有面积图形，直线 / 弧线 / 正弦已并入曲线族，恢复出的形状数量与类型表一致。
    ctx.Check(loadedShapeTypes.size() == shapeTypes.size() && loadedSineCurves == 0,
              QStringLiteral("Canvas restores all filled shape types"),
              QStringLiteral("shapes=%1 curves=%2").arg(loadedShapeTypes.size()).arg(loadedSineCurves));
    ctx.Check(loadedRectangle && loadedRectangle->StrokeColor() == shapeStroke &&
                  loadedRectangle->FillColor().alpha() == shapeFill.alpha() &&
                  qAbs(loadedRectangle->StrokeWidth() - 4.0) < 0.01,
              QStringLiteral("Canvas restores stroke, fill and width"));

    ctx.shapeRoot = shapeRoot;

    // 需求 6：箭头样式枚举、直线与曲线的两端箭头，以及 JSON 兼容。
    {
        bool stringRoundTrip = true;
        for (ArrowStyle style : AllArrowStyles()) {
            if (ArrowStyleFromString(ArrowStyleToString(style)) != style) {
                stringRoundTrip = false;
                break;
            }
        }
        ctx.Check(stringRoundTrip && !ArrowStyleIsHead(ArrowStyle::NONE) && ArrowStyleIsHead(ArrowStyle::OPEN_ARROW) &&
                      AllArrowStyles().size() == 6,
                  QStringLiteral("Arrow style strings round trip with 6 styles"));

        StraightLineItem arrowLine;
        arrowLine.SetEndpoints(QPointF(0.0, 0.0), QPointF(200.0, 0.0), QColor(20, 20, 20), 3.0);
        ctx.Check(arrowLine.StartArrow() == ArrowStyle::NONE && arrowLine.EndArrow() == ArrowStyle::NONE,
                  QStringLiteral("Lines default to no arrows at either end"));
        arrowLine.SetArrowStyles(ArrowStyle::BAR, ArrowStyle::OPEN_ARROW);
        ctx.Check(arrowLine.StartArrow() == ArrowStyle::BAR && arrowLine.EndArrow() == ArrowStyle::OPEN_ARROW,
                  QStringLiteral("Both line-end arrows write into curve attributes"));
        ctx.Check(arrowLine.DisplayName() != MainWindow::tr("Straight Line"),
                  QStringLiteral("Arrowed line display name differs from its type name"));

        const QJsonObject arrowJson = arrowLine.ToJson();
        StraightLineItem reloadedLine;
        reloadedLine.FromJson(arrowJson);
        ctx.Check(reloadedLine.StartArrow() == ArrowStyle::BAR && reloadedLine.EndArrow() == ArrowStyle::OPEN_ARROW,
                  QStringLiteral("Line arrow JSON round trip"));
        QJsonObject legacyLineJson = arrowJson;
        legacyLineJson.remove(QStringLiteral("startArrow"));
        legacyLineJson.remove(QStringLiteral("endArrow"));
        StraightLineItem legacyLine;
        legacyLine.FromJson(legacyLineJson);
        ctx.Check(legacyLine.StartArrow() == ArrowStyle::NONE && legacyLine.EndArrow() == ArrowStyle::NONE,
                  QStringLiteral("Line JSON without arrow fields reads back with no arrows"));

        CurveItem arrowCurve;
        arrowCurve.SetStrokePoints({QPointF(0.0, 100.0), QPointF(80.0, 20.0), QPointF(160.0, 100.0)},
                                   QColor(20, 20, 20), 3.0);
        arrowCurve.SetArrowStyles(ArrowStyle::NONE, ArrowStyle::TRIANGLE_FILLED);
        const QJsonObject curveJson = arrowCurve.ToJson();
        CurveItem reloadedCurve;
        reloadedCurve.FromJson(curveJson);
        ctx.Check(reloadedCurve.EndArrow() == ArrowStyle::TRIANGLE_FILLED,
                  QStringLiteral("Curve arrow JSON round trip"));

        const int headLength = qRound(qMax(4.0, 3.0 * 4.0));
        const QPainterPath filledHead =
            ArrowHeadPath(QPointF(0.0, 0.0), QPointF(-1.0, 0.0), 3.0, ArrowStyle::TRIANGLE_FILLED);
        ctx.Check(!filledHead.isEmpty() && qAbs(filledHead.boundingRect().width() - headLength) < 1.0,
                  QStringLiteral("Arrow head length is four times the stroke width"),
                  QStringLiteral("width=%1 expected=%2").arg(filledHead.boundingRect().width()).arg(headLength));
        ctx.Check(ArrowHeadPath(QPointF(0.0, 0.0), QPointF(-1.0, 0.0), 3.0, ArrowStyle::NONE).isEmpty(),
                  QStringLiteral("No style generates no arrow geometry"));
    }
}
