#include "ui/settings/SettingsDialogCanvasPage.h"

#include "ui/icons/IconFactory.h"
#include "ui/settings/SettingsDialog.h"

#include <QCheckBox>
#include <QColorDialog>
#include <QDir>
#include <QFileDialog>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSignalBlocker>
#include <QSpinBox>

SettingsDialogCanvasPage::SettingsDialogCanvasPage(const AppSettings& settings, QWidget* parent) : QWidget(parent)
{
    m_canvasColor = settings.canvasColor;

    m_group = new QGroupBox(SettingsDialog::tr("Canvas"), this);
    auto* form = new QFormLayout(m_group);
    form->setContentsMargins(12, 16, 12, 10);
    form->setSpacing(8);

    auto* sizeRow = new QHBoxLayout();
    sizeRow->setSpacing(8);
    m_canvasWidthSpin = new QSpinBox(m_group);
    m_canvasWidthSpin->setRange(200, 12000);
    // 棋盘格边长固定 64px，画布宽高按格对齐；输入任意值也会在应用时吸附到 64 的整数倍。
    m_canvasWidthSpin->setSingleStep(64);
    m_canvasWidthSpin->setValue(static_cast<int>(settings.canvasSize.width()));
    m_canvasWidthSpin->setSuffix(QStringLiteral(" px"));
    m_canvasWidthSpin->setFixedHeight(30);
    m_canvasWidthSpin->setToolTip(
        SettingsDialog::tr("Changing the canvas size does not move existing items; undo restores it. "
                           "The width is snapped to a multiple of the 64 px checkerboard cell."));
    auto* multiply = new QLabel(QStringLiteral("×"), m_group);
    m_canvasHeightSpin = new QSpinBox(m_group);
    m_canvasHeightSpin->setRange(200, 12000);
    m_canvasHeightSpin->setSingleStep(64);
    m_canvasHeightSpin->setValue(static_cast<int>(settings.canvasSize.height()));
    m_canvasHeightSpin->setSuffix(QStringLiteral(" px"));
    m_canvasHeightSpin->setFixedHeight(30);
    m_canvasHeightSpin->setToolTip(
        SettingsDialog::tr("Changing the canvas size does not move existing items; undo restores it. "
                           "The height is snapped to a multiple of the 64 px checkerboard cell."));
    sizeRow->addWidget(m_canvasWidthSpin, 1);
    sizeRow->addWidget(multiply);
    sizeRow->addWidget(m_canvasHeightSpin, 1);
    form->addRow(SettingsDialog::tr("Canvas size"), sizeRow);

    m_canvasColorButton = new QPushButton(m_group);
    m_canvasColorButton->setIconSize(QSize(18, 18));
    RefreshColorButton(m_canvasColorButton, m_canvasColor);
    connect(m_canvasColorButton, &QPushButton::clicked, this, [this]() {
        const QColor color = QColorDialog::getColor(
            m_canvasColor, this, SettingsDialog::tr("Choose canvas surround color"), QColorDialog::DontUseNativeDialog);
        if (!color.isValid()) {
            return;
        }
        m_canvasColor = color;
        RefreshColorButton(m_canvasColorButton, m_canvasColor);
        emit canvasColorChosen(color);
    });
    form->addRow(SettingsDialog::tr("Canvas surround color"), m_canvasColorButton);

    m_originalDir =
        settings.canvasesDirectory.isEmpty() ? AppSettings::DefaultCanvasesDir() : settings.canvasesDirectory;
    m_canvasesDir = m_originalDir;
    m_dirEdit = new QLineEdit(QDir::toNativeSeparators(m_canvasesDir), m_group);
    m_dirEdit->setObjectName(QStringLiteral("CanvasDirectoryEdit"));
    m_dirEdit->setReadOnly(true);
    m_dirEdit->setCursorPosition(0);
    m_changeButton = new QPushButton(SettingsDialog::tr("Change…"), m_group);
    m_changeButton->setObjectName(QStringLiteral("CanvasDirectoryChangeButton"));
    auto* openButton = new QPushButton(SettingsDialog::tr("Open folder"), m_group);
    auto* storageRow = new QHBoxLayout();
    storageRow->setSpacing(8);
    storageRow->addWidget(m_dirEdit, 1);
    storageRow->addWidget(m_changeButton);
    storageRow->addWidget(openButton);
    connect(m_changeButton, &QPushButton::clicked, this, [this]() {
        const QString dir =
            QFileDialog::getExistingDirectory(this, SettingsDialog::tr("Choose canvas folder"), m_canvasesDir);
        if (dir.isEmpty()) {
            return;
        }
        SetCanvasesDirectory(dir);
        emit CanvasesDirChosen(m_canvasesDir);
    });
    connect(openButton, &QPushButton::clicked, this, &SettingsDialogCanvasPage::openFolderRequested);
    form->addRow(SettingsDialog::tr("Canvas storage"), storageRow);

    // 恢复目录只有一处：崩溃后的临时备份写在这里，启动扫描也从这里读。
    m_recoveryDir =
        settings.recoveryDirectory.isEmpty() ? AppSettings::DefaultRecoveryDir() : settings.recoveryDirectory;
    m_recoveryEdit = new QLineEdit(m_group);
    m_recoveryEdit->setObjectName(QStringLiteral("RecoveryDirectoryEdit"));
    m_recoveryEdit->setReadOnly(true);
    m_recoveryButton = new QPushButton(SettingsDialog::tr("Change…"), m_group);
    m_recoveryButton->setObjectName(QStringLiteral("RecoveryDirectoryChangeButton"));
    auto* recoveryRow = new QHBoxLayout();
    recoveryRow->setSpacing(8);
    recoveryRow->addWidget(m_recoveryEdit, 1);
    recoveryRow->addWidget(m_recoveryButton);
    connect(m_recoveryButton, &QPushButton::clicked, this, [this]() {
        const QString dir =
            QFileDialog::getExistingDirectory(this, SettingsDialog::tr("Choose recovery folder"), m_recoveryDir);
        if (!dir.isEmpty()) {
            SetRecoveryDirectory(dir);
        }
    });
    m_recoveryEdit->setToolTip(
        SettingsDialog::tr("Where unsaved work is backed up after a crash. Only this folder is written and scanned."));
    form->addRow(SettingsDialog::tr("Recovery folder"), recoveryRow);
    RefreshRecoveryRow();

    // 迁移是一次性动作：只在目录换到别处时才有意义，默认不勾。
    m_migrateCheck = new QCheckBox(SettingsDialog::tr("Move everything from the old folder (images and "
                                                      "subfolders included)"),
                                   m_group);
    m_migrateCheck->setObjectName(QStringLiteral("CanvasDirectoryMigrateCheck"));
    form->addRow(QString(), m_migrateCheck);
    RefreshDirectoryRow();
}

