# StoryBoard 故事板

使用 **Qt 6 / C++17 / CMake** 编写的轻量故事板应用。一张画布由多个图层组成，图层里放曲线、直线、图片、文字和图形；画布保存为 UTF-8 JSON（`.sbcanvas`），可继续编辑，也可导出 PNG / JPEG / PDF / SVG。

![StoryBoard 界面](docs/screenshot.png)

## 功能

- **常见图形与线条**：工具栏与插入菜单提供 15 种常见图形和直线、箭头、弧线、正弦等线条，插入后可改大小、角度、描线与填充。
  把 `.sbcanvas` 放进配置目录的 `shapes` 子目录即成自定义图形，随包附 25 个儿童简笔画。
  ![工具栏上的常见图形按钮](docs/shape-toolbar.png)
- **函数生成图元**：`Ctrl+F`「插入函数」按数学文本生成图元，支持 `y=f(x)`、参数式、极坐标与分段，先预览再落笔。
  能认成内置图形就转成图形，认不出落成曲线，闭合链自动补填充面；整次插入只占一条撤销。
- **画笔与闭合**：画笔只按自己画过的轨迹成形，不吸附旁边图元；首尾相距 6px 内或与已有轨迹相交即闭合，闭合后转为可填充多边形。
  `Ctrl+Shift+B` 简化选中曲线的拐点。
- **文字与排版**：`Ctrl+T` 在光标处内联输入，面板浮窗与全屏 HUD 下同样可用；文字可绑定图形随容器折行。
  支持下划线、删除线、对齐与竖排，拐点可用旋钮逐个微调。
- **图元编辑与结构**：多选可联合、组合、拆分、相交、剪除，也能用直线或曲线分割填充图形，先选为底、后选当刀。
  支持嵌套分组、六向对齐与等间距、层内叠放；锁定图元仍可选中查看但不能修改。
- **图片与线稿化**：图片随图元缩放旋转，也可作填充按拉伸、适应、平铺摆放并裁剪；线稿化把图片转成可编辑曲线。
  四档参数覆盖从保留细节到大块概括，也能在命令行批量处理。
- **多页与导出**：`Ctrl+E` 导出当前或全部画布，多页可合成一个 PDF，也可按 `_01_画布名` 逐页出图；页眉、页脚与页码写真实页码。
  支持 PNG / JPEG / PDF / SVG，也能整文件往返 Excalidraw。
- **画布复制与恢复**：`Ctrl+Shift+D` 把当前画布复制成新标签，副本换新 uid、清空撤销栈；未保存的改动自动备份到可设置的恢复目录，异常退出后可从该目录恢复。
- **文件、视图与设置**：新建 / 打开 / 保存 / 另存为、最近画布、撤销重做、复制粘贴、缩放平移都在手边；`F11` 全屏只留画布与悬浮工具栏。
  设置可改画布目录（可迁移旧文件）、恢复目录、界面语言、日志级别与目录。
  ![画板配置](docs/settings.png)

细节规则、参数口径与实现说明见 [docs/StoryBoard-知识库.md](docs/StoryBoard-知识库.md)。

## 快捷键

应用内「帮助 → 快捷键一览…」（`F1`）可按菜单分组查看并改键。下表只列常用项与自创键位。

| 类别 | 操作 | 快捷键 |
| --- | --- | --- |
| 文件 | 新建 / 打开 / 保存 / 另存为 | `Ctrl+N` / `Ctrl+O` / `Ctrl+S` / `Ctrl+Shift+S` |
| 文件 | 插入图片 / 导入图片线稿化 / 导出 | `Ctrl+I` / `Ctrl+L` / `Ctrl+E` |
| 模式 | 查看 / 编辑 / 画笔 | `H` / `V` / `B` |
| 插入 | 插入文字（光标处内联输入） | `Ctrl+T` |
| 插入 | 插入函数（按公式生成图元） | `Ctrl+F` |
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

无参数启动进入图形界面；第一个存在的 `.sbcanvas` 位置参数启动后直接打开：

