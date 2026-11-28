# StoryBoard 故事板

使用 **Qt 6 / C++17 / CMake** 编写的轻量故事板应用。一张画布由多个图层组成，图层里放曲线、直线、图片、文字和图形；画布保存为 UTF-8 JSON（`.sbcanvas`），可继续编辑，也可导出 PNG / JPEG / PDF。

![StoryBoard 界面](docs/screenshot.png)

## 功能

特色功能在前，常用文件、视图与设置能力精简放在末尾；快捷键统一见「快捷键」一节。

- **常见图形、曲线与自定义图形**：顶部工具栏和插入菜单提供 18 种图形，以及直线、直线箭头、花括号、弧线、正弦波；插入后可调大小、半轴、角度和描线。把 `.sbcanvas` 模板放进配置目录的 `shapes` 子目录，就会出现在「常见图形 → 自定义图形」，随包附 25 个儿童简笔画预设。
  ![工具栏上的常见图形按钮](docs/shape-toolbar.png)
- **合并图元与线条分割**：多选后在「编辑 → 合并」或编辑面板选择联合、组合、拆分、相交、剪除；用一条直线或曲线，可把有填充的图形分割成多块。
- **画笔与文字**：画笔模式按描线样式绘制曲线，`Ctrl+Shift+B` 简化拐点；文字模式在画布上插字，可绑定图形随容器折行。
- **文字排版**：编辑面板的 U / S 按钮给选中文字加下划线、删除线；三个对齐按钮控制左 / 中 / 右，V 切换单列竖排（标点转向，容器文字不参与竖排）。
- **图元锁定与链接**：编辑面板身份卡新增锁定勾选与链接行；锁定后图元仍可选中、查看属性，但不能拖动、缩放或改值，画布右上角显示小锁角标（导出不画），右键菜单也可锁定 / 解锁。链接非空时右键多出「打开链接」，导出 Excalidraw 时 link 一并带出。
- **图元与图片填充**：`Ctrl+I` 或插入菜单插入图片，图片随图元缩放旋转；有填充空间的图形还可用图片填充，支持拉伸、适应、平铺。
- **图片填充裁剪**：编辑图元卡的填充图片行可裁剪当前图片，拖八个把手选保留区域，框外压暗预览；裁剪只换像素，图元尺寸与摆放方式不变，可撤销，保存仍按内容哈希只留一份。
- **图片线稿化**：文件菜单「导入图片线稿化」把图片转成可编辑曲线，提供保留细节、均衡、线条干净、大块概括四档；贴边纯色底与渐变底整片扣掉，不沿底色描外框或同心环。
- **画布复制**：文件菜单「复制画布」（Ctrl+Shift+D）把当前画布整份开成新标签，图层、图元、背景与图片表一起带走；副本换新 uid、撤销栈清空、按未保存标注，重名自动编号为「副本 2」。
- **组合与对齐**：多选后可组合、嵌套，双击组内图元单独选中；支持六向对齐，以及三个以上图元的水平、垂直等间距。
- **整本导出**：`Ctrl+E` 的导出弹窗多出「导出页」档位，可选当前画布或全部打开的画布；全部页按标签顺序合成一个多页 PDF，导图片时按 `_01_画布名` 逐页编号落盘。
- **矢量导出**：导出格式新增 SVG，PDF 改由图元路径与文字直接落页，放大不糊；内嵌图片按画布内像素嵌入。
- **页眉页脚与页码**：导出弹窗可给每页加上下页边，页眉居中、页脚靠左、页码靠右（页脚为空时居中）；批量导出按页序自动编号，文字跨会话记住。
- **内嵌图片压缩**：插图、换图、换背景与保存时，图片只留显示尺寸 2 倍的像素，单边超过 4096 封顶；平铺模式保留原分辨率。`.sbcanvas` 体积随显示面积走，而不是原图分辨率。
- **自动备份与恢复**：画布有未保存改动时自动备份；异常退出后下次启动可选择恢复或忽略，保存、丢弃或关闭后备份自动清理。
- **常用文件与视图**：新建 / 打开 / 保存 / 另存为、最近画布、撤销 / 重做、复制 / 粘贴、缩放 / 平移；`F11` 全屏只留画布与悬浮工具栏，顶部仍显示当前画布名。
- **画布与设置**：标签栏右侧「＋」新建画布，双击标签改名（已保存画布直接改原文件，未命名画布保存时走另存为）；设置可改画布存储目录并整体迁移旧文件、选择界面语言、设置日志级别与目录。运行日志固定英文，默认只记错误与告警，每个画布独立一份并保留最近 14 天。
  ![画板配置](docs/settings.png)

