#pragma once

#include "app/Settings.h"

#include <QColor>
#include <QWidget>

class QCheckBox;
class QGroupBox;
class QLineEdit;
class QPushButton;
class QSpinBox;

// 设置窗的画布页：画布尺寸、外围颜色与画布存储目录。目录行可改选，
// 「Open folder」动作交回外壳打开系统目录；改选后可勾选把旧目录内容整体搬过去。
class SettingsDialogCanvasPage : public QWidget {
    Q_OBJECT

  public:
    explicit SettingsDialogCanvasPage(const AppSettings& settings, QWidget* parent = nullptr);

    QGroupBox* Group() const { return m_group; }
    QPushButton* CanvasColorButton() const { return m_canvasColorButton; }
    QPushButton* ChangeDirectoryButton() const { return m_changeButton; }
    QCheckBox* MigrateCheck() const { return m_migrateCheck; }
    QPushButton* RecoveryChangeButton() const { return m_recoveryButton; }
    QString CanvasDirectory() const { return m_canvasesDir; }
    QString RecoveryDirectory() const { return m_recoveryDir; }

    void WriteTo(AppSettings& settings) const;
    void Reset(const AppSettings& defaults);
    void SetCanvasColor(const QColor& color);
    void SetCanvasesDirectory(const QString& dir);
    void SetRecoveryDirectory(const QString& dir);

  signals:
    void canvasColorChosen(const QColor& color);
    void CanvasesDirChosen(const QString& dir);
    void openFolderRequested();

  private:
    static void RefreshColorButton(QPushButton* button, const QColor& color);
    void RefreshDirectoryRow();
    void RefreshRecoveryRow();

    QGroupBox* m_group = nullptr;
    QSpinBox* m_canvasWidthSpin = nullptr;
    QSpinBox* m_canvasHeightSpin = nullptr;
    QPushButton* m_canvasColorButton = nullptr;
    QColor m_canvasColor;
    QLineEdit* m_dirEdit = nullptr;
    QPushButton* m_changeButton = nullptr;
    QCheckBox* m_migrateCheck = nullptr;
    QString m_canvasesDir;
    QString m_originalDir;
    QLineEdit* m_recoveryEdit = nullptr;
    QPushButton* m_recoveryButton = nullptr;
    QString m_recoveryDir;
};
