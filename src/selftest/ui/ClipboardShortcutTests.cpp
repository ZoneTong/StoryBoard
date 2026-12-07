#include "io/ExcalidrawFormat.h"
#include "io/ImportExportController.h"
#include "items/CanvasItem.h"
#include "items/lines/LineAbstractItem.h"
#include "items/properties/FillAttributes.h"
#include "items/shapes/ShapeAbstractItem.h"
#include "items/shapes/ShapeFactory.h"
#include "items/text/TextItem.h"
#include "scene/CanvasScene.h"
#include "selftest/core/SelfTestContext.h"
#include "selftest/core/SelftestEntries.h"
#include "ui/mainwindow/MainWindow.h"
#include "ui/mainwindow/MainWindowEditActionsController.h"

#include <QAction>
#include <QApplication>
#include <QClipboard>
#include <QColor>
#include <QCoreApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QKeySequence>
#include <QList>
#include <QMenu>
#include <QMimeData>
#include <QPointF>
#include <QSizeF>
#include <QUndoStack>
#include <QUrl>
#include <QWidget>

namespace {

QString MWText(const char* source)
{
    return QCoreApplication::translate("MainWindow", source);
}

QAction* FindActionByObjectName(QWidget* window, const QString& objectName)
{
    return window->findChild<QAction*>(objectName);
}

QAction* FindActionByText(QWidget* window, const QString& text)
{
    for (QAction* action : window->findChildren<QAction*>()) {
        if (action->text() == text) {
            return action;
        }
    }
    return nullptr;
}

} // namespace