## 快捷键

应用内「帮助 → 快捷键一览…」（`F1`）可按菜单分组查看并改键，冲突时提示占用者。下表只列常用项与自创键位。

| 类别 | 操作 | 快捷键 |
| --- | --- | --- |
| 文件 | 新建 / 打开 / 保存 / 另存为 | `Ctrl+N` / `Ctrl+O` / `Ctrl+S` / `Ctrl+Shift+S` |
| 文件 | 插入图片 / 导入图片线稿化 / 导出 | `Ctrl+I` / `Ctrl+L` / `Ctrl+E` |
| 模式 | 查看 / 编辑 / 画笔 / 文字 | `H` / `V` / `B` / `T` |
| 视图 | 全景 / 放大 / 缩小 / 实际大小 | `Ctrl+0` / `Ctrl+=`（副 `Ctrl++`） / `Ctrl+-` / `Ctrl+1` |
| 视图 | 辅助网格 | `Ctrl+'` |
| 视图 | 下一个 / 上一个画布 | `Ctrl+Tab`（副 `Ctrl+PageDown`） / `Ctrl+Shift+Tab`（副 `Ctrl+PageUp`） |
| 视图 | 直跳第 N 个画布 | `Ctrl+Shift+1..9` |
| 视图 | 关闭当前画布 | `Ctrl+F4` |
| 视图 | 图层面板 / 图元编辑面板 | `Alt+1` / `Alt+2` |
| 编辑 | 撤销 / 重做 | `Ctrl+Z` / `Ctrl+Y`（副 `Ctrl+Shift+Z`） |
| 编辑 | 复制 / 粘贴 / 副本 | `Ctrl+C` / `Ctrl+V` / `Ctrl+D` |
| 编辑 | 组合 / 取消组合 | `Ctrl+G` / `Ctrl+Shift+G` |
| 编辑 | 简化选中曲线 | `Ctrl+Shift+B` |
| 编辑 | 顺 / 逆时针旋转 45° | `Ctrl+R` / `Ctrl+Shift+R` |
| 编辑 | 调整层内高度（仅编辑模式） | `]` / `[` |
| 编辑 | 方向键微调（仅编辑模式） | `←` `→` `↑` `↓`，按住 `Shift` 单次 10 px |
| 其他 | 平移 / 取消 | 长按 `Space` 或中键拖动；`Esc` 取消笔画或清除选中 |

## 命令行

无参数启动进入图形界面；位置参数里第一个存在的 `.sbcanvas` 启动后直接打开：

```bash
StoryBoard.exe examples/demo-canvas.sbcanvas
```

### 图片线稿化

`--lineart 图片.png --lineart-out 输出.sbcanvas`：按当前档位转为曲线画布，默认均衡档、1 px 最细条带、线宽 1，长边超过 11800 px 等比缩小，四周留 20 px 边距；失败打印原因并返回非 0。参数与「设置 → 图片线稿化」一致，档位 0–3 对应保留细节 / 均衡（默认）/ 线条干净 / 大块概括：