```bash
StoryBoard.exe examples/demo-canvas.sbcanvas
```

### 图片线稿化

`--lineart 图片.png --lineart-out 输出.sbcanvas`：按当前档位转为曲线画布，默认均衡档、1 px 最细条带、线宽 1，长边超 11800 px 等比缩小，四周留 20 px 边距；失败打印原因并返回非 0。档位 0–3 对应保留细节 / 均衡（默认）/ 线条干净 / 大块概括：

| 档位 | 颜色级数 | 同色合并 | 相邻合并 | 最小色块 | 简化容差 |
| --- | --- | --- | --- | --- | --- |
| 保留细节 | 6 | 40 | 44 | 8 px | 0.5 px |
| 均衡（默认） | 6 | 48 | 48 | 12 px | 0.6 px |
| 线条干净 | 6 | 64 | 56 | 20 px | 0.8 px |
| 大块概括 | 6 | 80 | 56 | 32 px | 1.0 px |

颜色级数固定 6，档位差异在同色 / 相邻合并距离与简化容差。

```bash
StoryBoard.exe --lineart input.png                          # 输出 input.sbcanvas，均衡档
StoryBoard.exe --lineart input.png --lineart-out out.sbcanvas --lineart-preset 2
StoryBoard.exe --lineart input.png --lineart-min-area 40 --lineart-max-regions 800
```

档位外的 12 个细项可逐个覆盖（不传取档位默认值，均不写回配置）：

| 参数 | 含义 |
| --- | --- |
| `--lineart-max-side` | 处理时长边像素上限 |
| `--lineart-color-levels` | 每通道颜色量化级数，越小越易并块 |
| `--lineart-palette-colors` | 保留的主色数量上限 |
| `--lineart-palette-merge` | 同色合并距离（RGB 欧氏距离） |
| `--lineart-adjacent-merge` | 相邻色块合并距离 |
| `--lineart-min-area` | 小于该像素面积的色块不描边 |
| `--lineart-max-regions` | 最多描多少块，0 不设上限 |
| `--lineart-adaptive` | `on` / `off`，色块过多时自动降处理尺寸重算 |
| `--lineart-adaptive-limit` | 触发自适应降采样的色块数阈值 |
| `--lineart-min-adaptive-side` | 自适应降采样的处理长边下限 |
| `--lineart-tolerance` | 轮廓简化容差（RDP，输出为折线） |
| `--lineart-min-thickness` | 抗锯齿细条带的平均宽度阈值，低于它不描边（默认 1 px） |

### 无头导出

`--export-canvas 画布.sbcanvas` 读画布直接出图，不开主窗口。范围取画板矩形，`--export-dpi`（默认 96）换算像素，`--export-formats png,jpg,pdf,svg` 逗号分隔、默认 png，`--export-out` 指定输出基名（省略则与输入同目录同名）。成功逐行打印路径，失败打印原因并返回非 0。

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
| `--ui-screenshot`、`--settings-screenshot`、`--about-screenshot`、`--export-screenshot`、`--shape-menu-screenshot`、`--style-menu-screenshot`、`--brush-style-menu-screenshot`、`--brush-width-menu-screenshot`、`--fill-style-menu-screenshot` | 截取对应界面保存为图片 |

## 构建与运行

要求 Qt 6.5+、C++17、CMake 3.21+；Windows / Linux 验证链为 GCC 15.1（Qt 官方 mingw1510_64），macOS 用 Qt 官方 AppleClang。项目名取仓库根目录名，版本只在 `CMakeLists.txt` 的 `project(... VERSION ...)` 维护，当前 **0.5.4**。

源码按文件夹收集：清单在 `STORYBOARD_SOURCE_FOLDERS`，增删文件由 `CONFIGURE_DEPENDS` 自动同步；新增子目录加一行。

Linux / macOS：