void SettingsDialogCanvasPage::WriteTo(AppSettings& settings) const
{
    // 与默认目录一致就存空串：CanvasesDir() 空值回落默认，用户换回默认时不留下死路径。
    settings.canvasesDirectory = m_canvasesDir == AppSettings::DefaultCanvasesDir() ? QString() : m_canvasesDir;
    // 换成默认目录同样存空串：RecoveryDir() 空值回落默认。
    settings.recoveryDirectory = m_recoveryDir == AppSettings::DefaultRecoveryDir() ? QString() : m_recoveryDir;
    // 需求 16：画布宽高必须是棋盘格的整数倍，不接受半格；这里吸附到最近的 64 倍数。
    constexpr int CELL = 64;
    const int width = qMax(CELL, qRound(m_canvasWidthSpin->value() / static_cast<qreal>(CELL)) * CELL);
    const int height = qMax(CELL, qRound(m_canvasHeightSpin->value() / static_cast<qreal>(CELL)) * CELL);
    settings.canvasSize = QSizeF(width, height);
}

void SettingsDialogCanvasPage::SetCanvasesDirectory(const QString& dir)
{
    if (dir.isEmpty()) {
        return;
    }
    m_canvasesDir = QDir::cleanPath(dir);
    RefreshDirectoryRow();
}

void SettingsDialogCanvasPage::SetRecoveryDirectory(const QString& dir)
{
    if (dir.isEmpty()) {
        return;
    }
    m_recoveryDir = QDir::cleanPath(dir);
    RefreshRecoveryRow();
}

void SettingsDialogCanvasPage::RefreshRecoveryRow()
{
    if (!m_recoveryEdit) {
        return;
    }
    const QString native = QDir::toNativeSeparators(m_recoveryDir);
    m_recoveryEdit->setText(native);
    m_recoveryEdit->setCursorPosition(0);
    m_recoveryEdit->setToolTip(native);
}

void SettingsDialogCanvasPage::RefreshDirectoryRow()
{
    if (!m_dirEdit) {
        return;
    }
    const QString native = QDir::toNativeSeparators(m_canvasesDir);
    m_dirEdit->setText(native);
    m_dirEdit->setCursorPosition(0);
    m_dirEdit->setToolTip(native);
    if (m_migrateCheck) {
        // 同一目录没有可搬的东西；旧目录不存在时同样不给勾。
        const bool canMigrate = QDir(m_originalDir).exists() && m_canvasesDir != m_originalDir;
        const int entryCount =
            canMigrate ? QDir(m_originalDir)
                             .entryList(QDir::AllEntries | QDir::NoDotAndDotDot | QDir::Hidden | QDir::System)
                             .size()
                       : 0;
        m_migrateCheck->setEnabled(canMigrate && entryCount > 0);
        m_migrateCheck->setText(
            canMigrate ? SettingsDialog::tr("Move everything from the old folder (images and subfolders included) · "
                                            "%1 items")
                             .arg(entryCount)
                       : SettingsDialog::tr("Move everything from the old folder (images and subfolders included)"));
        if (!m_migrateCheck->isEnabled()) {
            const QSignalBlocker blocker(m_migrateCheck);
            m_migrateCheck->setChecked(false);
        }
    }
}

void SettingsDialogCanvasPage::Reset(const AppSettings& defaults)
{
    m_canvasWidthSpin->setValue(static_cast<int>(defaults.canvasSize.width()));
    m_canvasHeightSpin->setValue(static_cast<int>(defaults.canvasSize.height()));
    m_canvasColor = defaults.canvasColor;
    RefreshColorButton(m_canvasColorButton, m_canvasColor);
    // m_originalDir 记的是“打开对话框时实际用的旧目录”，迁移判定的可用性、条目计数
    // 都以它为基准（真正搬迁的源目录由 SettingsDialog 另存）。恢复默认只该改目标目录，
    // 连基准一起写回默认值会让判定按一个错误（甚至不存在）的目录算。
    SetCanvasesDirectory(AppSettings::DefaultCanvasesDir());
    SetRecoveryDirectory(AppSettings::DefaultRecoveryDir());
}

void SettingsDialogCanvasPage::SetCanvasColor(const QColor& color)
{
    if (!color.isValid()) {
        return;
    }
    m_canvasColor = color;
    RefreshColorButton(m_canvasColorButton, m_canvasColor);
}

void SettingsDialogCanvasPage::RefreshColorButton(QPushButton* button, const QColor& color)
{
    button->setIcon(IconFactory::MakeColor(color, 18));
    const QString text =
        color.alpha() < 255 ? color.name(QColor::HexArgb).toUpper() : color.name(QColor::HexRgb).toUpper();
    button->setText(text);
}