| 档位 | 颜色级数 | 同色合并 | 相邻合并 | 最小色块 | 简化容差 |
| --- | --- | --- | --- | --- | --- |
| 保留细节 | 6 | 40 | 44 | 8 px | 0.5 px |
| 均衡（默认） | 6 | 48 | 48 | 12 px | 0.6 px |
| 线条干净 | 6 | 64 | 56 | 20 px | 0.8 px |
| 大块概括 | 6 | 80 | 56 | 32 px | 1.0 px |

四档默认值由离线相似度实验粗选（Sobel 边缘笔画重合度 f1 约 0.89–0.93）；颜色级数固定 6，差异在同色 / 相邻合并距离与简化容差。

```bash
StoryBoard.exe --lineart input.png                          # 输出 input.sbcanvas，均衡档
StoryBoard.exe --lineart input.png --lineart-out out.sbcanvas --lineart-preset 2
StoryBoard.exe --lineart input.png --lineart-min-area 40 --lineart-max-regions 800
```

档位外的 12 个细项可逐个覆盖（不传取档位默认值，均不写回配置文件）：

| 参数 | 含义 |
| --- | --- |
| `--lineart-max-side` | 处理时长边像素上限 |
| `--lineart-color-levels` | 每通道颜色量化级数，越小越易并块 |
| `--lineart-palette-colors` | 保留的主色数量上限 |
| `--lineart-palette-merge` | 同色合并距离（RGB 欧氏距离），吃掉抗锯齿过渡带 |
| `--lineart-adjacent-merge` | 相邻色块合并距离，只并空间相邻的碎块 |
| `--lineart-min-area` | 小于该像素面积的色块不描边 |
| `--lineart-max-regions` | 最多描多少块，0 不设上限 |
| `--lineart-adaptive` | `on` / `off`，色块过多时自动降处理尺寸重算 |
| `--lineart-adaptive-limit` | 触发自适应降采样的色块数阈值 |
| `--lineart-min-adaptive-side` | 自适应降采样的处理长边下限 |
| `--lineart-tolerance` | 轮廓简化容差（RDP；输出为折线，不做平滑） |
| `--lineart-min-thickness` | 抗锯齿细条带的平均宽度阈值，低于它不描边（默认 1 px） |

### 无头导出

`--export-canvas 画布.sbcanvas` 读画布直接出图，不打开主窗口。出图范围固定取画板矩形，`--export-dpi`（默认 96）换算像素尺寸，`--export-formats png,jpg,pdf,svg` 逗号分隔、默认 png，`--export-out` 指定输出基名（省略则与输入同目录同名），多格式共用基名换后缀。成功时逐行打印输出路径，失败打印原因并返回非 0。

```bash
StoryBoard.exe --export-canvas demo.sbcanvas --export-out build/demo --export-dpi 192
StoryBoard.exe --export-canvas demo.excalidraw --export-formats png,pdf,svg
```

### 自检与诊断

| 参数 | 作用 |
| --- | --- |
| `--self-test [报告路径]` | 跑全部自检并写报告，`SUMMARY` 行给出通过 / 失败数 |
| `--set-language zh\|en\|system` | 写入界面语言设置后退出 |
| `--settings-probe` / `--settings-apply-probe` | 配置文件读 / 写冒烟探测 |
| `--render-demo` / `--demo-canvas` | 渲染演示画布、生成示例 `.sbcanvas` |
| `--open-shapes-probe` | 探测自定义图形目录能否打开并打印结果 |
| `--ui-screenshot`、`--settings-screenshot`、`--about-screenshot`、`--item-properties-screenshot`、`--export-screenshot`、`--shape-menu-screenshot`、`--style-menu-screenshot`、`--brush-style-menu-screenshot`、`--brush-width-menu-screenshot`、`--fill-style-menu-screenshot` | 截取对应界面保存为图片，用于文档与回归 |

## 构建与运行

要求 Qt 6.5+、C++17、CMake 3.21+、GCC 15（Windows / Linux）或 Qt 官方 AppleClang（macOS）。项目名自动取仓库根目录名，目标名、版本资源与包目录随之派生；版本只在 `CMakeLists.txt` 的 `project(... VERSION ...)` 维护，当前 **0.4.4**。