```bash
QT_DIR=${QT_DIR:-$HOME/Qt/6.12.0/gcc_64}   # macOS 改为 .../macos
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release -DCMAKE_EXPORT_COMPILE_COMMANDS=ON -DCMAKE_PREFIX_PATH="$QT_DIR"
cmake --build build -j
```

Windows（Git Bash / MSYS2，GCC 15 须在 PATH 最前）：

```bash
export PATH="/d/Qt/Tools/mingw1510_64/bin:/d/Qt/6.12.0/mingw_64/bin:$PATH"
QT_DIR=/d/Qt/6.12.0/mingw_64
cmake -S . -B build -G "MinGW Makefiles" -DCMAKE_BUILD_TYPE=Release -DCMAKE_EXPORT_COMPILE_COMMANDS=ON -DCMAKE_PREFIX_PATH="$QT_DIR"
cmake --build build -j
```

运行（`APP` 取当前目录名，Git Bash 加 `.exe`）：

```bash
APP=$(basename "$PWD")
./build/bin/$APP
```

构建时 `lrelease` 把 `translations/*.ts` 编成 `.qm` 并随资源打包；源码只保留 `.ts`。

## 打包

脚本在 bash 下运行，应用名取自根目录名；`--no-archive` 只保留目录：

```bash
bash scripts/package-portable.sh --help
bash scripts/package-portable.sh --build --qt-dir "$QT_DIR" --no-archive
```

| 主机 | 产物目录 | 部署 |
| --- | --- | --- |
| Windows | `<项目名>-<版本>-win64-portable/` | `windeployqt` + `qoffscreen.dll` |
| macOS | `<项目名>.app` | `macdeployqt` + `libqoffscreen.dylib` |
| Linux | `<项目名>-<版本>-linux-<arch>-portable/` | Qt 库、插件与 `qt.conf` |

Windows 分支已在 Windows 11 + GCC 15 + Qt 6.12 实机验证；macOS / Linux 分支按 Qt 官方方式提供，未实机验证。

自检门禁默认开启：脚本把包复制到系统临时目录跑 `--self-test`，报告抄回包旁的 `portable-selftest.txt`，失败即中止打包（`--skip-self-test` 关闭，`--self-test-dir <dir>` 换临时目录）。这样即使仓库树带 ACL、删不掉文件，也不会把删除 / 移动 / 恢复类用例连累成假失败。便携包内附带本 README。

## 自检

```bash
APP=$(basename "$PWD")
QT_QPA_PLATFORM=offscreen ./build/bin/$APP --self-test build/selftest.txt
```

全部通过时 `SUMMARY` 行为 `0 failed`；自检 1644 条，覆盖编辑操作、界面显隐与译文齐全性。报告路径决定工作目录（`<报告所在目录>/storyboard-selftest-work`），指到仓库外陌生目录会走成导出模式，因此建议在包内跑，或像打包脚本那样整包复制到临时目录。用例取舍与常见失败见知识库。

## 开发约定

| 项目 | 约定 |
| --- | --- |
| 代码规模 | 新 `.cpp` 按 `cloc` 控制在 500 行内；界面或控件类（`QWidget` 子类）800 行内，超限按职责拆分 |
| 格式化 | 以根目录 `.clang-format` 为准（4 空格、120 列、函数大括号换行、枚举值一行一个）；统一用 clang-format 18.1.8，提交前跑 `scripts/check-format.sh` |
| 命名检查 | `.clang-tidy` 只启用 `readability-identifier-naming`；`scripts/naming-check.sh` 可查指定文件或暂存改动，`.githooks/pre-commit` 随提交自动跑 |
| 快捷键 | 一个动作一个主键，标准键可作副键；新动作按「文件 → 视图 → 编辑 → 插入 → 帮助」插入 |
| 翻译 | `translations/*.ts` 手工维护，不直接跑 `lupdate`；打 tag 前先跑 `scripts/check-translation-coverage.py` 补齐缺口 |
| 文件名 | 用 `<领域><职责>`，禁用 `Helpers` / `Utils` / `Common` 兜底名 |
| 文档 | 以简洁为主，命令行与时间照实保留；每条功能三句以内并写明入口，细节放知识库 |

