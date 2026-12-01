#pragma once

#include "items/text/TextItem.h"

#include <QObject>
#include <QPointer>

class CanvasScene;
class CanvasView;
class QTextEdit;
class TextItem;

// 画布内联文字编辑：在选中的文字图元上盖一个输入框，正文随图元字体与当前缩放显示，
// 打开时焦点直接落在正文末尾；回车提交、Shift+Enter 换行、Esc 放弃修改。
class CanvasTextEditor : public QObject {
  public:
    CanvasTextEditor(CanvasView* view, CanvasScene* scene);

    // 打开内联编辑；已有编辑先提交。返回是否确实打开了。
    bool BeginEdit(TextItem* item);
    // 新建态：图元已经挂进场景但还没进撤销栈，提交时非空才补一条"添加图元"记录，
    // 空正文直接丢弃，画布上不留空文字图元。
    bool BeginNewItemEdit(TextItem* item);
    void Commit();
    void Cancel();
    bool IsEditing() const { return m_edit != nullptr && m_item != nullptr; }
    // 画布缩放 / 平移后重新贴合图元：不跟的话输入框会浮在原位置，看着像两处文字。
    void SyncToView();

  protected:
    bool eventFilter(QObject* watched, QEvent* event) override;

  private:
    bool BeginEditInternal(TextItem* item);
    void CloseEditor();
    // 输入过程中把正文实时写回图元，提交时撤销记录仍以打开编辑前的状态为基准。
    void ApplyPreview();
    // 编辑框跟着图元内容框走：换行或长行变高变宽时输入框同步放大，第二行不会看不见。
    void SyncEditorGeometry();
    // 输入框字号按当前缩放换算成屏幕像素，缩放变化时重算。
    void ApplyEditorFont();
    // 新建态提交：空正文丢弃，非空补一条添加记录。
    void CommitNewItem(TextItem* item, const QString& text);
    // 编辑后正文变空：图元不该继续存在，还原成编辑前的正文后整条删除（可撤销）。
    void DeleteEmptiedItem(TextItem* item, const TextItemState& before);

    CanvasView* m_view = nullptr;
    CanvasScene* m_scene = nullptr;
    QPointer<TextItem> m_item;
    QTextEdit* m_edit = nullptr;
    TextItemState m_originalState;
    bool m_hasOriginalState = false;
    bool m_newItem = false;
    bool m_closing = false;
};
