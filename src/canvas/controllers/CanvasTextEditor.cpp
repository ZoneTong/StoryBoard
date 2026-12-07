#include "canvas/controllers/CanvasTextEditor.h"

#include "canvas/CanvasView.h"
#include "items/CanvasItem.h"
#include "items/text/TextItem.h"
#include "scene/CanvasScene.h"
#include "scene/Commands.h"

#include <QEvent>
#include <QFont>
#include <QFrame>
#include <QKeyEvent>
#include <QPointF>
#include <QRectF>
#include <QTextCursor>
#include <QTextEdit>
#include <QTextOption>
#include <QUndoStack>

namespace {

// 输入框比图元外框稍大一圈，边框不至于把文字压住。
constexpr int EDITOR_MARGIN = 4;

} // namespace

CanvasTextEditor::CanvasTextEditor(CanvasView* view, CanvasScene* scene) : QObject(view), m_view(view), m_scene(scene)
{
    if (view) {
        QObject::connect(view, &CanvasView::zoomChanged, this, [this](qreal) { SyncToView(); });
    }
}

bool CanvasTextEditor::BeginEdit(TextItem* item)
{
    m_newItem = false;
    return BeginEditInternal(item);
}

bool CanvasTextEditor::BeginNewItemEdit(TextItem* item)
{
    m_newItem = false;
    if (!BeginEditInternal(item)) {
        return false;
    }
    m_newItem = true;
    return true;
}

bool CanvasTextEditor::BeginEditInternal(TextItem* item)
{
    Commit();
    if (!item || !m_view || !m_scene) {
        return false;
    }
    // 锁定图元（或所在图层不可写）不给进编辑态，任何入口都拦在这一处。
    if (!m_scene->IsItemEditable(item)) {
        return false;
    }
    m_item = item;
    m_originalState = item->State();
    m_hasOriginalState = true;
    m_edit = new QTextEdit(m_view->viewport());
    m_edit->setObjectName(QStringLiteral("CanvasTextEditor"));
    m_edit->setFrameStyle(QFrame::NoFrame);
    m_edit->setStyleSheet(QStringLiteral("QTextEdit { background: #FFFFFF; border: 1px solid #2563EB;"
                                         " border-radius: 2px; padding: 0 2px; }"));
    // 自由文字不软换行：图元本身按单行排，输入框里再折行就会出现"编辑时两行、提交后一行"。
    m_edit->setWordWrapMode(item->ContainerUid().isEmpty() ? QTextOption::NoWrap
                                                           : QTextOption::WrapAtWordBoundaryOrAnywhere);
    m_edit->setVerticalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    m_edit->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);

    ApplyEditorFont();
    m_edit->setPlainText(item->TextContent());

    SyncEditorGeometry();
    m_edit->show();
    m_edit->raise();
    m_edit->installEventFilter(this);
    QObject::connect(m_edit, &QTextEdit::textChanged, this, [this]() { ApplyPreview(); });
    // 焦点与光标都落到正文末尾：新建文字图元后可以直接接着打字。
    m_edit->setFocus(Qt::OtherFocusReason);
    QTextCursor cursor = m_edit->textCursor();
    cursor.movePosition(QTextCursor::End);
    m_edit->setTextCursor(cursor);
    return true;
}