源码按文件夹收集：清单在 `STORYBOARD_SOURCE_FOLDERS`，增删文件由 `CONFIGURE_DEPENDS` 自动同步；新增子目录加一行。

Linux / macOS：

```bash
QT_DIR=${QT_DIR:-$HOME/Qt/6.12.0/gcc_64}   # macOS 改为 .../macos
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH="$QT_DIR"
cmake --build build -j
```

Windows（Git Bash / MSYS2，必须让 GCC 15 在 PATH 最前）：

```bash
export PATH="/d/Qt/Tools/mingw1510_64/bin:/d/Qt/6.12.0/mingw_64/bin:$PATH"
QT_DIR=/d/Qt/6.12.0/mingw_64
cmake -S . -B build -G "MinGW Makefiles" -DCMAKE_BUILD_TYPE=Release -DCMAKE_PREFIX_PATH="$QT_DIR"
cmake --build build -j
```

运行（`APP` 取当前目录名，Windows Git Bash 加 `.exe`）：

```bash
APP=$(basename "$PWD")
./build/bin/$APP
```

构建时 `lrelease` 把 `translations/*.ts` 编成 `.qm` 并随资源打包；源码只保留 `.ts`。

## 打包

脚本在 bash 下运行，应用名取自根目录名；加 `--no-archive` 只保留目录：

```bash
bash scripts/package-portable.sh --help
bash scripts/package-portable.sh --build --qt-dir "$QT_DIR" --no-archive
```

| 主机 | 产物目录 | 部署 |
| --- | --- | --- |
| Windows | `<项目名>-<版本>-win64-portable/` | `windeployqt` + `qoffscreen.dll` |
| macOS | `<项目名>.app` | `macdeployqt` + `libqoffscreen.dylib` |
| Linux | `<项目名>-<版本>-linux-<arch>-portable/` | Qt 库、插件与 `qt.conf` |

Windows 分支已在 Windows 11 + GCC 15 + Qt 6.12 实机验证；macOS / Linux 分支按 Qt 官方部署方式提供，尚未在对应主机实机验证。

## 自检

```bash
APP=$(basename "$PWD")
QT_QPA_PLATFORM=offscreen ./build/bin/$APP --self-test build/selftest.txt
```

全部通过时 `SUMMARY` 行为 `0 failed`，通过数按实际报告。自检需 offscreen 插件，打包脚本会自动补齐。

## 开发约定

| 项目 | 约定 |
| --- | --- |
| 代码规模 | 新写或拆分出的 `.cpp` 按 `cloc` 控制在 500 行以内；界面或控件类（`QWidget` 及其子类）控制在 800 行以内，超限按职责继续拆 |
| 格式化 | 以仓库根 `.clang-format` 为准：4 空格缩进、120 列、函数大括号换行；提交前统一 `clang-format` |
| 命名检查 | `.clang-tidy` 只启用 `readability-identifier-naming`；`scripts/naming-check.sh` 可指定文件或只查暂存改动，`.githooks/pre-commit` 随提交自动跑 |
| 快捷键 | 一个动作一个主键，标准键可作副键；一览窗口与 README 都按「文件 → 视图 → 编辑 → 插入 → 帮助」分组，新动作插进所属分组 |
| 翻译 | `translations/*.ts` 手工维护，不直接跑 `lupdate`；`scripts/check-translations.py` 只读对账源码里的 `tr` / 文本调用与 ts 条目 |
| 文件名 | 用 `<领域><职责>` 命名，禁用 `Helpers` / `Utils` / `Common` 等兜底名；只在超行数时按职责边界拆文件 |
| 文档 | 以简洁为主，命令行与时间照实保留；每条功能三句话以内并写明入口，快捷键只在一节 |

命名风格细节：

