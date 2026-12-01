#include "app/CommandLineOptions.h"
#include "io/HeadlessExport.h"
#include "selftest/core/SelfTest.h"
#include "selftest/core/SelfTestContext.h"
#include "selftest/core/SelftestEntries.h"

#include <QDir>
#include <QFileInfo>
#include <QImageReader>
#include <QTemporaryDir>

void selftest::RunHeadlessExportTests(Context& ctx)
{
    // 1) 多格式、输出基名与 DPI 解析。
    {
        const CommandLineOptions options = CommandLineOptions::Parse(
            {QStringLiteral("StoryBoard"), QStringLiteral("--export-canvas"), QStringLiteral("in.sbcanvas"),
             QStringLiteral("--export-out"), QStringLiteral("out/base"), QStringLiteral("--export-formats"),
             QStringLiteral("PNG, pdf,svg,png"), QStringLiteral("--export-dpi"), QStringLiteral("192")});
        ctx.Check(options.exportCanvas && options.exportCanvasPath == QStringLiteral("in.sbcanvas"),
                  QStringLiteral("export toggle and input path"), options.exportCanvasPath);
        ctx.Check(options.exportOutPath == QStringLiteral("out/base"), QStringLiteral("output base name"),
                  options.exportOutPath);
        const QStringList expectedFormats = {QStringLiteral("png"), QStringLiteral("pdf"), QStringLiteral("svg")};
        ctx.Check(options.exportFormats == expectedFormats, QStringLiteral("Formats deduplicate and lowercase"),
                  options.exportFormats.join(QLatin1Char(',')));
        ctx.Check(qFuzzyCompare(options.exportDpi, 192.0), QStringLiteral("DPI parsing"),
                  QString::number(options.exportDpi));
    }

    // 2) 未给格式和 DPI：格式留空由执行侧回落 png，DPI 保持 96。
    {
        const CommandLineOptions options = CommandLineOptions::Parse(
            {QStringLiteral("StoryBoard"), QStringLiteral("--export-canvas"), QStringLiteral("in.sbcanvas")});
        ctx.Check(options.exportFormats.isEmpty() && qFuzzyCompare(options.exportDpi, 96.0),
                  QStringLiteral("Defaults to png / 96 DPI"),
                  QStringLiteral("%1 / %2").arg(options.exportFormats.size()).arg(options.exportDpi));
    }

    // 3) 端到端：演示画布按固定画板尺寸出 PNG，96 DPI 时像素等于画板尺寸。
    {
        QTemporaryDir dir;
        const QString canvas = dir.filePath(QStringLiteral("demo.sbcanvas"));
        ctx.Check(Demo::Write(canvas), QStringLiteral("build the demo canvas"), canvas);
        const QString base = dir.filePath(QStringLiteral("out"));
        const CommandLineOptions options = CommandLineOptions::Parse(
            {QStringLiteral("StoryBoard"), QStringLiteral("--export-canvas"), canvas, QStringLiteral("--export-out"),
             base, QStringLiteral("--export-formats"), QStringLiteral("png")});
        ctx.Check(RunHeadlessCanvasExport(options) == 0, QStringLiteral("Headless export returns 0"), QString());
        QImageReader reader(base + QStringLiteral(".png"));
        const QSize size = reader.size();
        ctx.Check(size == QSize(1600, 1000), QStringLiteral("The PNG size equals the board"),
                  QStringLiteral("%1x%2").arg(size.width()).arg(size.height()));
    }
}
