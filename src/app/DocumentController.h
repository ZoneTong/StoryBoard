#pragma once

#include <QString>
#include <QStringList>
#include <functional>

class CanvasSession;
class MainWindow;

// 画布文档：新建 / 打开 / 保存 / 另存为，最近画布菜单与画布文件夹入口，
// 以及当前文件路径与窗口标题。图元数据本身仍由 CanvasScene 与撤销栈持有。
class DocumentController {
  public:
    explicit DocumentController(MainWindow* window);

    void NewCanvas();
    // 把当前画布整份复制成一个新标签（独立 uid、独立撤销栈，内容与图层原样带走）。
    void DuplicateCanvas();
    void OpenCanvasDialog();
    // 一次选多个文件：逐个开进标签，重复路径切到已有标签，坏文件汇总成一次提示。
    int OpenCanvasFiles(const QStringList& paths);
    bool OpenCanvasFile(const QString& path);
    bool LoadCanvasFile(const QString& path, bool showErrors, QString* errorOut = nullptr);
    bool SaveCanvas();
    bool SaveCanvasAs();
    // 双击标签后的改名入口：弹一次输入框，再交给 RenameCanvas 校验与落盘。
    void PromptRenameCanvas();
    // 只改名字、不动内容：未落盘的只换会话名；已保存的在原目录改文件名；
    // 目标重名或文件改不动时什么都不改，只回一条错误。
    bool RenameCanvas(CanvasSession* session, const QString& name, QString* errorOut = nullptr);
    // 自检注入：返回 false 表示取消，nameOut 是用户输入的原文。
    static void SetRenamePromptForTest(std::function<bool(const QString&, QString*)> prompt);
    // 画布目录搬家：把旧目录内容整体搬到新目录（失败不阻断），再把打开的画布与最近列表改到新路径。
    void MigrateCanvasesDirectory(const QString& fromDir, const QString& toDir);
    // 自检注入：返回 false 表示不搬，避免离屏下弹出确认框。
    static void SetMigrateConfirmForTest(std::function<bool(int)> confirm);
    void ExportExcalidraw();
    void ExportCustomShape();
    bool SaveToFile(const QString& path);
    bool MaybeSave();
    // 按会话询问未保存：保存会先切到该会话再落盘。
    bool MaybeSaveSession(CanvasSession* session);
    bool CloseCanvasSession(CanvasSession* session);
    // 关窗前逐页询问，任一取消返回 false。
    bool CloseAllCanvases();
    void UpdateCanvasesMenu();
    void OpenCanvasesFolder();
    void UpdateTitle();
    QString DocumentName() const;

  private:
    // 复制品名字：原名 + 「副本」，重名时递增编号。
    QString CopyNameFor(const QString& baseName) const;
    bool PromptRenameName(const QString& current, QString* nameOut);
    // 同目录改名；只改大小写时先落临时名再落到目标名。
    bool MoveCanvasFile(const QString& from, const QString& to, QString* errorOut);
    // 搬家后把「确实搬走」的会话路径与最近画布记录改到新目录；留在旧目录的画布
    // 路径不动，返回仍留在旧目录的打开画布数。
    int RelocateCanvasPaths(const QString& fromDir, const QString& toDir, const QStringList& movedRelativePaths);

    MainWindow* m_window = nullptr;
    static std::function<bool(const QString&, QString*)> s_renamePrompt;
    static std::function<bool(int)> s_migrateConfirm;
};
