#include "app/I18n.h"
#include "app/Settings.h"
#include "canvas/CanvasView.h"
#include "io/CustomShapeTemplates.h"
#include "items/CanvasTypes.h"
#include "items/lines/CurveItem.h"
#include "items/polygon/PolygonItem.h"
#include "items/shapes/ShapeAbstractItem.h"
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
#include <QEvent>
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

namespace {

QString MWText(const char* source)
{
    return QCoreApplication::translate("MainWindow", source);
}

} // namespace


void selftest::RunMainWindowFlowTests(Context& ctx)
{
    // End-to-end check of the actual MainWindow text flow. The modal text
    // dialog is filled and accepted by a timer while InsertTextAt() is running.
    {
        MainWindow window;
        window.resize(1200, 800);
        window.show();
        QApplication::processEvents();

        auto* modeBar = window.findChild<QToolBar*>(QStringLiteral("ModeToolBar"));
        if (modeBar) {
            // 需求：支持中英文界面，默认系统语言，可在设置里切换。
            ctx.Check(UiText(QStringLiteral("New canvas")) == MWText("New canvas"),
                      QStringLiteral("English source strings show in Chinese under the Chinese UI"));
            UiOverrideLanguage(UiLanguage::ENGLISH);
            ctx.Check(UiText(QStringLiteral("New canvas")) == QStringLiteral("New canvas") &&
                          UiText(QStringLiteral("Hexagon")) == QStringLiteral("Hexagon") &&
                          UiText(QStringLiteral("View mode")) == QStringLiteral("View mode"),
                      QStringLiteral("English source strings show under the English UI"),
                      UiText(QStringLiteral("New canvas")));
            UiRetranslateWidgetTree(&window);
            QStringList englishOrder;
            for (QAction* action : modeBar->actions()) {
                if (action && !action->isSeparator()) {
                    englishOrder.append(action->text());
                }
            }
            ctx.Check(englishOrder.contains(QStringLiteral("View mode")) &&
                          englishOrder.contains(QStringLiteral("Edit mode")) &&
                          englishOrder.contains(QStringLiteral("Brush mode")) &&
                          !englishOrder.contains(QStringLiteral("Text mode")),
                      QStringLiteral("The mode bar keeps only view / edit / brush"),
                      englishOrder.join(QStringLiteral(" / ")));
            QMenu* boolMenu = window.findChild<QMenu*>(QStringLiteral("BoolMenu"));
            QStringList boolTexts;
            if (boolMenu) {
                for (QAction* action : boolMenu->actions()) {
                    if (action && !action->isSeparator()) {
                        boolTexts.append(action->text());
                    }
                }
            }
            ctx.Check(boolMenu && boolMenu->title() == QStringLiteral("Merge shapes (Ctrl+M)") &&
                          boolTexts.contains(QStringLiteral("Union (U)")) &&
                          boolTexts.contains(QStringLiteral("Xor (X)")) &&
                          boolTexts.contains(QStringLiteral("Intersect (I)")) &&
                          boolTexts.contains(QStringLiteral("Subtract (S)")) &&
                          boolTexts.contains(QStringLiteral("Fragment (F)")) &&
                          boolTexts.contains(QStringLiteral("Split along line (L)")),
                      QStringLiteral("Switching to English keeps the shortcut suffix on merge and its sub-commands"),
                      boolTexts.join(QStringLiteral(" / ")));
            UiOverrideLanguage(UiLanguage::CHINESE);
            UiRetranslateWidgetTree(&window);

            // 切换语言后，走真实刷新路径（写设置 + applyUiLanguage）立即生效。
            UiOverrideLanguage(UiLanguage::SYSTEM); // 取消测试用的强制语言，才能验证设置生效
            const UiLanguage originalSetting = UiLanguageSetting();
            SetUiLanguageSetting(UiLanguage::ENGLISH);
            window.ApplyUiLanguage();
            const QString firstModeText = modeBar->actions().isEmpty() ? QString() : modeBar->actions().at(0)->text();
            QMenu* shapeMenu = window.findChild<QMenu*>(QStringLiteral("ShapeMenu"));
            const QString firstShapeText =
                shapeMenu && !shapeMenu->actions().isEmpty() ? shapeMenu->actions().at(0)->text() : QString();
            // 直角矩形入口撤掉后，菜单第一项是椭圆，圆角矩形预置项排在三角形之后。
            const QList<QAction*> shapeActions = shapeMenu ? shapeMenu->actions() : QList<QAction*>();
            int roundedIndex = -1;
            int triangleIndex = -1;
            for (int i = 0; i < shapeActions.size(); ++i) {
                if (shapeActions.at(i)->objectName() == QStringLiteral("ShapePreset_roundedRect")) {
                    roundedIndex = i;
                } else if (shapeActions.at(i)->objectName() == QStringLiteral("ShapeAction_triangle")) {
                    triangleIndex = i;
                }
            }
            ctx.Check(firstModeText == QStringLiteral("View mode") && firstShapeText == QStringLiteral("Ellipse") &&
                          triangleIndex >= 0 && roundedIndex == triangleIndex + 1,
                      QStringLiteral("The main UI turns English right after the switch"),
                      QStringLiteral("%1 / %2").arg(firstModeText, firstShapeText));
            SetUiLanguageSetting(originalSetting);
            UiOverrideLanguage(UiLanguage::CHINESE);
            window.ApplyUiLanguage();
            ctx.Check(modeBar->actions().at(0)->text() == MWText("View mode"),
                      QStringLiteral("Switching back restores Chinese"));

            // 形状菜单的预置项：菜单名与 tooltip 都是按 key 重译的，译文只存在于 ts 的
            // MainWindow 上下文里。运行期切回中文后必须仍是中文，落回英文说明 UiText 只查了
            // StoryBoard 一个上下文。
            {
                const QStringList presetNames{
                    QStringLiteral("ShapePreset_roundedRect"), QStringLiteral("ShapeAction_line"),
                    QStringLiteral("ShapePreset_lineArrow"),   QStringLiteral("ShapeAction_arc"),
                    QStringLiteral("ShapeAction_angle"),       QStringLiteral("ShapeAction_sine_wave"),
                    QStringLiteral("ShapePreset_braceLeft")};
                const auto hasCjk = [](const QString& text) {
                    for (const QChar& ch : text) {
                        if (ch.unicode() >= 0x4E00 && ch.unicode() <= 0x9FFF) {
                            return true;
                        }
                    }
                    return false;
                };
                QStringList untranslated;
                for (const QString& name : presetNames) {
                    QAction* action = window.findChild<QAction*>(name);
                    if (!action) {
                        untranslated.append(name + QStringLiteral("(missing)"));
                        continue;
                    }
                    if (!hasCjk(action->text())) {
                        untranslated.append(name + QStringLiteral(":text=") + action->text());
                    }
                    if (!hasCjk(action->toolTip())) {
                        untranslated.append(name + QStringLiteral(":tip=") + action->toolTip());
                    }
                }
                ctx.Check(untranslated.isEmpty(),
                          QStringLiteral("Shape presets and their tooltips come back in Chinese"),
                          untranslated.join(QStringLiteral(" | ")));
            }

            // 线稿化模块已改成标准 tr()：译文走各自类名的上下文，中文界面下必须仍是中文。
            {
                LineArtDialog lineArtDialog{AppSettings()};
                QGroupBox* group = lineArtDialog.findChild<QGroupBox*>();
                ctx.Check(lineArtDialog.windowTitle() ==
                                  QCoreApplication::translate("LineArtDialog", "Image outline tracing") &&
                              group &&
                              group->title() == QCoreApplication::translate("LineArtDialog", "Image outline tracing"),
                          QStringLiteral("Line-art dialog tr() text shows Chinese under the Chinese UI"),
                          QStringLiteral("title=%1 group=%2")
                              .arg(lineArtDialog.windowTitle(), group ? group->title() : QString()));

                QStringList actionTexts;
                for (QAction* action : window.findChildren<QAction*>()) {
                    actionTexts.append(action->text());
                }
                ctx.Check(actionTexts.contains(MWText("Import outline image")),
                          QStringLiteral("The main UI line-art entry tr() text shows Chinese"));
            }

            // 设置弹窗的语言下拉：选 English 后 Language() 返回 English。
            {
                SettingsDialog dialog{AppSettings()};
                QComboBox* combo = dialog.findChild<QComboBox*>();
                if (combo) {
                    const int englishIndex = combo->findData(static_cast<int>(UiLanguage::ENGLISH));
                    combo->setCurrentIndex(englishIndex);
                    ctx.Check(dialog.Language() == UiLanguage::ENGLISH,
                              QStringLiteral("The settings dialog can pick English and returns that language"),
                              QStringLiteral("index=%1 language=%2")
                                  .arg(englishIndex)
                                  .arg(static_cast<int>(dialog.Language())));
                }
            }

            // 初始设置默认不显示辅助网格：新建配置对象与新建场景都应是关闭态，
            // 只有用户手动打开或旧配置里存了 view/grid=true 时才画网格。
            {
                AppSettings defaults;
                CanvasScene freshScene;
                ctx.Check(!defaults.showGrid && !freshScene.ShowGrid(),
                          QStringLiteral("Settings start with the helper grid off"),
                          QStringLiteral("settings=%1 scene=%2").arg(defaults.showGrid).arg(freshScene.ShowGrid()));
            }

            // 设置必须真的落到纯文本配置里：写盘 → 重新读取 → 每一项都对得上。
            {
                const QString configPath = AppSettings::SettingsFilePath();
                ctx.Check(configPath.endsWith(QStringLiteral("StoryBoard.ini")),
                          QStringLiteral("The config file is plain-text StoryBoard.ini"), configPath);
                // 本段会真写磁盘配置：先备份原文件，结束时还原，
                // 否则会污染同进程后续用例与用户自己的设置（画笔色、宽度等）。
                QByteArray originalConfig;
                const bool hadOriginalConfig = QFile::exists(configPath);
                {
                    QFile backup(configPath);
                    if (hadOriginalConfig && backup.open(QIODevice::ReadOnly | QIODevice::Text)) {
                        originalConfig = backup.readAll();
                    }
                }

                AppSettings written;
                written.brushColor = QColor(255, 128, 0, 255);
                written.brushWidth = 37;
                written.strokeSmoothing = 11;
                written.canvasSize = QSizeF(2400.0, 1500.0);
                // 默认已是关闭，这里写相反的值，读回来才对不上就说明持久化断了。
                written.showGrid = true;
                written.canvasColor = QColor(18, 22, 30, 255);
                written.lineArtColorLevels = 9;
                written.lineArtPaletteMerge = 70;
                written.lineArtAdjacentMerge = 30;
                written.lineArtMinRegionArea = 40;
                ctx.Check(written.Save() && QFileInfo::exists(configPath),
                          QStringLiteral("Settings are written into StoryBoard.ini"), configPath);

                AppSettings reloaded;
                reloaded.Load();
                const bool same =
                    reloaded.brushColor == written.brushColor && reloaded.brushWidth == written.brushWidth &&
                    reloaded.strokeSmoothing == written.strokeSmoothing && reloaded.canvasSize == written.canvasSize &&
                    reloaded.showGrid == written.showGrid && reloaded.canvasColor == written.canvasColor &&
                    reloaded.lineArtColorLevels == written.lineArtColorLevels &&
                    reloaded.lineArtPaletteMerge == written.lineArtPaletteMerge &&
                    reloaded.lineArtAdjacentMerge == written.lineArtAdjacentMerge &&
                    reloaded.lineArtMinRegionArea == written.lineArtMinRegionArea;
                ctx.Check(same, QStringLiteral("Re-reading yields the same settings"),
                          QStringLiteral("width=%1 smoothing=%2 grid=%3 levels=%4 minArea=%5")
                              .arg(reloaded.brushWidth)
                              .arg(reloaded.strokeSmoothing)
                              .arg(reloaded.showGrid)
                              .arg(reloaded.lineArtColorLevels)
                              .arg(reloaded.lineArtMinRegionArea));

                // 语言与其它设置共用一份文件，写语言不能把已保存的参数冲掉。
                ctx.Check(AppSettings::SetLanguageSetting(QStringLiteral("en")) &&
                              AppSettings::LanguageSetting() == QStringLiteral("en"),
                          QStringLiteral("The UI language goes into the same file"));
                AppSettings afterLanguage;
                afterLanguage.Load();
                ctx.Check(afterLanguage.brushWidth == 37 && afterLanguage.lineArtColorLevels == 9 &&
                              afterLanguage.lineArtMinRegionArea == 40,
                          QStringLiteral("Writing the language keeps the other settings"),
                          QStringLiteral("width=%1 levels=%2")
                              .arg(afterLanguage.brushWidth)
                              .arg(afterLanguage.lineArtColorLevels));
                AppSettings::SetLanguageSetting(QStringLiteral("system"));

                // 自定义快捷键：写进配置后重建窗口直接生效，提示里的键也跟着换。
                {
                    AppSettings shortcutSettings;
                    shortcutSettings.Load();
                    const QMap<QString, QString> originalShortcuts = shortcutSettings.shortcutOverrides;
                    shortcutSettings.shortcutOverrides.insert(QStringLiteral("Alt+F4"), QStringLiteral("Ctrl+Alt+Q"));
                    ctx.Check(shortcutSettings.Save(), QStringLiteral("Custom shortcuts are written into the file"));
                    AppSettings shortcutReloaded;
                    shortcutReloaded.Load();
                    ctx.Check(shortcutReloaded.shortcutOverrides.value(QStringLiteral("Alt+F4")) ==
                                  QStringLiteral("Ctrl+Alt+Q"),
                              QStringLiteral("Custom shortcuts read back"));
                    {
                        MainWindow shortcutWindow;
                        QAction* quitAction = nullptr;
                        for (QAction* action : shortcutWindow.findChildren<QAction*>()) {
                            if (action->text() == MWText("Quit")) {
                                quitAction = action;
                                break;
                            }
                        }
                        ctx.Check(quitAction && quitAction->shortcut() == QKeySequence(QStringLiteral("Ctrl+Alt+Q")),
                                  QStringLiteral("Custom shortcuts apply at start-up"),
                                  quitAction ? quitAction->shortcut().toString() : QString());
                        ctx.Check(quitAction && quitAction->statusTip().contains(QStringLiteral("Ctrl+Alt+Q")),
                                  QStringLiteral("The status bar hint follows the rebind"),
                                  quitAction ? quitAction->statusTip() : QString());
                    }
                    shortcutSettings.shortcutOverrides = originalShortcuts;
                    shortcutSettings.Save();
                }

                // 设置弹窗里改的线稿化参数必须经主窗口回写并落盘（曾经只改了弹窗内存副本）。
                {
                    MainWindow settingsWindow;
                    QAction* settingsAction = nullptr;
                    for (QAction* action : settingsWindow.findChildren<QAction*>()) {
                        if (action->text() == UiText(QStringLiteral("Settings…"))) {
                            settingsAction = action;
                            break;
                        }
                    }
                    bool dialogSeen = false;
                    bool dialogUpdated = false;
                    if (settingsAction) {
                        QTimer::singleShot(0, &settingsWindow, [&]() {
                            auto* dialog = settingsWindow.findChild<SettingsDialog*>();
                            if (!dialog) {
                                return;
                            }
                            dialogSeen = true;
                            QSpinBox* levels = dialog->findChild<QSpinBox*>(QStringLiteral("LineArtLevelsSpin"));
                            QSpinBox* minArea = dialog->findChild<QSpinBox*>(QStringLiteral("LineArtMinAreaSpin"));
                            if (levels && minArea) {
                                levels->setValue(8);
                                minArea->setValue(56);
                            }
                            if (auto* box = dialog->findChild<QDialogButtonBox*>()) {
                                dialogUpdated = box->button(QDialogButtonBox::Ok) != nullptr;
                                if (dialogUpdated) {
                                    box->button(QDialogButtonBox::Ok)->click();
                                }
                            }
                        });
                        settingsAction->trigger();
                    }
                    AppSettings fromDialog;
                    fromDialog.Load();
                    ctx.Check(dialogSeen && dialogUpdated && fromDialog.lineArtColorLevels == 8 &&
                                  fromDialog.lineArtMinRegionArea == 56,
                              QStringLiteral("Line-art settings from the dialog are written back and persist"),
                              QStringLiteral("seen=%1 ok=%2 levels=%3 minArea=%4")
                                  .arg(dialogSeen)
                                  .arg(dialogUpdated)
                                  .arg(fromDialog.lineArtColorLevels)
                                  .arg(fromDialog.lineArtMinRegionArea));
                }

                // 关窗时保存窗口几何：重开程序应当恢复成关闭前的尺寸，而不是默认 1440x900。
                {
                    bool closed = false;
                    {
                        MainWindow closeWindow;
                        closeWindow.show();
                        QApplication::processEvents();
                        closeWindow.resize(1280, 820);
                        QApplication::processEvents();
                        closed = closeWindow.close();
                    }
                    AppSettings afterClose;
                    afterClose.Load();
                    ctx.Check(closed && !afterClose.windowGeometry.isEmpty(),
                              QStringLiteral("Closing writes the window geometry into the file"),
                              QStringLiteral("closed=%1 bytes=%2").arg(closed).arg(afterClose.windowGeometry.size()));
                }

                // 还原自检前的配置文件（没有就删掉本次新建的），保持用例间与用户环境干净。
                if (hadOriginalConfig) {
                    QFile restore(configPath);
                    if (restore.open(QIODevice::WriteOnly | QIODevice::Truncate | QIODevice::Text)) {
                        restore.write(originalConfig);
                        restore.close();
                    }
                } else {
                    QFile::remove(configPath);
                }
            }
        }

        // 需求：原来的“导入图片”改名“插入图片”，并在“打开画布”后面加入“导入图片线稿化”。
        QMenu* fileMenu = nullptr;
        bool canvasMenuGone = true;
        for (QAction* action : window.menuBar()->actions()) {
            QMenu* menu = action ? action->menu() : nullptr;
            if (!menu) {
                continue;
            }
            if (menu->title() == MWText("&File")) {
                fileMenu = menu;
            } else if (menu->title() == MWText("&Canvas")) {
                canvasMenuGone = false;
            }
        }
        // 需求：画布菜单已并入插入菜单，菜单栏不再有画布一级菜单。
        ctx.Check(canvasMenuGone, QStringLiteral("No standalone canvas menu remains"));
        if (fileMenu) {
            QStringList entries;
            for (QAction* action : fileMenu->actions()) {
                if (action && !action->isSeparator()) {
                    entries.append(action->text());
                }
            }
            ctx.Check(!entries.contains(MWText("Insert images…")) && !entries.contains(QStringLiteral("Import image…")),
                      QStringLiteral("Insert images appears only in the insert menu"),
                      entries.join(QStringLiteral(" / ")));
        }

        // 需求：画板不再作为父菜单存在，它的设置、最近画布与画布文件夹直接并入文件菜单。
        bool boardTopLevel = false;
        for (QAction* action : window.menuBar()->actions()) {
            QMenu* menu = action ? action->menu() : nullptr;
            if (menu && menu->title() == MWText("&Board")) {
                boardTopLevel = true;
            }
        }
        ctx.Check(!boardTopLevel && window.findChild<QMenu*>(QStringLiteral("BoardMenu")) == nullptr,
                  QStringLiteral("No board menu or its submenus remain"));
        if (fileMenu) {
            const QList<QAction*> fileActions = fileMenu->actions();
            int settingsIndex = -1;
            int folderIndex = -1;
            QStringList entries;
            for (int i = 0; i < fileActions.size(); ++i) {
                QAction* action = fileActions.at(i);
                if (!action || action->isSeparator()) {
                    continue;
                }
                entries.append(action->text());
                if (action->text() == MWText("Settings…")) {
                    settingsIndex = i;
                } else if (action->text() == MWText("Open canvases folder")) {
                    folderIndex = i;
                }
            }
            ctx.Check(settingsIndex >= 0 && folderIndex >= 0,
                      QStringLiteral("Settings and the canvases folder sit straight in the file menu"),
                      entries.join(QStringLiteral(" / ")));
        }

        // 文字不占模式位：插入动作直接开内联输入，输入非空才成为图元。
        QAction* insertTextAction = nullptr;
        for (QAction* action : window.findChildren<QAction*>()) {
            if (action->objectName() == QStringLiteral("InsertTextAction")) {
                insertTextAction = action;
            }
        }
        ctx.Check(insertTextAction && insertTextAction->shortcut() == QKeySequence(QStringLiteral("Ctrl+T")),
                  QStringLiteral("The insert text action binds Ctrl+T and stays out of the mode group"));
        // 全局可用：面板拖成浮窗、全屏 HUD 激活时也要能插文字，所以是应用级作用域。
        ctx.Check(insertTextAction && insertTextAction->shortcutContext() == Qt::ApplicationShortcut,
                  QStringLiteral("Insert text stays reachable from any window of the app"));
        QUndoStack* undoStack = window.Scene()->UndoStack();
        const int undoBefore = undoStack ? undoStack->count() : 0;
        if (insertTextAction) {
            // 不输入正文就收笔：不得留下图元，也不得往撤销栈里塞命令。
            insertTextAction->trigger();
            QApplication::processEvents();
            window.View()->EndTextEdit();
            QApplication::processEvents();
            ctx.Check(window.Scene()->CanvasItemCount() == 0 && (!undoStack || undoStack->count() == undoBefore),
                      QStringLiteral("An empty inline text leaves no item and no undo record"),
                      QStringLiteral("count=%1 undo=%2")
                          .arg(window.Scene()->CanvasItemCount())
                          .arg(undoStack ? undoStack->count() : -1));
            // 收回的输入框是 deleteLater，先把它清掉，后面 findChild 才不会拿到旧框。
            QCoreApplication::sendPostedEvents(nullptr, QEvent::DeferredDelete);
            insertTextAction->trigger();
        }
        QApplication::processEvents();
        auto* inlineEditor = window.View()->findChild<QTextEdit*>(QStringLiteral("CanvasTextEditor"));
        ctx.Check(inlineEditor != nullptr, QStringLiteral("Insert text opens the inline editor right on the canvas"));
        if (inlineEditor) {
            inlineEditor->setPlainText(QStringLiteral("Inline body"));
            QApplication::processEvents();
        }
        window.View()->EndTextEdit();
        QApplication::processEvents();

        ctx.Check(window.Scene()->CanvasItemCount() == 1, QStringLiteral("Inserting text end to end creates an item"));
        TextItem* createdText = nullptr;
        if (window.Scene()->CanvasItemCount() == 1) {
            createdText = dynamic_cast<TextItem*>(window.Scene()->CanvasItems().constFirst());
        }
        ctx.Check(createdText && createdText->TextContent() == QStringLiteral("Inline body"),
                  QStringLiteral("The inline body becomes the item body"));
        ctx.Check(createdText && createdText->TextColor() == window.View()->BrushColor() &&
                      createdText->LayerId() == window.Scene()->ActiveLayerId() &&
                      window.Scene()->LayerHeightsUnique(createdText->LayerId()),
                  QStringLiteral("The text takes the chosen color at a unique height"));
        ctx.Check(window.View()->mode() == ToolMode::EDIT, QStringLiteral("Inserting text switches to edit mode"));

        QAction* heightUpAction = nullptr;
        QAction* heightDownAction = nullptr;
        const QList<QAction*> windowActions = window.findChildren<QAction*>();
        for (QAction* action : windowActions) {
            if (action->text().startsWith(MWText("Height +1 (stack up)"))) {
                heightUpAction = action;
            } else if (action->text().startsWith(MWText("Height -1 (stack down)"))) {
                heightDownAction = action;
            }
        }
        ctx.Check(heightUpAction && heightUpAction->shortcut() == QKeySequence(Qt::Key_BracketRight) &&
                      heightDownAction && heightDownAction->shortcut() == QKeySequence(Qt::Key_BracketLeft),
                  QStringLiteral("The edit menu exposes the ] / [ height shortcuts"));
        // 菜单文字里不该再手写方括号：QAction 自己会把快捷键显示在右侧，写一遍就成了两份。
        ctx.Check(heightUpAction && !heightUpAction->text().contains(QLatin1Char(']')) && heightDownAction &&
                      !heightDownAction->text().contains(QLatin1Char('[')),
                  QStringLiteral("The height entries carry no literal brackets"),
                  heightUpAction ? heightUpAction->text() : QString());

        if (createdText) {
            createdText->setSelected(true);
        }
        QApplication::processEvents();
        if (createdText && heightUpAction && heightDownAction) {
            const int heightBeforeShortcut = createdText->ZOrder();
            heightUpAction->trigger();
            ctx.Check(createdText->ZOrder() == heightBeforeShortcut + 1,
                      QStringLiteral("] raises the selected item height"));
            heightDownAction->trigger();
            ctx.Check(createdText->ZOrder() == heightBeforeShortcut,
                      QStringLiteral("[ lowers the selected item height"));
        }

        // 双击只做单选：查看模式不选中，编辑模式只单选该图元，任何模式都不弹窗。
        if (createdText) {
            window.View()->SetMode(ToolMode::VIEW);
            QApplication::processEvents();
            const QPoint textPoint = window.View()->mapFromScene(createdText->SceneContentRect().center());
            QMouseEvent textDoubleClick(QEvent::MouseButtonDblClick, QPointF(textPoint),
                                        QPointF(window.View()->viewport()->mapToGlobal(textPoint)), Qt::LeftButton,
                                        Qt::LeftButton, Qt::NoModifier);
            QApplication::sendEvent(window.View()->viewport(), &textDoubleClick);
            QApplication::processEvents();
            ctx.Check(QApplication::activeModalWidget() == nullptr,
                      QStringLiteral("View-mode double-click no longer opens the property window"));

            window.View()->SetMode(ToolMode::EDIT);
            QApplication::processEvents();
            const QPoint editPoint = window.View()->mapFromScene(createdText->SceneContentRect().center());
            QMouseEvent editDoubleClick(QEvent::MouseButtonDblClick, QPointF(editPoint),
                                        QPointF(window.View()->viewport()->mapToGlobal(editPoint)), Qt::LeftButton,
                                        Qt::LeftButton, Qt::NoModifier);
            QApplication::sendEvent(window.View()->viewport(), &editDoubleClick);
            QApplication::processEvents();
            ctx.Check(createdText->isSelected() && window.Scene()->selectedItems().size() == 1,
                      QStringLiteral("Edit-mode double-click only selects that item"));
        }
    }
}