void selftest::RunClipboardShortcutTests(Context& ctx)
{
    // 剪贴板序列化：选中图元写进 JSON，跨场景粘贴时重建、偏移、清分组，名称唯一。
    {
        CanvasScene sourceScene;
        sourceScene.ApplyCanvasSize(QSizeF(800.0, 600.0));
        sourceScene.SetMode(ToolMode::EDIT);
        QUndoStack sourceUndo;
        sourceScene.SetUndoStack(&sourceUndo);

        auto* source = ShapeFactory::Create(ShapeType::RECTANGLE);
        source->SetContentSize(QSizeF(120.0, 80.0));
        source->setPos(QPointF(40.0, 50.0));
        sourceScene.AddItemsWithUndo({source}, QStringLiteral("Add clipboard source"));
        source->setSelected(true);

        const QJsonArray clipboard = sourceScene.ClipboardItems();
        ctx.Check(clipboard.size() == 1, QStringLiteral("Copy serialises the editable selection"),
                  QString::number(clipboard.size()));

        CanvasScene pasteScene;
        pasteScene.ApplyCanvasSize(QSizeF(800.0, 600.0));
        pasteScene.SetMode(ToolMode::EDIT);
        QUndoStack pasteUndo;
        pasteScene.SetUndoStack(&pasteUndo);

        const int pasted = pasteScene.PasteClipboardItems(clipboard);
        ctx.Check(pasted == 1 && pasteScene.CanvasItemCount() == 1,
                  QStringLiteral("Paste rebuilds clipboard items onto the canvas"), QString::number(pasted));

        CanvasItem* copy = nullptr;
        for (CanvasItem* item : pasteScene.CanvasItems()) {
            copy = item;
        }
        // 需求 2：粘贴落点重新计算到视图/画布中心区域，不再固定叠在源图元旁边。
        const QPointF pastedCenter = copy ? copy->sceneBoundingRect().center() : QPointF();
        const bool insideCanvas = pasteScene.CanvasRect().contains(pastedCenter);
        const bool movedAwayFromSource =
            copy && (pastedCenter - source->sceneBoundingRect().center()).manhattanLength() > 1.0;
        ctx.Check(copy && insideCanvas && movedAwayFromSource,
                  QStringLiteral("The pasted copy lands on canvas away from the source"),
                  QStringLiteral("%1,%2").arg(pastedCenter.x()).arg(pastedCenter.y()));
        ctx.Check(copy && copy->GroupId() == 0, QStringLiteral("The pasted copy drops the original grouping"));
        ctx.Check(copy && copy->Uid() != source->Uid() && !copy->Uid().isEmpty(),
                  QStringLiteral("The pasted copy gets a fresh item identity"));
        ctx.Check(pasteUndo.count() == 1, QStringLiteral("Paste lands one undo record"));

        // 方向键微调：编辑模式按偏移移动选中图元，撤销可还原。
        if (copy) {
            copy->setSelected(true);
            const QPointF before = copy->pos();
            const int nudged = pasteScene.NudgeSelected(QPointF(5.0, 0.0));
            ctx.Check(nudged == 1 && copy->pos() == before + QPointF(5.0, 0.0),
                      QStringLiteral("Arrow keys nudge the selected item"),
                      QStringLiteral("%1,%2").arg(copy->pos().x()).arg(copy->pos().y()));
            ctx.Check(pasteUndo.count() == 2, QStringLiteral("The nudge lands one geometry record"));
            pasteUndo.undo();
            QApplication::processEvents();
            ctx.Check(copy->pos() == before, QStringLiteral("Undo restores the position"));
        }
    }

    // Excalidraw 剪贴板：text/plain 与专用 MIME 都要能被粘贴动作识别。
    {
        const QByteArray excalidrawJson =
            R"({"type":"excalidraw/clipboard","elements":[{"id":"r1","type":"rectangle","x":0,"y":0,"width":80,"height":40}]})";
        QMimeData textMime;
        textMime.setText(QString::fromUtf8(excalidrawJson));
        QMimeData excalidrawMime;
        excalidrawMime.setData(QStringLiteral("application/vnd.excalidraw+json"), excalidrawJson);
        QMimeData plainMime;
        plainMime.setText(QStringLiteral("not excalidraw"));
        ctx.Check(MainWindowEditActionsController::CanPaste(&textMime) &&
                      MainWindowEditActionsController::CanPaste(&excalidrawMime) &&
                      !MainWindowEditActionsController::CanPaste(&plainMime),
                  QStringLiteral("Paste recognises text/plain and the Excalidraw MIME"));

        MainWindow clipboardWindow;
        clipboardWindow.View()->SetMode(ToolMode::EDIT);
        auto* clipboardMime = new QMimeData;
        clipboardMime->setText(QString::fromUtf8(excalidrawJson));
        QApplication::clipboard()->setMimeData(clipboardMime);
        QApplication::processEvents();
        QAction* pasteAction = FindActionByObjectName(&clipboardWindow, QStringLiteral("PasteItemsAction"));
        ctx.Check(pasteAction && pasteAction->isEnabled(),
                  QStringLiteral("Copying Excalidraw elsewhere enables the paste action"));
        CanvasScene* scene = clipboardWindow.findChild<CanvasScene*>();
        const int beforePaste = scene ? scene->CanvasItemCount() : -1;
        if (pasteAction) {
            pasteAction->trigger();
            QApplication::processEvents();
        }
        ctx.Check(scene && scene->CanvasItemCount() == beforePaste + 1,
                  QStringLiteral("The paste action lands the Excalidraw elements on canvas"),
                  QStringLiteral("before=%1 after=%2").arg(beforePaste).arg(scene ? scene->CanvasItemCount() : -1));
        QApplication::clipboard()->clear();
    }

    // Excalidraw 粘贴的还原度：纯色 / 斜线填充样式要落进图元，箭头绑定要指向粘贴后的新 uid。
    {
        const QByteArray sceneJson = R"({"type":"excalidraw/clipboard","elements":[
            {"id":"paste-solid","type":"rectangle","x":0,"y":0,"width":100,"height":60,
             "backgroundColor":"#a5d8ff","fillStyle":"solid","strokeColor":"#1e1e1e","strokeWidth":2},
            {"id":"paste-hachure","type":"rectangle","x":140,"y":0,"width":100,"height":60,
             "backgroundColor":"#fab005","fillStyle":"hachure","strokeColor":"#1e1e1e","strokeWidth":2},
            {"id":"paste-arrow","type":"arrow","x":10,"y":90,"width":90,"height":30,
             "points":[[0,0],[90,30]],"strokeColor":"#1e1e1e","strokeWidth":2,
             "startBinding":{"elementId":"paste-solid","focus":0,"gap":4},"endBinding":null,
             "startArrowhead":null,"endArrowhead":"arrow"},
            {"id":"paste-text","type":"text","x":30,"y":15,"width":40,"height":30,"text":"Hi",
             "originalText":"Hi","fontSize":20,"fontFamily":2,"textAlign":"center","verticalAlign":"middle",
             "containerId":"paste-solid","strokeColor":"#1e1e1e","backgroundColor":"transparent",
             "fillStyle":"solid"}]})";

        MainWindow pasteWindow;
        pasteWindow.View()->SetMode(ToolMode::EDIT);
        auto* pasteMime = new QMimeData;
        pasteMime->setText(QString::fromUtf8(sceneJson));
        QApplication::clipboard()->setMimeData(pasteMime);
        QApplication::processEvents();
        QAction* pasteAction = FindActionByObjectName(&pasteWindow, QStringLiteral("PasteItemsAction"));
        if (pasteAction) {
            pasteAction->trigger();
            QApplication::processEvents();
        }

        CanvasScene* scene = pasteWindow.findChild<CanvasScene*>();
        QStringList fillStyles;
        QString solidUid;
        QString arrowTarget;
        QString textContainer;
        if (scene) {
            for (CanvasItem* item : scene->CanvasItems()) {
                if (auto* shape = dynamic_cast<ShapeAbstractItem*>(item)) {
                    fillStyles.append(FillStyleToString(shape->fillStyle()));
                    if (shape->FillColor().name() == QStringLiteral("#a5d8ff")) {
                        solidUid = shape->Uid();
                    }
                } else if (auto* line = dynamic_cast<LineAbstractItem*>(item)) {
                    arrowTarget = line->StartBinding().value(QStringLiteral("elementId")).toString();
                } else if (auto* text = dynamic_cast<TextItem*>(item)) {
                    textContainer = text->ContainerUid();
                }
            }
        }
        ctx.Check(scene && fillStyles.count(QStringLiteral("solid")) == 1 &&
                      fillStyles.count(QStringLiteral("hachure")) == 1,
                  QStringLiteral("Paste keeps the solid and hatch fills of the Excalidraw rectangle"),
                  fillStyles.join(QLatin1Char(',')));
        ctx.Check(!solidUid.isEmpty() && arrowTarget == solidUid,
                  QStringLiteral("Paste rebinds arrows to the new item uids"),
                  QStringLiteral("target=%1 solidUid=%2").arg(arrowTarget, solidUid));
        ctx.Check(!solidUid.isEmpty() && textContainer == solidUid,
                  QStringLiteral("Paste repoints container text at the new uids"),
                  QStringLiteral("container=%1 solidUid=%2").arg(textContainer, solidUid));
        QApplication::clipboard()->clear();
    }

    // 粘贴 Excalidraw 的 frame 内容：帧号不能直接当图层号落到目标画布（会撞上同号层），
    // 统一并入当前活动层；容器文字在 ElementsToItems 阶段完成折行。
    {
        const QByteArray frameJson = R"({"type":"excalidraw/clipboard","elements":[
            {"id":"frame-1","type":"frame","x":0,"y":0,"width":320,"height":200,"name":"Frame A","frameId":null},
            {"id":"in-frame","type":"rectangle","x":10,"y":10,"width":120,"height":80,"frameId":"frame-1",
             "backgroundColor":"#a5d8ff","fillStyle":"solid","strokeColor":"#1e1e1e","strokeWidth":2},
            {"id":"frame-text","type":"text","x":20,"y":20,"width":200,"height":30,
             "text":"A long run of text inside a container must rewrap to the container width after paste",
             "originalText":"A long run of text inside a container must rewrap to the container width after paste","fontSize":20,"fontFamily":2,
             "textAlign":"center","verticalAlign":"middle","containerId":"in-frame",
             "strokeColor":"#1e1e1e","backgroundColor":"transparent","fillStyle":"solid"}]})";

        MainWindow frameWindow;
        frameWindow.View()->SetMode(ToolMode::EDIT);
        CanvasScene* frameScene = frameWindow.findChild<CanvasScene*>();
        const int activeLayer = frameScene ? frameScene->ActiveLayerId() : -1;
        auto* frameMime = new QMimeData;
        frameMime->setText(QString::fromUtf8(frameJson));
        QApplication::clipboard()->setMimeData(frameMime);
        QApplication::processEvents();
        QAction* framePaste = FindActionByObjectName(&frameWindow, QStringLiteral("PasteItemsAction"));
        if (framePaste) {
            framePaste->trigger();
            QApplication::processEvents();
        }

        bool layersOk = frameScene && frameScene->CanvasItemCount() == 2;
        QString containerUid;
        QSizeF textSize;
        qreal boxWidth = 0.0;
        if (frameScene) {
            for (CanvasItem* item : frameScene->CanvasItems()) {
                layersOk = layersOk && item->LayerId() == activeLayer;
                if (auto* shape = dynamic_cast<ShapeAbstractItem*>(item)) {
                    boxWidth = shape->ContentSize().width();
                } else if (auto* text = dynamic_cast<TextItem*>(item)) {
                    containerUid = text->ContainerUid();
                    textSize = text->ContentSize();
                }
            }
        }
        ctx.Check(
            layersOk,
            QStringLiteral("Pasted Excalidraw frame content joins the active layer without clashing layer numbers"),
            QStringLiteral("active=%1 count=%2").arg(activeLayer).arg(frameScene ? frameScene->CanvasItemCount() : -1));
        ctx.Check(
            !containerUid.isEmpty() && boxWidth > 0.0 && textSize.width() <= boxWidth + 0.5,
            QStringLiteral("The pasted container text wraps to the container width"),
            QStringLiteral("container=%1 textW=%2 boxW=%3").arg(containerUid).arg(textSize.width()).arg(boxWidth));
        QApplication::clipboard()->clear();
    }

    // 拖放：.excalidraw 与 .sbcanvas 走同一条“打开文档”入口。
    {
        MainWindow dropWindow;
        ImportExportController io(&dropWindow);
        QMimeData canvasMime;
        canvasMime.setUrls({QUrl::fromLocalFile(QStringLiteral("C:/tmp/demo.sbcanvas"))});
        QMimeData excalidrawMime;
        excalidrawMime.setUrls({QUrl::fromLocalFile(QStringLiteral("C:/tmp/demo.excalidraw"))});
        QMimeData imageMime;
        imageMime.setUrls({QUrl::fromLocalFile(QStringLiteral("C:/tmp/demo.png"))});
        QMimeData otherMime;
        otherMime.setUrls({QUrl::fromLocalFile(QStringLiteral("C:/tmp/demo.txt"))});
        ctx.Check(io.AcceptsDropUrls(&canvasMime) && io.AcceptsDropUrls(&excalidrawMime) &&
                      io.AcceptsDropUrls(&imageMime) && !io.AcceptsDropUrls(&otherMime),
                  QStringLiteral("Drag and drop takes .excalidraw / .sbcanvas / images and rejects other files"));
    }

    // 画板自身纯色 / 斜线填充导出到 Excalidraw：元素要带对 fillStyle 与背景色。
    {
        MainWindow sourceWindow;
        sourceWindow.View()->SetMode(ToolMode::EDIT);
        CanvasScene* sourceScene = sourceWindow.findChild<CanvasScene*>();
        auto* solidRect = ShapeFactory::Create(ShapeType::RECTANGLE);
        solidRect->SetFill(QColor(QStringLiteral("#a5d8ff")), FillStyle::SOLID);
        solidRect->SetContentSize(QSizeF(100.0, 60.0));
        solidRect->setPos(QPointF(0.0, 0.0));
        auto* hachureRect = ShapeFactory::Create(ShapeType::RECTANGLE);
        hachureRect->SetFill(QColor(QStringLiteral("#fab005")), FillStyle::HACHURE);
        hachureRect->SetContentSize(QSizeF(100.0, 60.0));
        hachureRect->setPos(QPointF(140.0, 0.0));
        if (sourceScene) {
            sourceScene->AddItemsWithUndo({solidRect, hachureRect}, QStringLiteral("Add fill probe"));
        }
        QStringList exported;
        if (sourceScene) {
            const QJsonObject clipboard = Excalidraw::StoryBoardToClipboard(sourceScene->ToJson());
            for (const QJsonValue& value : clipboard.value(QStringLiteral("elements")).toArray()) {
                const QJsonObject element = value.toObject();
                exported.append(QStringLiteral("%1/%2/%3")
                                    .arg(element.value(QStringLiteral("type")).toString(),
                                         element.value(QStringLiteral("fillStyle")).toString(),
                                         element.value(QStringLiteral("backgroundColor")).toString()));
            }
        }
        ctx.Check(exported.size() == 2 && exported.at(0).contains(QStringLiteral("solid")) &&
                      exported.at(1).contains(QStringLiteral("hachure")),
                  QStringLiteral("Board fills export into the Excalidraw element"),
                  exported.join(QLatin1String(" | ")));
    }

    // .excalidraw 场景导入（不是剪贴板）也要保留纯色 / 斜线填充。
    {
        const QByteArray sceneText = R"({"type":"excalidraw","version":2,"elements":[
            {"id":"file-solid","type":"rectangle","x":0,"y":0,"width":100,"height":60,
             "backgroundColor":"#a5d8ff","fillStyle":"solid","strokeColor":"#1e1e1e","strokeWidth":2},
            {"id":"file-hachure","type":"rectangle","x":140,"y":0,"width":100,"height":60,
             "backgroundColor":"#fab005","fillStyle":"hachure","strokeColor":"#1e1e1e","strokeWidth":2}]})";
        const QJsonObject scene = QJsonDocument::fromJson(sceneText).object();
        QStringList warnings;
        QJsonObject document = Excalidraw::SceneToStoryBoard(scene, &warnings, true);
        CanvasScene importedScene;
        QString error;
        importedScene.FromJson(document, &error);
        QStringList importedStyles;
        for (CanvasItem* item : importedScene.CanvasItems()) {
            if (auto* shape = dynamic_cast<ShapeAbstractItem*>(item)) {
                importedStyles.append(FillStyleToString(shape->fillStyle()));
            }
        }
        ctx.Check(importedStyles.count(QStringLiteral("solid")) == 1 &&
                      importedStyles.count(QStringLiteral("hachure")) == 1,
                  QStringLiteral("Importing an .excalidraw scene keeps solid / hatch fills"),
                  importedStyles.join(QLatin1Char(',')) + QLatin1Char('|') + warnings.join(QLatin1String(" / ")));
    }

    // 倾斜直线：Excalidraw 的 points 是世界坐标，画板 segments 是图元本地坐标；
    // 两者混用时选中框还在画布上，笔迹却被平移一次画到框外（看起来“有名字没线”）。
    {
        const QByteArray diagonal = R"({"type":"excalidraw/clipboard","elements":[{"id":"l1","type":"line",
            "x":420,"y":360,"width":180,"height":90,"points":[[0,0],[180,90]],
            "strokeColor":"#1e293b","strokeWidth":2}]})";
        const QJsonObject clipboard = QJsonDocument::fromJson(diagonal).object();
        const QJsonArray items =
            Excalidraw::ElementsToItems(clipboard.value(QStringLiteral("elements")).toArray(), nullptr);
        CanvasScene scene;
        scene.ApplyCanvasSize(QSizeF(800.0, 600.0));
        scene.SetMode(ToolMode::EDIT);
        QUndoStack undo;
        scene.SetUndoStack(&undo);
        scene.PasteClipboardItems(items);

        CanvasItem* pasted = nullptr;
        for (CanvasItem* item : scene.CanvasItems()) {
            pasted = item;
        }
        auto* line = dynamic_cast<LineAbstractItem*>(pasted);
        const QVector<QPointF> knots = line ? line->StrokePoints() : QVector<QPointF>();
        qreal maxAbs = 0.0;
        for (const QPointF& knot : knots) {
            maxAbs = qMax(maxAbs, qMax(qAbs(knot.x()), qAbs(knot.y())));
        }
        const qreal span = pasted ? qMax(pasted->ContentSize().width(), pasted->ContentSize().height()) + 2.0 : 0.0;
        ctx.Check(line && knots.size() == 2 && maxAbs <= span,
                  QStringLiteral("A pasted slanted line matches its item frame (nothing paints outside)"),
                  QStringLiteral("knots=%1 maxAbs=%2 span=%3").arg(knots.size()).arg(maxAbs).arg(span));
    }

    // 导出 Excalidraw 入口已对外开放，与导入侧对称；复制仍写 Excalidraw 剪贴板。
    {
        MainWindow exportWindow;
        QAction* exportAction = FindActionByText(&exportWindow, MWText("Export Excalidraw…"));
        bool inAnyMenu = false;
        for (QMenu* menu : exportWindow.findChildren<QMenu*>()) {
            if (menu->actions().contains(exportAction)) {
                inAnyMenu = true;
            }
        }
        ctx.Check(exportAction && inAnyMenu, QStringLiteral("The export Excalidraw action sits in the file menu"),
                  QStringLiteral("action=%1 menu=%2").arg(exportAction ? 1 : 0).arg(inAnyMenu ? 1 : 0));

        exportWindow.View()->SetMode(ToolMode::EDIT);
        CanvasScene* scene = exportWindow.findChild<CanvasScene*>();
        auto* copiedShape = ShapeFactory::Create(ShapeType::RECTANGLE);
        copiedShape->SetContentSize(QSizeF(100.0, 70.0));
        copiedShape->setPos(QPointF(60.0, 60.0));
        if (scene) {
            scene->AddItemsWithUndo({copiedShape}, QStringLiteral("Add copy source"));
            copiedShape->setSelected(true);
        }
        QApplication::processEvents();
        QAction* copyAction = FindActionByObjectName(&exportWindow, QStringLiteral("CopyItemsAction"));
        if (copyAction) {
            copyAction->trigger();
            QApplication::processEvents();
        }
        const QMimeData* copiedMime = QApplication::clipboard()->mimeData();
        ctx.Check(
            copiedMime && copiedMime->hasFormat(QStringLiteral("application/vnd.excalidraw+json")),
            QStringLiteral("Copy still writes the Excalidraw clipboard (pasteable at excalidraw.com)"),
            QStringLiteral("mime=%1").arg(copiedMime ? copiedMime->formats().join(QStringLiteral(";")) : QString()));
        QApplication::clipboard()->clear();
    }

    // 默认键位映射：按通用软件标准或直觉核对每个动作唯一的那个键。
    {
        MainWindow shortcutWindow;

        QAction* copyAction = FindActionByObjectName(&shortcutWindow, QStringLiteral("CopyItemsAction"));
        QAction* cutAction = FindActionByObjectName(&shortcutWindow, QStringLiteral("CutItemsAction"));
        QAction* pasteAction = FindActionByObjectName(&shortcutWindow, QStringLiteral("PasteItemsAction"));
        ctx.Check(copyAction && copyAction->shortcut() == QKeySequence(QStringLiteral("Ctrl+C")),
                  QStringLiteral("Copy binds Ctrl+C"));
        ctx.Check(cutAction && cutAction->shortcut() == QKeySequence(QStringLiteral("Ctrl+X")),
                  QStringLiteral("Cut binds Ctrl+X"));
        ctx.Check(pasteAction && pasteAction->shortcut() == QKeySequence(QStringLiteral("Ctrl+V")),
                  QStringLiteral("Paste binds Ctrl+V"));

        ctx.Check(FindActionByText(&shortcutWindow, MWText("View mode")) &&
                      FindActionByText(&shortcutWindow, MWText("View mode"))->shortcut() ==
                          QKeySequence(QStringLiteral("H")),
                  QStringLiteral("Overview / hand mode binds H"));
        ctx.Check(FindActionByText(&shortcutWindow, MWText("Edit mode")) &&
                      FindActionByText(&shortcutWindow, MWText("Edit mode"))->shortcut() ==
                          QKeySequence(QStringLiteral("V")),
                  QStringLiteral("Select / edit mode binds V (the PS / Figma pointer tool)"));
        ctx.Check(FindActionByText(&shortcutWindow, MWText("Brush mode")) &&
                      FindActionByText(&shortcutWindow, MWText("Brush mode"))->shortcut() ==
                          QKeySequence(QStringLiteral("B")),
                  QStringLiteral("Brush mode binds B"));
        ctx.Check(FindActionByText(&shortcutWindow, MWText("Insert text…")) &&
                      FindActionByText(&shortcutWindow, MWText("Insert text…"))->shortcut() ==
                          QKeySequence(QStringLiteral("Ctrl+T")),
                  QStringLiteral("Insert text binds Ctrl+T"));

        QAction* insertAction = FindActionByText(&shortcutWindow, MWText("Insert images…"));
        ctx.Check(insertAction && insertAction->shortcut() == QKeySequence(QStringLiteral("Ctrl+I")),
                  QStringLiteral("Insert images binds Ctrl+I"));

        QAction* redoAction = FindActionByText(&shortcutWindow, MWText("Redo"));
        ctx.Check(redoAction && redoAction->shortcut() == QKeySequence(QStringLiteral("Ctrl+Y")),
                  QStringLiteral("Redo binds Ctrl+Y"));

        QAction* zoomInAction = FindActionByText(&shortcutWindow, MWText("Zoom in"));
        ctx.Check(zoomInAction && zoomInAction->shortcut() == QKeySequence(QStringLiteral("Ctrl+=")),
                  QStringLiteral("Zoom in binds Ctrl+="));

        QAction* deleteAction = FindActionByText(&shortcutWindow, MWText("Delete selected items"));
        ctx.Check(deleteAction && deleteAction->shortcut() == QKeySequence(QStringLiteral("Delete")),
                  QStringLiteral("Delete binds Delete"));

        QAction* fitAction = FindActionByText(&shortcutWindow, MWText("Back to overview"));
        ctx.Check(fitAction && fitAction->shortcut() == QKeySequence(QStringLiteral("Ctrl+0")),
                  QStringLiteral("Back to overview binds Ctrl+0"));

        QAction* quitAction = FindActionByText(&shortcutWindow, MWText("Quit"));
        ctx.Check(quitAction && quitAction->shortcut() == QKeySequence(QStringLiteral("Alt+F4")),
                  QStringLiteral("Quit binds Alt+F4"));

        QAction* gridAction = FindActionByText(&shortcutWindow, MWText("Helper grid"));
        ctx.Check(gridAction && gridAction->shortcut() == QKeySequence(QStringLiteral("Ctrl+'")),
                  QStringLiteral("The grid toggle binds Ctrl+'"));
    }
}