| 对象 | 规则 | 示例 |
| --- | --- | --- |
| 类型 / 结构体 / 枚举 / 命名空间 | 大驼峰 | `CanvasItem`、`ShapeType` |
| 函数（全局与成员） | 大驼峰 | `ApplyCanvasSize`、`ContentSize` |
| 类数据成员 | `m_` + 小驼峰 | `m_canvasSize` |
| 结构体成员 / 局部变量 / 参数 | 小驼峰，无前缀 | `layerId`、`targetPosition` |
| 全局变量 | `g_` + 小驼峰 | `g_translator` |
| 枚举值与常量 | 全大写（下划线分隔） | `START_ANGLE`、`BackgroundLayerId` 例外 |

Qt 虚函数覆盖、`signals` 信号与同名类型冲突的成员函数（`canvasScene`、`shapeType` 等）列入 `.clang-tidy` 白名单。

```bash
find src -type f \( -name '*.cpp' -o -name '*.h' \) -print0 | xargs -0 clang-format -i
bash scripts/naming-check.sh src/ArcItem.cpp
git config core.hooksPath .githooks        # 让命名检查随提交自动跑
```

用 `--fix` 改名时逐个 TU 串行，避免并行写同一头文件。

## 项目结构

```text
StoryBoard/
├─ CMakeLists.txt
├─ .clang-format / .clang-tidy
├─ src/
│  ├─ scene/           CanvasScene：画布、图元、图层、序列化、叠放
│  ├─ selftest/        自检上下文、公共辅助与按功能段的用例
│  └─ *Controller.cpp  MainWindow 的文档、导入导出、编辑动作、插入控制器
├─ resources/          图标、qrc、Windows rc 模板
├─ translations/       storyboard_zh.ts 与 qtbase_zh_CN.qm
├─ scripts/            naming-check、check-translations、package-portable
├─ examples/           示例画布与自定义图形模板
└─ docs/               README 截图
```

## 已知限制

- 分组要求同层，可嵌套但只能整体解组；文字不支持同一图元内混排不同字号 / 颜色。
- 联合 / 组合 / 相交 / 剪除的结果是一个多边形，不能拆回原图元；只有「拆分」会产出多个可分别选中的多边形。
- 多边形保留路径与填充 / 描线样式（含虚线、纹理填充），但原图元的圆角、图形类型和文字内容不再可编辑，缩放按路径整体进行。
- 自定义图形只保留矢量轮廓，模板中的图片、文字不会进入图形；模板改动不回写已有画布。
- 图层删除仅支持空图层；图层可在面板里拖拽调整上下顺序，也可用面板按钮上移 / 下移。
- 内嵌图片按显示尺寸 2 倍存，仍以 PNG 存放，照片类素材体积偏大（转 JPEG 会逐代掉画质，暂不做）；撤销历史上限 300 步。
- 线稿化会自动扣掉贴边平整的底色（纯色与渐变）；底色被大片阴影打散，或被主体切成与主色差别较大的碎块时，仍可能留下描边。底色占到 98% 以上会放弃扣除，按旧口径描。
- macOS / Linux 的构建与打包分支已提供，但尚未在对应主机实机验证。

## 许可证

本项目采用 [GNU General Public License v3.0](LICENSE)（SPDX 标识 `GPL-3.0-only`，全文见仓库根目录 `LICENSE`，官方原文 <https://www.gnu.org/licenses/gpl-3.0>）。

- 可以自由使用、修改、分发本项目，包括商业使用；分发（含修改后的版本）时须以同一许可证公开对应的完整源码，并保留版权与许可证声明。
- 本项目以动态链接方式使用 Qt 6，Qt 的 LGPLv3 归属、源码与替换方式见 [THIRD-PARTY-NOTICES.md](THIRD-PARTY-NOTICES.md)；LGPLv3 全文见 `LICENSE-LGPL-3.0`。

Copyright (C) 2026 ZoneTong

最后更新：2026-11-29 00:49






