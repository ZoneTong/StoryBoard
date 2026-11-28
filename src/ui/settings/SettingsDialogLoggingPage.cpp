#include "ui/settings/SettingsDialogLoggingPage.h"

#include "app/LogService.h"
#include "ui/settings/SettingsDialog.h"

#include <QComboBox>
#include <QDesktopServices>
#include <QDir>
#include <QFileDialog>
#include <QFormLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QUrl>

SettingsDialogLoggingPage::SettingsDialogLoggingPage(const AppSettings& settings, QWidget* parent) : QWidget(parent)
{
    m_group = new QGroupBox(SettingsDialog::tr("Logging"), this);
    auto* form = new QFormLayout(m_group);
    form->setContentsMargins(12, 16, 12, 10);
    form->setSpacing(8);
    form->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);

    m_levelCombo = new QComboBox(m_group);
    m_levelCombo->setObjectName(QStringLiteral("LogLevelCombo"));
    m_levelCombo->setFixedHeight(30);
    // 下拉框不必撑满整行：限宽后右侧留白，标签与控件对齐更整齐。
    m_levelCombo->setMaximumWidth(320);
    m_levelCombo->addItem(SettingsDialog::tr("Errors only"), static_cast<int>(LogLevel::LOG_ERROR));
    m_levelCombo->addItem(SettingsDialog::tr("Errors and warnings"), static_cast<int>(LogLevel::LOG_WARNING));
    m_levelCombo->addItem(SettingsDialog::tr("Events and above"), static_cast<int>(LogLevel::LOG_EVENT));
    m_levelCombo->addItem(SettingsDialog::tr("Informational and above"), static_cast<int>(LogLevel::LOG_INFO));
    m_levelCombo->addItem(SettingsDialog::tr("Debug (verbose)"), static_cast<int>(LogLevel::LOG_DEBUG));
    // 每一项都写清额外包含什么，避免“数字越大越详细”这一步还要靠猜。
    m_levelCombo->setItemData(0, SettingsDialog::tr("Only software errors are written."), Qt::ToolTipRole);
    m_levelCombo->setItemData(
        1, SettingsDialog::tr("Errors plus warnings. Successful canvas operations and item events stay hidden."),
        Qt::ToolTipRole);
    m_levelCombo->setItemData(2, SettingsDialog::tr("Adds item creation, deletion and property changes."),
                              Qt::ToolTipRole);
    m_levelCombo->setItemData(
        3, SettingsDialog::tr("Adds successful canvas actions: new, open, save, switch and close."), Qt::ToolTipRole);
    m_levelCombo->setItemData(4, SettingsDialog::tr("Adds low-level debug output for troubleshooting."),
                              Qt::ToolTipRole);
    m_levelCombo->setCurrentIndex(m_levelCombo->findData(static_cast<int>(settings.logLevel)));
    form->addRow(SettingsDialog::tr("Log detail level"), m_levelCombo);

    auto* hint = new QLabel(
        SettingsDialog::tr("Item property changes are events. Successful canvas operations are informational."),
        m_group);
    hint->setObjectName(QStringLiteral("DialogHint"));
    hint->setWordWrap(true);
    // 说明文字放在控件列下方，和上面的输入框左边缘对齐。
    form->addRow(QString(), hint);

    // 目录行与画布页一致：只读框回显当前位置，靠「更改…」换目录，换完下一条日志就写进新目录。
    m_logDirectory = settings.logDirectory.isEmpty() ? LogService::DefaultDirectory() : settings.logDirectory;
    m_dirEdit = new QLineEdit(m_group);
    m_dirEdit->setObjectName(QStringLiteral("LogDirectoryEdit"));
    m_dirEdit->setReadOnly(true);
    m_changeButton = new QPushButton(SettingsDialog::tr("Change…"), m_group);
    m_changeButton->setObjectName(QStringLiteral("LogDirectoryChangeButton"));
    auto* openButton = new QPushButton(SettingsDialog::tr("Open folder"), m_group);
    auto* pathRow = new QHBoxLayout();
    pathRow->setSpacing(8);
    pathRow->addWidget(m_dirEdit, 1);
    pathRow->addWidget(m_changeButton);
    pathRow->addWidget(openButton);
    connect(m_changeButton, &QPushButton::clicked, this, [this]() {
        const QString dir = QFileDialog::getExistingDirectory(this, SettingsDialog::tr("Choose log folder"),
                                                              m_logDirectory, QFileDialog::ShowDirsOnly);
        if (dir.isEmpty()) {
            return;
        }
        m_logDirectory = QDir::cleanPath(dir);
        RefreshDirectoryRow();
    });
    connect(openButton, &QPushButton::clicked, this, [this]() {
        QDir().mkpath(m_logDirectory);
        QDesktopServices::openUrl(QUrl::fromLocalFile(m_logDirectory));
    });
    form->addRow(SettingsDialog::tr("Log folder"), pathRow);

    auto* pathHint =
        new QLabel(SettingsDialog::tr("Takes effect right away; logs already written stay in the old folder. "
                                      "The default folder is used again when you restore defaults."),
                   m_group);
    pathHint->setObjectName(QStringLiteral("DialogHint"));
    pathHint->setWordWrap(true);
    form->addRow(QString(), pathHint);
    RefreshDirectoryRow();
}

void SettingsDialogLoggingPage::WriteTo(AppSettings& settings) const
{
    settings.logLevel = static_cast<LogLevel>(m_levelCombo->currentData().toInt());
    // 与默认目录一致就存空串，换回默认时不留下死路径。
    settings.logDirectory = m_logDirectory == LogService::DefaultDirectory() ? QString() : m_logDirectory;
}

void SettingsDialogLoggingPage::RefreshDirectoryRow()
{
    if (!m_dirEdit) {
        return;
    }
    const QString native = QDir::toNativeSeparators(m_logDirectory);
    m_dirEdit->setText(native);
    m_dirEdit->setCursorPosition(0);
    m_dirEdit->setToolTip(native);
}

void SettingsDialogLoggingPage::Reset(const AppSettings& defaults)
{
    m_levelCombo->setCurrentIndex(m_levelCombo->findData(static_cast<int>(defaults.logLevel)));
    m_logDirectory = LogService::DefaultDirectory();
    RefreshDirectoryRow();
}
