// 画布复制：把当前画布整份序列化后装进新会话，顺带处理副本命名与未保存标记。
// 与打开 / 保存同属文档层，但复制不碰磁盘，因此单独一个翻译单元，控制 DocumentController 的行数。
#include "app/CanvasSession.h"
#include "app/CanvasTabsController.h"
#include "app/DocumentController.h"
#include "app/TestMode.h"
#include "canvas/CanvasView.h"
#include "scene/CanvasScene.h"
#include "ui/mainwindow/MainWindow.h"

#include <QMessageBox>
#include <QStatusBar>
#include <QString>
#include <QTimer>
#include <QUndoStack>

namespace {

// 与 DocumentController 一致的报错出口：自检（离屏）时不弹模态框。
void ReportDuplicateWarning(QWidget* parent, const QString& title, const QString& text)
{
    if (TestMode::IsSelfTestMode()) {
        qWarning("self-test suppressed dialog [%s]: %s", qUtf8Printable(title), qUtf8Printable(text));
        return;
    }
    QMessageBox::warning(parent, title, text);
}

} // namespace

void DocumentController::DuplicateCanvas()
{
    if (!m_window->m_tabs || !m_window->m_view || !m_window->m_scene) {
        return;
    }
    CanvasSession* source = m_window->m_tabs->Current();
    if (!source || !source->Scene()) {
        return;
    }
    // 先把正在画的笔画收尾，复制到的是完整的一帧。
    m_window->m_view->FinishCurrentStroke();

    // 新会话先不激活：装载失败时整页撤掉，不留一个空标签在用户眼前闪一下。
    CanvasSession* copy = m_window->m_tabs->CreateSession(false);
    QString error;
    if (!copy || !copy->Scene()) {
        return;
    }
    if (!copy->Scene()->FromJson(source->Scene()->ToJson(), &error)) {
        m_window->m_tabs->RemoveSession(copy);
        ReportDuplicateWarning(m_window, MainWindow::tr("Duplicate canvas"),
                               MainWindow::tr("Could not duplicate the canvas:\n%1").arg(error));
        return;
    }
    // 网格是视图偏好，不随画布文件走，但复制品应该和原件看起来一致。
    copy->Scene()->SetShowGrid(source->Scene()->ShowGrid());
    // 复制品是独立画布：换新 uid，日志里不会和原件混成同一份画布。
    copy->Scene()->SetCanvasUid(QString());
    copy->SetDisplayNameOverride(CopyNameFor(source->DisplayName()));
    // 内容已经存在但还没有文件路径、撤销栈也是空的：打标记让它算未保存。
    copy->MarkUnsaved();
    copy->Undo()->setClean();

    m_window->m_tabs->SetCurrent(copy);
    if (copy->View()) {
        copy->View()->SetMode(ToolMode::VIEW);
        CanvasView* view = copy->View();
        QTimer::singleShot(0, view, [view]() { view->FitAll(); });
    }
    m_window->statusBar()->showMessage(MainWindow::tr("Duplicated canvas: %1").arg(copy->DisplayName()), 3000);
}

QString DocumentController::CopyNameFor(const QString& baseName) const
{
    // 副本标记单独做成一条可翻译片段，复制「副本」时才能把旧标记剥掉再重新编号，
    // 否则连着复制两次会得到「… 副本 副本」。
    const QString marker = MainWindow::tr(" copy");
    QString base = baseName.isEmpty() ? MainWindow::tr("Untitled canvas") : baseName;
    if (const int at = base.indexOf(marker); at > 0) {
        base = base.left(at);
    }
    QString candidate = base + marker;
    if (!m_window->m_tabs) {
        return candidate;
    }
    auto taken = [this](const QString& name) {
        for (CanvasSession* session : m_window->m_tabs->Sessions()) {
            if (session && session->DisplayName() == name) {
                return true;
            }
        }
        return false;
    };
    if (!taken(candidate)) {
        return candidate;
    }
    for (int number = 2; number < 1000; ++number) {
        candidate = base + marker + QStringLiteral(" ") + QString::number(number);
        if (!taken(candidate)) {
            break;
        }
    }
    return candidate;
}