void CanvasTextEditor::Commit()
{
    if (!m_edit || !m_item || m_closing) {
        return;
    }
    m_closing = true;
    const QString text = m_edit->toPlainText();
    TextItem* item = m_item.data();
    const bool isNewItem = m_newItem;
    const TextItemState before = m_hasOriginalState ? m_originalState : (item ? item->State() : TextItemState());
    CloseEditor();
    m_hasOriginalState = false;
    m_newItem = false;
    if (!item || !m_scene) {
        m_closing = false;
        return;
    }
    if (isNewItem) {
        CommitNewItem(item, text);
        if (m_view) {
            m_view->setFocus();
        }
        m_closing = false;
        return;
    }
    // 没有正文的文字图元不该存在：清空提交等同于删除，撤销回到清空前的正文。
    if (text.trimmed().isEmpty()) {
        DeleteEmptiedItem(item, before);
        if (m_view) {
            m_view->setFocus();
        }
        m_closing = false;
        return;
    }
    // 预览已经把正文写回图元，撤销记录的起点必须用打开编辑前的快照。
    if (text != before.text && m_scene && m_scene->UndoStack()) {
        TextItemState after = item->State();
        after.text = text;
        after.baseSize = TextItem::Measure(text, after.font);
        after.size = after.baseSize;
        // 容器文字按容器宽度重新折行，撤销/重做也恢复同一份排版尺寸。
        if (!item->ContainerUid().isEmpty()) {
            CanvasItem* container = m_scene->ItemByUid(item->ContainerUid());
            if (container) {
                const QRectF rect = container->mapRectToScene(container->ContentRect());
                TextItem probe;
                probe.SetTextFormat(text, after.font, after.color);
                after.size = probe.ContainerLayoutSize(rect.width());
                after.pos = QPointF(rect.left(), rect.center().y() - after.size.height() / 2.0);
            }
        }
        m_scene->UndoStack()->push(new TextItemCommand(m_scene, item, before, after, tr("Edit text")));
    }
    if (m_view) {
        m_view->setFocus();
    }
    m_closing = false;
}

void CanvasTextEditor::Cancel()
{
    if (m_closing) {
        return;
    }
    m_closing = true;
    // 新建态按 Esc 等于没插入：这份空图元直接摘掉，撤销栈里不留记录。
    if (m_newItem) {
        TextItem* item = m_item.data();
        m_newItem = false;
        m_hasOriginalState = false;
        CloseEditor();
        if (item) {
            if (m_scene && item->scene() == m_scene) {
                m_scene->removeItem(item);
            }
            delete item;
        }
        if (m_view) {
            m_view->setFocus();
        }
        m_closing = false;
        return;
    }
    // 预览已写回图元，Esc 要退回打开编辑前的正文与尺寸。
    if (m_item && m_hasOriginalState) {
        m_item->ApplyState(m_originalState);
    }
    m_hasOriginalState = false;
    CloseEditor();
    if (m_view) {
        m_view->setFocus();
    }
    m_closing = false;
}

void CanvasTextEditor::ApplyPreview()
{
    if (!m_item || !m_edit) {
        return;
    }
    TextItem* item = m_item.data();
    item->SetTextFormat(m_edit->toPlainText(), item->TextFont(), item->TextColor());
    if (!item->ContainerUid().isEmpty() && m_scene) {
        CanvasItem* container = m_scene->ItemByUid(item->ContainerUid());
        if (container) {
            const QRectF rect = container->mapRectToScene(container->ContentRect());
            const QSizeF size = item->ContainerLayoutSize(rect.width());
            item->SetContentSize(size);
            item->setPos(QPointF(rect.left(), rect.center().y() - size.height() / 2.0));
        }
    }
    SyncEditorGeometry();
}

void CanvasTextEditor::ApplyEditorFont()
{
    if (!m_edit || !m_item || !m_view) {
        return;
    }
    // 字体按图元字号 × 当前缩放换算成屏幕像素，看到的字与画布上的字一样大。
    QFont font = m_item->TextFont();
    const qreal zoom = m_view->Zoom();
    const int pixel = qMax(8, qRound(qMax<qreal>(1.0, font.pointSizeF()) * zoom));
    if (m_edit->font().pixelSize() == pixel) {
        return;
    }
    font.setPixelSize(pixel);
    m_edit->setFont(font);
}

void CanvasTextEditor::SyncToView()
{
    if (!m_edit || !m_item || !m_view) {
        return;
    }
    ApplyEditorFont();
    SyncEditorGeometry();
}

void CanvasTextEditor::SyncEditorGeometry()
{
    if (!m_edit || !m_item || !m_view) {
        return;
    }
    const int minHeight = qMax(8, m_edit->font().pixelSize()) + 2 * EDITOR_MARGIN + 4;
    QRect box = m_view->mapFromScene(m_item->mapRectToScene(m_item->ContentRect())).boundingRect();
    box = box.adjusted(-EDITOR_MARGIN, -EDITOR_MARGIN, EDITOR_MARGIN, EDITOR_MARGIN);
    box.setWidth(qMax(box.width(), 160));
    box.setHeight(qMax(box.height(), minHeight));
    if (box != m_edit->geometry()) {
        m_edit->setGeometry(box);
    }
    m_edit->ensureCursorVisible();
}

