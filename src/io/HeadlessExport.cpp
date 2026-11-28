#include "io/HeadlessExport.h"

#include "app/CommandLineOptions.h"
#include "io/ExcalidrawFormat.h"
#include "io/ExportWriter.h"
#include "scene/CanvasScene.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTextStream>

namespace {

QString SuffixFor(const QString& format)
{
    if (format == QStringLiteral("jpeg")) {
        return QStringLiteral("jpg");
    }
    return format;
}

QString WriterFormatFor(const QString& format)
{
    return format == QStringLiteral("jpeg") ? QStringLiteral("JPEG") : QStringLiteral("PNG");
}

QString OutputPath(const QString& base, const QString& format)
{
    const QString suffix = SuffixFor(format);
    if (base.endsWith(QLatin1Char('.') + suffix, Qt::CaseInsensitive)) {
        return base;
    }
    return base + QLatin1Char('.') + suffix;
}

bool LoadScene(const QString& path, CanvasScene* scene, QString* errorOut)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly)) {
        *errorOut = QStringLiteral("cannot open %1").arg(QDir::toNativeSeparators(path));
        return false;
    }
    QJsonParseError parseError;
    const QJsonDocument document = QJsonDocument::fromJson(file.readAll(), &parseError);
    if (parseError.error != QJsonParseError::NoError || !document.isObject()) {
        *errorOut = QStringLiteral("bad JSON at %1/%2: %3")
                        .arg(parseError.offset)
                        .arg(file.size())
                        .arg(parseError.errorString());
        return false;
    }

    QJsonObject root = document.object();
    if (Excalidraw::IsScene(root)) {
        // 无头模式不弹「是否保留位图」，统一保留，保证输出与交互式导入一致。
        root = Excalidraw::SceneToStoryBoard(root, nullptr, true);
        if (root.isEmpty()) {
            *errorOut = QStringLiteral("Excalidraw scene has no supported elements");
            return false;
        }
    }
    return scene->FromJson(root, errorOut);
}

} // namespace

int RunHeadlessCanvasExport(const CommandLineOptions& options)
{
    QTextStream err(stderr);
    if (options.exportCanvasPath.isEmpty()) {
        err << "missing --export-canvas <file.sbcanvas>\n";
        return 2;
    }

    CanvasScene scene;
    QString error;
    if (!LoadScene(options.exportCanvasPath, &scene, &error)) {
        err << "export failed: " << error << '\n';
        return 1;
    }

    const QString input = QFileInfo(options.exportCanvasPath).absoluteFilePath();
    QString base = options.exportOutPath.isEmpty()
                       ? QFileInfo(input).absolutePath() + QLatin1Char('/') + QFileInfo(input).completeBaseName()
                       : options.exportOutPath;
    const QStringList formats =
        options.exportFormats.isEmpty() ? QStringList{QStringLiteral("png")} : options.exportFormats;
    // --export-dpi 换算成场景比例：96 DPI 即 1:1，像素尺寸 = 画板尺寸 × dpi / 96。
    const qreal scale = qBound(1.0, options.exportDpi, 1200.0) / 96.0;
    const QRectF area = scene.CanvasRect();

    for (const QString& rawFormat : formats) {
        const QString format = rawFormat.trimmed().toLower();
        if (format != QStringLiteral("png") && format != QStringLiteral("jpeg") && format != QStringLiteral("jpg") &&
            format != QStringLiteral("pdf") && format != QStringLiteral("svg")) {
            err << "unknown format: " << rawFormat << '\n';
            return 2;
        }
        const QString normalized = format == QStringLiteral("jpg") ? QStringLiteral("jpeg") : format;
        const QString path = OutputPath(base, normalized);
        bool ok = false;
        if (normalized == QStringLiteral("pdf")) {
            ExportWriter::VectorPage page;
            page.scene = &scene;
            page.area = area;
            page.scale = scale;
            ok = ExportWriter::WriteVectorPdf(path, {page}, QFileInfo(base).completeBaseName(), &error);
        } else if (normalized == QStringLiteral("svg")) {
            ok = ExportWriter::WriteSvg(path, &scene, area, scale, -1, &error);
        } else {
            QImage image = ExportWriter::RenderPage(&scene, area, scale);
            if (normalized == QStringLiteral("jpeg")) {
                image = ExportWriter::OnWhite(image);
            }
            ok = ExportWriter::WriteImage(path, image, WriterFormatFor(normalized), &error);
        }
        if (!ok) {
            err << "export failed: " << path << ": " << error << '\n';
            return 1;
        }
        QTextStream(stdout) << path << '\n';
    }
    return 0;
}
