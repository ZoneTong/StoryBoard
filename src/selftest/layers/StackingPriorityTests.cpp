#include "app/I18n.h"
#include "app/Settings.h"
#include "canvas/CanvasView.h"
#include "io/CustomShapeTemplates.h"
#include "items/CanvasTypes.h"
#include "items/lines/CurveItem.h"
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


void selftest::RunStackingPriorityTests(Context& ctx)
{
    CanvasScene priorityScene;
    priorityScene.ApplyCanvasSize(QSizeF(600, 400));

    auto addPriorityRect = [&priorityScene](const QRectF& rect, const QColor& color) {
        auto* shape = ShapeFactory::Create(ShapeType::RECTANGLE);
        shape->setPos(rect.topLeft());
        shape->SetContentSize(rect.size());
        shape->SetStyle(color, color, 3.0);
        shape->SetFill(color, FillStyle::SOLID);
        priorityScene.AttachItem(shape);
        return shape;
    };

    auto* coveredRect = addPriorityRect(QRectF(120.0, 120.0, 240.0, 140.0), QColor(QStringLiteral("#DC2626")));
    auto* coverRect = addPriorityRect(QRectF(120.0, 120.0, 240.0, 140.0), QColor(QStringLiteral("#2563EB")));
    ctx.Check(coverRect->zValue() > coveredRect->zValue() && coverRect->ZOrder() > coveredRect->ZOrder(),
              QStringLiteral("A newer item on the same layer wins the stacking order"));

    priorityScene.SetMode(ToolMode::EDIT);
    QList<CanvasItem*> obscured = priorityScene.ObscuredItems();
    ctx.Check(obscured.size() == 1 && obscured.constFirst() == coveredRect,
              QStringLiteral("Outside view mode a fully covered lower item outlines itself"),
              QStringLiteral("count=%1").arg(obscured.size()));

    auto renderSceneImage = [](CanvasScene& target) {
        QImage image(600, 400, QImage::Format_ARGB32_Premultiplied);
        image.fill(Qt::white);
        QPainter imagePainter(&image);
        target.render(&imagePainter, QRectF(0.0, 0.0, 600.0, 400.0), QRectF(0.0, 0.0, 600.0, 400.0));
        imagePainter.end();
        return image;
    };
    const QImage editRender = renderSceneImage(priorityScene);
    priorityScene.SetMode(ToolMode::VIEW);
    const QImage viewRender = renderSceneImage(priorityScene);
    int changedPixels = 0;
    for (int y = 0; y < editRender.height(); ++y) {
        const QRgb* editLine = reinterpret_cast<const QRgb*>(editRender.constScanLine(y));
        const QRgb* viewLine = reinterpret_cast<const QRgb*>(viewRender.constScanLine(y));
        for (int x = 0; x < editRender.width(); ++x) {
            if (editLine[x] != viewLine[x]) {
                ++changedPixels;
            }
        }
    }
    ctx.Check(changedPixels > 0, QStringLiteral("View mode hides it fully, edit mode outlines it"),
              QStringLiteral("changed=%1").arg(changedPixels));
    ctx.Check(priorityScene.ObscuredItems().isEmpty(), QStringLiteral("View mode sketches no outline"));

    priorityScene.SetMode(ToolMode::EDIT);
    ctx.Check(priorityScene.AdjustItemHeight(coveredRect, 1), QStringLiteral("raise the covered item height"));
    obscured = priorityScene.ObscuredItems();
    ctx.Check(coveredRect->zValue() > coverRect->zValue() && obscured.size() == 1 && obscured.constFirst() == coverRect,
              QStringLiteral("A higher in-layer height wins and the outline moves"),
              QStringLiteral("count=%1").arg(obscured.size()));

    ctx.Check(priorityScene.AddLayerWithUndo(QStringLiteral("covering layer")),
              QStringLiteral("new higher covering layer"));
    const int overlayLayerId = priorityScene.ActiveLayerId();
    auto* layerCover = addPriorityRect(QRectF(120.0, 120.0, 240.0, 140.0), QColor(QStringLiteral("#059669")));
    ctx.Check(layerCover->LayerId() == overlayLayerId && layerCover->zValue() > coveredRect->zValue(),
              QStringLiteral("A lower height on a higher layer still wins"));
    obscured = priorityScene.ObscuredItems();
    ctx.Check(obscured.contains(coveredRect) && obscured.contains(coverRect) && !obscured.contains(layerCover),
              QStringLiteral("The outline only marks items covered by a winner"),
              QStringLiteral("count=%1").arg(obscured.size()));

    const int coveredLayerId = coveredRect->LayerId();
    ctx.Check(priorityScene.SetLayerVisible(coveredLayerId, false), QStringLiteral("hide the losing layer"));
    ctx.Check(priorityScene.ObscuredItems().isEmpty(), QStringLiteral("Hidden items get no outline"));

    CanvasScene partialScene;
    partialScene.ApplyCanvasSize(QSizeF(500, 300));
    auto addPartialRect = [&partialScene](const QRectF& rect, const QColor& color) {
        auto* shape = ShapeFactory::Create(ShapeType::RECTANGLE);
        shape->setPos(rect.topLeft());
        shape->SetContentSize(rect.size());
        shape->SetStyle(color, color, 3.0);
        shape->SetFill(color, FillStyle::SOLID);
        partialScene.AttachItem(shape);
        return shape;
    };
    auto* partialLower = addPartialRect(QRectF(100.0, 100.0, 200.0, 100.0), QColor(QStringLiteral("#DC2626")));
    addPartialRect(QRectF(240.0, 140.0, 200.0, 100.0), QColor(QStringLiteral("#2563EB")));
    partialScene.SetMode(ToolMode::EDIT);
    obscured = partialScene.ObscuredItems();
    ctx.Check(obscured.size() == 1 && obscured.constFirst() == partialLower,
              QStringLiteral("Any overlap outlines the covered item"), QStringLiteral("count=%1").arg(obscured.size()));
    partialScene.SetMode(ToolMode::VIEW);
    ctx.Check(partialScene.ObscuredItems().isEmpty(),
              QStringLiteral("View mode sketches nothing even for a small overlap"));

    // ---------------------------------------------------------------
}
