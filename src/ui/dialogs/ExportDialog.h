#pragma once

#include "io/PageStyle.h"

#include <QDialog>
#include <QList>
#include <QRectF>
#include <QString>
#include <QStringList>

class CanvasScene;
class CanvasView;
class QCheckBox;
class QComboBox;
class QDoubleSpinBox;
class QFormLayout;
class QLabel;
class QLineEdit;

class ExportDialog : public QDialog {
    Q_OBJECT
  public:
    // 一页的输出口径：场景、显示名、落盘路径、导出范围与比例都在弹窗里定好，
    // 调用方拿到后只管逐页渲染与写盘。
    struct Page {
        CanvasScene* scene = nullptr;
        QString name;
        QString path;
        QRectF area;
        qreal scale = 1.0;
    };

    struct Options {
        QRectF area;
        qreal scale = 1.0;
        QString format;
        QString filePath;
        bool separateLayers = false;
        // 勾选过「自适应尺寸」时记下来，调用方写回设置，下次打开弹窗保持同一状态。
        bool fitViewSize = false;
        // 页眉页脚开关本身也回给调用方：关掉时不拿 style 的空值去覆盖已存的文字。
        bool decoration = false;
        QStringList filePaths;
        QList<int> layerIds;
        // 「全部打开的画布」档：pages 里按标签顺序一页一项；PDF 的 path 是同一个文档。
        bool allCanvases = false;
        QList<Page> pages;
        // 页眉页脚与页码：批量时按页序编号，单页与逐图层导出不带页码。
        PageStyle style;
    };

    explicit ExportDialog(CanvasScene* scene, const QString& startDirectory, QWidget* parent = nullptr,
                          CanvasView* view = nullptr, bool fitViewSize = false, const PageStyle& style = PageStyle(),
                          bool decoration = false);

    // 补充「全部打开的画布」候选：多于一份时才在弹窗里开放这一档。
    void SetPageSources(const QList<CanvasScene*>& scenes, const QStringList& names);

    Options options() const;

    // 只供自检清理进程内缓存，避免同一进程里的用例互相带入上一次弹窗的选择。
    static void ClearRememberedOptions();

  private:
    // 进程内会话记忆：每次弹窗关闭时写入，下一次构造时回填，不落配置文件。
    void ApplyRememberedOptions();
    void RememberOptions();
    QRectF SelectedArea() const;
    // 勾选「自适应尺寸」时按画布内容出图：范围取可见图元并集的最小包围框，比例取 1，
    // 于是输出像素恰好等于包围框的场景尺寸；没拿到场景时回退到下拉选的范围。
    QRectF ExportArea() const;
    qreal ExportScale() const;
    bool FitViewSelected() const;
    // 勾选状态变化后同步两个被接管的控件与尺寸标签。
    void ApplyFitViewState();
    bool BatchExportSelected() const;
    int BatchPageCount() const;
    // 单页的导出范围：批量导出时每张画布各取各的，口径与单页一致。
    QRectF PageArea(const CanvasScene* scene) const;
    // 批量导出时每一页的落盘路径；PDF 合并成一个文档，因此只返回一条。
    QStringList BatchOutputPaths() const;
    // 切换导出页档位后同步图层模式、路径行文案与尺寸标签。
    void ApplyPageScopeState();
    void UpdatePathRowLabel();
    QString SelectedFormat() const;
    QString FileFilter() const;
    bool SeparateLayersSelected() const;
    QStringList OutputFilePaths() const;
    QStringList TargetPaths() const;
    static QString LayerFileComponent(const QString& name, int layerId);
    static QString SafeFileComponent(const QString& name, const QString& fallback);
    static QString FormatSuffix(const QString& format);
    void UpdateEstimatedSize();
    // 页眉页脚开关联动：关掉时三个输入项一律置灰，导出也不写任何字。
    void ApplyDecorationState();
    bool DecorationSelected() const;
    void UpdatePathExtension();
    void BrowseForFile();
    void ValidateAndAccept();

    CanvasScene* m_scene = nullptr;
    CanvasView* m_view = nullptr;
    QFormLayout* m_form = nullptr;
    QComboBox* m_pageScopeCombo = nullptr;
    QComboBox* m_scopeCombo = nullptr;
    QComboBox* m_layerModeCombo = nullptr;
    QDoubleSpinBox* m_scaleSpin = nullptr;
    QComboBox* m_formatCombo = nullptr;
    QLineEdit* m_pathEdit = nullptr;
    QLabel* m_sizeLabel = nullptr;
    QLabel* m_pathLabel = nullptr;
    QCheckBox* m_fitViewCheck = nullptr;
    // 页眉页脚开关与页码并排在同一行，整行一起启用/置灰。
    QWidget* m_decorationRow = nullptr;
    QCheckBox* m_decorationCheck = nullptr;
    QLineEdit* m_headerEdit = nullptr;
    QLineEdit* m_footerEdit = nullptr;
    QCheckBox* m_pageNumberCheck = nullptr;
    QList<CanvasScene*> m_batchScenes;
    QStringList m_batchNames;
};
