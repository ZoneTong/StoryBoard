#pragma once

class CommandLineOptions;

// 无头导出：读 .sbcanvas / .excalidraw，按固定画板尺寸出图，不打开主窗口。
// 输出基名可省略；多格式共用同一基名换后缀，默认只出 PNG。
int RunHeadlessCanvasExport(const CommandLineOptions& options);