void CanvasTextEditor::CommitNewItem(TextItem* item, const QString& text)
{
    if (!m_scene || !item) {
        return;
    }
    if (text.trimmed().isEmpty()) {
        // 没输入就等于没插入：不进撤销栈，直接摘掉这份空图元。
        if (item->scene() == m_scene) {
            m_scene->removeItem(item);
        }
        delete item;
        return;
    }
    if (!m_scene->UndoStack()) {
        return;
    }
    // 正文已经随预览写进图元，这里只补一条"添加文字"的撤销记录。
    m_scene->UndoStack()->push(new AddItemCommand(m_scene, item, tr("Add text")));
}

void CanvasTextEditor::DeleteEmptiedItem(TextItem* item, const TextItemState& before)
{
    if (!m_scene) {
        return;
    }
    // 先把正文还原成编辑前的样子再删：撤销回来的是一个有正文的图元，不是空壳。
    item->ApplyState(before);
    m_scene->RemoveItemsWithUndo({item});
}

void CanvasTextEditor::CloseEditor()
{
    if (!m_edit) {
        return;
    }
    QTextEdit* edit = m_edit;
    m_edit = nullptr;
    m_item = nullptr;
    edit->removeEventFilter(this);
    edit->hide();
    edit->deleteLater();
}

namespace {

// 输入框真正要用到的键：纯输入、移动与删除，加上剪贴板 / 撤销这一组。
// 别的一概不认领——否则 Ctrl+F、Ctrl+S 这类窗口级动作在打字时全被吞掉。
bool IsTextEditingKey(const QKeyEvent* keyEvent)
{
    const Qt::KeyboardModifiers modifiers = keyEvent->modifiers() & ~Qt::KeyboardModifier(Qt::KeypadModifier);
    if (keyEvent->key() >= Qt::Key_F1 && keyEvent->key() <= Qt::Key_F35) {
        return false; // 功能键留给窗口级动作，打字时也不该被输入框截走
    }
    if (modifiers == Qt::NoModifier || modifiers == Qt::ShiftModifier) {
        return true;
    }
    if (modifiers != Qt::ControlModifier && modifiers != (Qt::ControlModifier | Qt::ShiftModifier)) {
        return false;
    }
    switch (keyEvent->key()) {
    case Qt::Key_A:
    case Qt::Key_C:
    case Qt::Key_V:
    case Qt::Key_X:
    case Qt::Key_Z:
    case Qt::Key_Y:
    case Qt::Key_Backspace:
    case Qt::Key_Delete:
    case Qt::Key_Left:
    case Qt::Key_Right:
    case Qt::Key_Up:
    case Qt::Key_Down:
    case Qt::Key_Home:
    case Qt::Key_End:
        return true;
    default:
        return false;
    }
}

} // namespace

bool CanvasTextEditor::eventFilter(QObject* watched, QEvent* event)
{
    if (watched == m_edit && event->type() == QEvent::ShortcutOverride) {
        // 就地编辑期间，打字要用的键要让给输入框：否则 Ctrl+A 会变成“全选画布图元”、
        // Delete 会删掉图元、Ctrl+Z 撤销的是上一条画布命令。接受 ShortcutOverride 就是
        // 告诉快捷键系统“这个键我来处理”；其余组合键不认领，窗口级动作照常触发。
        auto* keyEvent = static_cast<QKeyEvent*>(event);
        if (!IsTextEditingKey(keyEvent)) {
            return false;
        }
        event->accept();
        return true;
    }
    if (watched == m_edit && event->type() == QEvent::KeyPress) {
        QKeyEvent* keyEvent = static_cast<QKeyEvent*>(event);
        if (keyEvent->key() == Qt::Key_Escape) {
            Cancel();
            return true;
        }
        if (keyEvent->key() == Qt::Key_Return || keyEvent->key() == Qt::Key_Enter) {
            // Excalidraw 口径：回车提交，Shift+Enter 在正文里换行。
            if (keyEvent->modifiers() & Qt::ShiftModifier) {
                return false;
            }
            Commit();
            return true;
        }
    }
    if (watched == m_edit && event->type() == QEvent::FocusOut) {
        Commit();
    }
    return QObject::eventFilter(watched, event);
}