命名风格：

| 对象 | 规则 | 示例 |
| --- | --- | --- |
| 类型 / 命名空间 | 大驼峰 | `CanvasItem`、`ShapeType` |
| 函数（全局与成员） | 大驼峰 | `ApplyCanvasSize`、`ContentSize` |
| 类数据成员 | `m_` + 小驼峰 | `m_canvasSize` |
| 结构体成员 / 局部变量 / 参数 | 小驼峰 | `layerId`、`targetPosition` |
| 全局变量 | `g_` + 小驼峰 | `g_translator` |
| 枚举值与常量 | 全大写（下划线分隔） | `START_ANGLE` |

Qt 虚函数覆盖、`signals` 与同名类型冲突的成员函数（`canvasScene`、`shapeType` 等）列入白名单。

```bash
find src -type f \( -name '*.cpp' -o -name '*.h' \) -print0 | xargs -0 clang-format -i
bash scripts/check-format.sh               # 提交前格式对账（参考版本 clang-format 18.1.8）
bash scripts/naming-check.sh [文件...]    # 命名检查，缺 clang-tidy 或 compile_commands.json 时跳过
git config core.hooksPath .githooks        # 让格式与命名检查随提交自动跑
```

## 项目结构

```text
StoryBoard/
├─ CMakeLists.txt / .clang-format / .clang-tidy / .githooks
├─ src/
│  ├─ app/          启动、设置、日志、自动备份，以及标签页 / 文档 / 全屏 / 停靠 / 快捷键控制器
│  ├─ scene/        CanvasScene：图元集合、图层、分组、层内叠放、序列化与撤销命令
│  ├─ canvas/       CanvasView 与选择、绘制、文字编辑等交互控制器
│  ├─ items/        CanvasItem 基类，下分 shapes / lines / text / polygon / properties
│  ├─ ui/           MainWindow、面板、对话框、图标与通用控件
│  ├─ io/           Excalidraw 与图片导入、导出、内嵌图片压缩、自定义图形模板
│  ├─ ops/          布尔运算、区域合并、对齐、按线分割、函数采样与识别
│  ├─ lineart/      图片线稿化流水线与参数对话框
│  └─ selftest/     自检上下文与按功能分组的用例
├─ resources/       图标与 qrc、Windows rc 模板
├─ translations/    storyboard_zh.ts 与 qtbase_zh_CN.qm
├─ scripts/         命名检查、译文对账、便携打包、worktree 辅助
├─ examples/        示例画布与自定义图形模板
├─ tools/           线稿相似度比对与外壳探测
└─ docs/           README 截图与知识库
```

## 已知限制

- 分组要求同层，可嵌套但只能整体解组；文字不支持同一图元内混排字号与颜色。
- 布尔运算与分割的结果都是多边形，不连通部分各成一个图元，不能拆回原图元。
- 函数产物是普通图元，不能回改成公式；内嵌照片类图片体积偏大，撤销上限 300 步。
- 线稿化会自动扣掉贴边平整的底色，底色被阴影打散时仍可能留描边。
- macOS / Linux 的构建与打包分支已提供，未在对应主机实机验证。

完整清单与规则见知识库第 5 节（按功能合并，含各项限制）。

## 许可证

本项目采用 [GNU General Public License v3.0](LICENSE)（SPDX `GPL-3.0-only`，全文见 `LICENSE`，官方原文 <https://www.gnu.org/licenses/gpl-3.0>）。

- 可自由使用、修改、分发（含商业使用）；分发时须以同一许可证公开对应完整源码，并保留版权与许可证声明。
- 本项目以动态链接方式使用 Qt 6，Qt 的 LGPLv3 归属、源码与替换方式见 [THIRD-PARTY-NOTICES.md](THIRD-PARTY-NOTICES.md)；LGPLv3 全文见 `LICENSE-LGPL-3.0`。

Copyright (C) 2026 ZoneTong

最后更新：2026-12-08 01:55
