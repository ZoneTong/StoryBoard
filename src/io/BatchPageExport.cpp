#include "io/BatchPageExport.h"

#include "app/TestMode.h"
#include "io/ExportWriter.h"
#include "ui/mainwindow/MainWindow.h"

#include <QApplication>
#include <QDesktopServices>
#include <QDir>
#include <QFileInfo>
#include <QImage>
#include <QMessageBox>
#include <QPushButton>
#include <QStatusBar>
#include <QStringList>
#include <QUrl>

namespace {

// 与 ImportExportController 相同的报错出口：自检（离屏）时不许弹模态框。
void ReportWarning(QWidget* parent, const QString& title, const QString& text)
{
    if (TestMode::IsSelfTestMode()) {
        qWarning("self-test suppressed dialog [%s]: %s", qUtf8Printable(title), qUtf8Printable(text));
        return;
    }
    QMessageBox::warning(parent, title, text);
}

QString PageLabel(const ExportDialog::Page& page, int oneBasedIndex)
{
    const QString name = page.name.trimmed();
    if (name.isEmpty()) {
        return MainWindow::tr("Page %1").arg(oneBasedIndex);
    }
    return MainWindow::tr("Page %1 (%2)").arg(oneBasedIndex).arg(name);
}

} // namespace

BatchPageExport::BatchPageExport(MainWindow* window, const ExportDialog::Options& options)
    : m_window(window), m_options(options)
{
}

void BatchPageExport::Run()
{
    const int pageCount = m_options.pages.size();
    if (pageCount <= 0) {
        ReportWarning(m_window, MainWindow::tr("Export failed"), MainWindow::tr("There is no open canvas to export."));
        return;
    }

    const bool singleDocument = m_options.format == QStringLiteral("PDF");

    // 逐页渲染可能较慢：整段挂忙碌光标，避免看起来像卡死；完成后再恢复。
    QApplication::setOverrideCursor(Qt::WaitCursor);
    const bool exported = singleDocument ? WritePdfVector() : WriteSequence();
    QApplication::restoreOverrideCursor();
    if (!exported) {
        return;
    }

    const QString location =
        singleDocument ? m_options.filePath : QFileInfo(m_options.pages.constFirst().path).absolutePath();
    m_window->Settings().lastExportDir = QFileInfo(location).absolutePath();
    m_window->Settings().Save();
    ShowCompletion(location, singleDocument);
}

bool BatchPageExport::WritePdfVector()
{
    QList<ExportWriter::VectorPage> pages;
    pages.reserve(m_options.pages.size());
    for (int i = 0; i < m_options.pages.size(); ++i) {
        const ExportDialog::Page& page = m_options.pages.at(i);
        m_window->statusBar()->showMessage(
            MainWindow::tr("Exporting page %1 of %2…").arg(i + 1).arg(m_options.pages.size()));
        if (!page.scene || page.area.isEmpty()) {
            ReportWarning(m_window, MainWindow::tr("Export failed"),
                          MainWindow::tr("%1 could not be rendered.").arg(PageLabel(page, i + 1)));
            return false;
        }
        ExportWriter::VectorPage vectorPage;
        vectorPage.scene = page.scene;
        vectorPage.area = page.area;
        vectorPage.scale = page.scale;
        pages.append(vectorPage);
    }

    QString error;
    if (!ExportWriter::WriteVectorPdf(m_options.filePath, pages, MainWindow::tr("StoryBoard Canvas"), &error,
                                      m_options.style)) {
        ReportWarning(m_window, MainWindow::tr("Export failed"),
                      MainWindow::tr("Could not export the canvases:\n%1\n\n%2")
                          .arg(QDir::toNativeSeparators(m_options.filePath), error));
        return false;
    }
    m_window->statusBar()->showMessage(
        MainWindow::tr("Exported %1 page(s): %2").arg(pages.size()).arg(QFileInfo(m_options.filePath).fileName()),
        5000);
    return true;
}

bool BatchPageExport::WriteSequence()
{
    const bool keepAlpha = m_options.format == QStringLiteral("PNG");
    const bool keepVector = m_options.format == QStringLiteral("SVG");
    QStringList written;
    for (int i = 0; i < m_options.pages.size(); ++i) {
        const ExportDialog::Page& page = m_options.pages.at(i);
        if (page.path.isEmpty()) {
            ReportWarning(m_window, MainWindow::tr("Export failed"),
                          MainWindow::tr("%1 has no output path.").arg(PageLabel(page, i + 1)));
            return false;
        }
        m_window->statusBar()->showMessage(
            MainWindow::tr("Exporting page %1 of %2…").arg(i + 1).arg(m_options.pages.size()));
        QString error;
        bool writtenOk = false;
        if (keepVector) {
            writtenOk = ExportWriter::WriteSvg(page.path, page.scene, page.area, page.scale, -1, &error,
                                               m_options.style, i + 1, m_options.pages.size());
        } else {
            const QImage raw = ExportWriter::RenderPage(page.scene, page.area, page.scale);
            if (raw.isNull()) {
                ReportWarning(m_window, MainWindow::tr("Export failed"),
                              MainWindow::tr("%1 could not be rendered.").arg(PageLabel(page, i + 1)));
                return false;
            }
            const QImage image = keepAlpha ? raw : ExportWriter::OnWhite(raw);
            writtenOk = ExportWriter::WriteImage(page.path, image, m_options.format, &error, m_options.style, i + 1,
                                                 m_options.pages.size());
        }
        if (!writtenOk) {
            ReportWarning(m_window, MainWindow::tr("Export failed"),
                          MainWindow::tr("Could not export the canvas:\n%1\n\n%2")
                              .arg(QDir::toNativeSeparators(page.path), error));
            return false;
        }
        written.append(page.path);
    }

    const QString folder = QFileInfo(written.constFirst()).absolutePath();
    m_window->statusBar()->showMessage(MainWindow::tr("Exported %1 page file(s)").arg(written.size()), 5000);
    return true;
}

void BatchPageExport::ShowCompletion(const QString& location, bool singleDocument)
{
    if (TestMode::IsSelfTestMode()) {
        return;
    }

    const int pageCount = m_options.pages.size();
    QString folder;
    QMessageBox box(m_window);
    box.setIcon(QMessageBox::Information);
    box.setWindowTitle(MainWindow::tr("Export complete"));
    if (singleDocument) {
        folder = QFileInfo(location).absolutePath();
        box.setText(MainWindow::tr("All %1 pages were exported successfully.").arg(pageCount));
        box.setInformativeText(QDir::toNativeSeparators(location));
    } else {
        folder = location;
        box.setText(MainWindow::tr("All %1 pages were exported successfully.").arg(pageCount));
        box.setInformativeText(
            MainWindow::tr("%1 file(s) in\n%2").arg(pageCount).arg(QDir::toNativeSeparators(folder)));
    }

    QPushButton* openFolderButton = box.addButton(MainWindow::tr("Open folder"), QMessageBox::ActionRole);
    box.addButton(MainWindow::tr("Done"), QMessageBox::RejectRole);
    box.exec();
    if (box.clickedButton() == openFolderButton) {
        QDesktopServices::openUrl(QUrl::fromLocalFile(folder));
    }
}
