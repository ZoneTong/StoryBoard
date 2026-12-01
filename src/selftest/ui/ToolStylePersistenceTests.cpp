#include "app/Settings.h"
#include "items/shapes/ShapeAbstractItem.h"
#include "scene/CanvasScene.h"
#include "selftest/core/SelfTestContext.h"
#include "selftest/core/SelftestEntries.h"
#include "ui/mainwindow/MainWindow.h"
#include "ui/panels/properties/PropertiesPanel.h"
#include "ui/widgets/StyleController.h"
#include "ui/widgets/rows/FillStrokeRows.h"

#include <QApplication>
#include <QColor>
#include <QDir>
#include <QFile>
#include <QUndoStack>
#include <QWidget>

namespace {

// 取场景里最后插入的图形：插入流程会把它选中。
ShapeAbstractItem* LastShape(CanvasScene* scene)
{
    if (!scene) {
        return nullptr;
    }
    const QList<CanvasItem*> items = scene->CanvasItems();
    for (int index = items.size() - 1; index >= 0; --index) {
        if (auto* shape = dynamic_cast<ShapeAbstractItem*>(items.at(index))) {
            return shape;
        }
    }
    return nullptr;
}

} // namespace

void selftest::RunToolStylePersistenceTests(Context& ctx)
{
    const QString config = QDir(ctx.workDirectory).filePath(QStringLiteral("tool-style-config.ini"));
    QFile::remove(config);
    qputenv("STORYBOARD_CONFIG", config.toLocal8Bit());

    // 1) 工具栏三项样式写进设置文件并可读回。
    AppSettings seeded;
    seeded.toolbarFillStyle = static_cast<int>(FillStyle::HACHURE);
    seeded.toolbarFillColor = QColor(QStringLiteral("#123456"));
    seeded.toolbarStrokeStyle = static_cast<int>(Qt::DashLine);
    const bool saved = seeded.Save();
    AppSettings reloaded;
    reloaded.Load();
    ctx.Check(saved && reloaded.toolbarFillStyle == static_cast<int>(FillStyle::HACHURE) &&
                  reloaded.toolbarFillColor == QColor(QStringLiteral("#123456")) &&
                  reloaded.toolbarStrokeStyle == static_cast<int>(Qt::DashLine),
              QStringLiteral("Toolbar fill style, fill color and stroke pattern persist and read back"),
              QStringLiteral("style=%1/%2/%3")
                  .arg(reloaded.toolbarFillStyle)
                  .arg(reloaded.toolbarFillColor.name())
                  .arg(reloaded.toolbarStrokeStyle));

    {
        MainWindow window;
        window.resize(1280, 820);
        window.show();
        QApplication::processEvents();

        // 2) 新窗口按设置恢复工具栏状态，新插入的图元直接沿用。
        ctx.Check(window.m_fillStyle == FillStyle::HACHURE && window.m_fillColor == QColor(QStringLiteral("#123456")) &&
                      window.m_strokeStyle == Qt::DashLine,
                  QStringLiteral("Start-up restores them from the settings file"));
        window.InsertShape(ShapeType::RECTANGLE);
        QApplication::processEvents();
        ShapeAbstractItem* shape = LastShape(window.Scene());
        ctx.Check(shape && shape->fillStyle() == FillStyle::HACHURE &&
                      shape->FillColor() == QColor(QStringLiteral("#123456")) && shape->StrokeStyle() == Qt::DashLine,
                  QStringLiteral("New shapes take those styles"),
                  shape ? QStringLiteral("fill=%1 %2 stroke=%3")
                              .arg(static_cast<int>(shape->fillStyle()))
                              .arg(shape->FillColor().name())
                              .arg(static_cast<int>(shape->StrokeStyle()))
                        : QString());

        // 3) 填充为“无”时选颜色自动切纯色；描线为“无”时选颜色自动切实线，各自只占一条撤销。
        window.SetFillStyle(FillStyle::NONE);
        QApplication::processEvents();
        const int fillUndoBefore = window.Scene()->UndoStack()->index();
        window.m_style->SetFillColor(QColor(QStringLiteral("#AB12CD")));
        ctx.Check(window.m_fillStyle == FillStyle::SOLID && shape && shape->fillStyle() == FillStyle::SOLID &&
                      shape->FillColor() == QColor(QStringLiteral("#AB12CD")),
                  QStringLiteral("Picking a fill color with fill none switches to solid"));
        ctx.Check(window.Scene()->UndoStack()->index() == fillUndoBefore + 1,
                  QStringLiteral("The switch and the color land one undo record"),
                  QString::number(window.Scene()->UndoStack()->index() - fillUndoBefore));

        window.SetStrokeStyle(Qt::NoPen);
        QApplication::processEvents();
        const int strokeUndoBefore = window.Scene()->UndoStack()->index();
        window.m_style->SetStrokeColor(QColor(QStringLiteral("#0F766E")));
        ctx.Check(window.m_strokeStyle == Qt::SolidLine && shape && shape->StrokeStyle() == Qt::SolidLine &&
                      shape->StrokeColor() == QColor(QStringLiteral("#0F766E")),
                  QStringLiteral("Picking a border color with stroke none switches to solid"));
        ctx.Check(window.Scene()->UndoStack()->index() == strokeUndoBefore + 1,
                  QStringLiteral("The switch back and the color land one record"),
                  QString::number(window.Scene()->UndoStack()->index() - strokeUndoBefore));

        // 4) 编辑面板的填色 / 描线色走同一规则。
        PropertiesPanel* panel = window.findChild<PropertiesPanel*>();
        auto* fillColorRow = window.findChild<FillColorRow*>(QStringLiteral("ItemFillColorRow"));
        auto* strokeColorRow = window.findChild<StrokeColorRow*>(QStringLiteral("ItemBorderColorRow"));
        if (panel && fillColorRow && strokeColorRow && shape) {
            window.Scene()->clearSelection();
            shape->setSelected(true);
            shape->SetFillStyle(FillStyle::NONE);
            shape->SetStrokeStyle(Qt::NoPen);
            panel->Refresh();
            QApplication::processEvents();
            emit fillColorRow->fillColorChosen(QColor(QStringLiteral("#2563EB")));
            QApplication::processEvents();
            ctx.Check(shape->fillStyle() == FillStyle::SOLID && shape->FillColor() == QColor(QStringLiteral("#2563EB")),
                      QStringLiteral("The panel does the same for fill"));
            emit strokeColorRow->strokeColorChosen(QColor(QStringLiteral("#DC2626")));
            QApplication::processEvents();
            ctx.Check(shape->StrokeStyle() == Qt::SolidLine &&
                          shape->StrokeColor() == QColor(QStringLiteral("#DC2626")),
                      QStringLiteral("and for stroke"));
        } else {
            ctx.Check(false, QStringLiteral("The panel fill / border color rows are findable"), QString());
        }
    }

    qunsetenv("STORYBOARD_CONFIG");
}
