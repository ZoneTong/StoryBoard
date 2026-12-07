# StoryBoard 知识库

> 本文档随仓库入库维护（`.gitignore` 不再忽略），是长期协作知识库；采用固定文件名，便于 git 历史连续。
> 基线：代码提交 `871524a`（其后没有源码变更）；版本 0.5.0。
> 修改时间：2026-12-07 23:59

## 1. 项目概览

- **定位**：Qt 6 / C++17 / CMake 轻量故事板应用。一张画布多图层，图层内放曲线、直线、图片、文字与常见图形；画布存为 UTF-8 JSON（`.sbcanvas`），可导出 PNG / JPEG / PDF / SVG / Excalidraw。
- **技术栈**：Qt 6.5+（验证链 GCC 15.1 + Qt 6.12 mingw1510_64，macOS 用 AppleClang），CMake 3.21+，C++17，AUTOMOC/AUTORCC/AUTOUIC。
- **版本管理**：版本号只在 `CMakeLists.txt` 的 `project(... VERSION ...)` 维护（当前 0.5.0），Windows 版本资源由 `resources/app.rc.in` 从 `PROJECT_VERSION` 生成；每次版本 +1 须同步 README。
- **许可证**：GPL-3.0-only；Qt 以动态链接使用（LGPLv3），见 `LICENSE-LGPL-3.0` 与 `THIRD-PARTY-NOTICES.md`。
- **仓库状态（2026-12-07 23:59）**：源码与知识库到 `d8062d4`；本地 main 领先 origin/main 13 个提交，尚未推送；`win_sign` 分支一律忽略（不取回不删除）。

## 2. 目录结构与规模

| 目录 | 职责 | 文件数 | 行数 |
| --- | --- | --- | --- |
| src/app | 启动、设置、日志、自动备份、标签页 / 文档 / 全屏 / 停靠 / 快捷键控制器 | 38 | 7 516 |
| src/scene | CanvasScene：图元集合、图层、分组、层内叠放、序列化、撤销命令 | 30 | 8 569 |
| src/canvas | CanvasView 与画布交互控制器族 | 30 | 4 599 |
| src/items | CanvasItem 基类，下分 shapes / lines / text / polygon / properties / geometry | 118 | 12 494 |
| src/ui | MainWindow、面板、对话框、图标、builder、widgets | 106 | 16 701 |
| src/io | Excalidraw 往返、图片导入导出、内嵌图片压缩、自定义图形模板 | 24 | 3 397 |
| src/ops | 布尔运算、区域合并、对齐、按线分割、函数公式解析 / 采样 / 识别 | 29 | 4 877 |
| src/lineart | 图片线稿化流水线与参数对话框 | 16 | 1 471 |
| src/selftest | 自检上下文与按功能分组用例 | 75 | 21 664 |
| **合计** | | **466** | **81 288** |

其他：`resources/` 图标与 qrc、`translations/` 手工维护 `storyboard_zh.ts` + 预编 `qtbase_zh_CN.qm`、`scripts/` 检查与打包脚本、`examples/` 示例画布与 25 个儿童简笔画模板、`tools/` 线稿相似度比对与外壳探测、`docs/` 截图与本知识库（方案文档不入库）。

## 3. 构建系统要点（CMakeLists.txt）

- **项目名取仓库根目录名**（`STORYBOARD_ROOT_FOLDER_NAME`），工作树 / 改名目录无需改配置。
- **源码按文件夹收集**：`STORYBOARD_SOURCE_FOLDERS` 列目录，`CONFIGURE_DEPENDS` 自动同步增删文件；新增子目录加一行。
- **i18n 流水线**：`qt_add_lrelease` 把 `translations/storyboard_zh.ts` 编成 `.qm`，与 `.ts`、`qtbase_zh_CN.qm` 一起嵌入资源 `/i18n/`；运行时 QTranslator 从 `:/i18n/storyboard_zh.qm` 装载。禁止对 ts 直接跑 lupdate（会把手工条目打成 vanished）。
- **Windows 特有**：链接 `ole32 oleaut32 shell32 uuid`（打开 shapes 目录走 COM 通道）；`deploy` 目标跑 windeployqt 并复制 qoffscreen 插件；构建后自动拷 `examples/shapes` 到可执行文件旁。
- **编译选项**：MSVC `/utf-8 /W4`；GCC `-Wall -Wextra -Wno-unused-parameter`。
- **Windows 头文件宏陷阱**：`FileOps.h` 引入 `qt_windows.h`，`winnt.h` 的 `DELETE`（0x00010000）会把同名标识符替换成数字。`IconId::DELETE` 已因此改名 `TRASH`；新增枚举值 / 成员 / 局部变量时避开 `DELETE`、`ERROR`、`TEXT`、`IN`、`OUT`、`SMALL`、`NEAR`、`FAR` 等 Windows 宏名。Linux 侧编译发现不了，必须在 Windows 全量构建验证。
- **告警门槛**：Windows GCC 15.1 全量 `--clean-first` 构建应为 0 warning、0 error；Qt 6.12 起 `QFile::open` 带 `nodiscard`，读盘要判返回值（自检里统一走 `ReadFileBytes`）。
- **本机并行编译不超过 `-j4`**。
- **本机工具链位置**：Qt `D:\Qt\6.12.0\mingw_64`、GCC `D:\Qt\Tools\mingw1510_64`、CMake `D:\Qt\Tools\CMake_64\bin`、Git `D:\Program Files\Git\cmd\git.exe`；构建目录为 MinGW Makefiles。沙箱内 PATH 不含 System32，命令行需自行前置这些目录。clang-format 18.1.8 可用 `python -m pip install clang-format==18.1.8` 取得。

## 4. 运行架构

### 4.1 分层与组合根

```
main.cpp / AppStartup
  └─ MainWindow（组合根，管 13 个控制器、17 处 friend 声明）
       ├─ 画布：CanvasTabsController / CanvasBackgroundController（每画布一套）
       ├─ 文档与外观：DocumentController / ImportExportController / StyleController / ViewStatusController
       ├─ 界面：DockPanelController / UiBuilderController / FullScreenController / ShortcutController
       ├─ 动作：MainWindowAppController / MainWindowEditActionsController / MainWindowInsertController
       └─ 每个 CanvasTab = CanvasView + CanvasScene
```

- **CanvasScene（src/scene，QGraphicsScene 子类）**是唯一状态源：图元集合、图层（LayerDomain）、分组（GroupDomain）、层内叠放、背景、画布尺寸、序列化。按职责拆成 12 个 `CanvasScene*.cpp` 转译单元（Items / ItemLifecycle / ItemStacking / Layers / LayerStack / Groups / Clipboard / Serialization / Canvas / Hit / Text / Bindings），另有 ItemHeightPlanner、ItemNameService、ItemTypeConversion、ObscurationAnalyzer。
- **CanvasView（src/canvas，QGraphicsView 子类）**负责视口交互，交互逻辑拆成控制器族：Stroke（画笔）、TextEditor（内联文字）、ItemInteraction、ItemHandles（手柄）、Resize、Pan、Zoom、Background、ContextMenu、GroupBox、HitTester、ClosedStrokeConversion、ViewCursor。
- **ui/ 主窗口拆分**：`mainwindow/`（App / EditActions / Insert 控制器，函数插入是 MainWindow 成员而非独立控制器）、`builder/`（菜单 / 工具栏 / 状态栏 / 动作工厂）、`panels/`（layers、properties、customshape）、`dialogs/`、`settings/`（4 个设置页：画布 / 画笔 / 线稿 / 日志）、`icons/`（IconFactory 分族绘制）、`widgets/`（属性行 ValueRows / FillStrokeRows、RowMetrics、StyleController 等）。

### 4.2 图元体系（src/items）

- **CanvasItem（QGraphicsObject）**是所有图元基类，带稳定 uid；几何辅助在 `CanvasItemGeometry.*` / `ItemPlacement` / `ItemStack`；遍历走 `CanvasItemVisitor` 双分派。
- **图形（shapes/）**：`ShapeAbstractItem` 抽象基类 + 按图形各成类（Rectangle、Ellipse、Triangle、Hexagon、Star、Star4、Hexagram、Heart、FlagWave、Scroll、Cylinder、Diamond、Parallelogram 家族、DoubleArrow、Callout、Sector 等），工厂在 `ShapeFactory`。`ShapeType` 枚举（`ShapeAbstractItem.h`）共 **17 个值**，分布是：**15 个**进「常见图形」菜单顺位（`menuOrder` ≥ 0），工厂 **16 条**条目；`RECTANGLE` 的 `menuOrder = -1`（直角矩形已退出菜单，类型保留，它是未知 shapeType 的兜底类型，也仍在函数识别等内部路径使用）；`POLYGON` 没有工厂条目，仅为 `shapeType()` 占位（布尔 / 闭合产物无内置轮廓）。空心箭头 `ARROW` 与立方体 `CUBE` 都已整型撤除，**不做老文件兼容**：旧画布里 `shapeType: "arrow"` / `"cube"` 会按未知类型退化成矩形。落盘一律用字符串（如 `hexagon`、`scroll`，旧 `flag_curl` 兼容读入），枚举值只影响内存序——**插在语义位置而非追加末尾是硬规矩**；菜单顺序只有 `menuOrder` 一个来源（`ShapeMeta::AllTypes`），工具栏与菜单共用。
- **线条（lines/）**：LineAbstractItem 基类 + StraightLine、Curve、Arc、Angle、Sine（正弦波）；花括号已改为曲线图元，不占 ShapeType。端点吸附 / 绑定逻辑下沉在 LineAbstractItem。
- **多边形（polygon/）**：PolygonItem 专指布尔运算 / 闭合笔画的合并产物；`PolygonAccess` 提供访问入口；顶点可用旋钮逐个拖（VertexAngleKnob 挑较尖拐点、留足间距，与缩放方块重叠时优先认顶点）。
- **文字（text/）**：TextItem 支持容器绑定折行、下划线 / 删除线、对齐、竖排；没有正文的文字图元不允许存在；`T` 在光标处内联输入（无文字模式）。
- **属性（properties/）**：FillAttributes / StrokeAttributes / TextAttributes / ImageFill / ArrowStyle + `ItemPropertyCatalog` 描述符目录；属性行按属性键动态生成，读写走描述符回调，提交统一走 PropertyCommitService / ItemPropertyCommand。
- **几何（geometry/）**：StrokePath / StrokeGeometry / StrokeSmoothing（画笔轨迹）、ShapePathBuilder / ShapePainter / ShapeHitGeometry、CurveGeometry、EllipseGeometry / EllipseAxis、TriangleGeometry、LineGlyph。

### 4.3 撤销体系（src/scene/Commands.h）

21 类 QUndoCommand：AddItem / AddItems（批量整批一条命令）/ RemoveItems、Geometry、PolygonPath、Group / GroupRename、Background、CanvasSize、ItemStack、TextItem、TextContainer、Rotation、ConvertItem、LineRoute、Mirror、StrokeSmooth、ArrowBinding、ItemProperty、ItemFlags、LayerState。撤销历史上限 300 步，挤出时释放孤儿图元；生命周期命令不得写幽灵撤销。

### 4.4 关键领域规则

- **分组**：GroupDomain 是 groupId 登记表（非 Composite）；要求同层、可嵌套、只能整体解组；复制 / 粘贴重建组记录并把引用改指副本；uid 索引一次建表避免全表扫描。
- **图层**：LayerDomain + LayerStackState（`CanvasTypes.h`）；粘贴落活动图层；锁定图元可选中查看不可改；图层删除仅支持空图层；图层面板支持图元行与按组显示。
- **选中顺序**：逐个点选保持点击先后；框选与全选按叠放自下而上（剪除以最底层为底）；`Ctrl` 点选加选不被手柄 / 图层优先抢走。
- **绑定**：箭头端点 / 容器文字绑定目标图元（focus 存归一化轮廓位置）；拖动 / 缩放期间实时重算；删除目标同一条撤销宏内清空指向它的绑定；导出不写悬空绑定。
- **路径同一性**：一律不区分大小写（标签、同文件不同写法不开第二页）。
- **自动备份**：单枚跨画布共享定时器；恢复目录固定单一可设置（默认用户数据目录，可在设置改）；换目录时提示并搬走旧备份；解析结果进程内缓存、配置写入后失效。

## 5. 功能模块地图

| 模块 | 位置 | 要点 |
| --- | --- | --- |
| 布尔运算 | src/ops/BoolOps* | 联合 / 组合 / 相交 / 剪除 / 拆分，产物全是 PolygonItem；参与者收集拆在 BoolOpsParticipant（合并参与者为填充图形与文字，线条类排除）；剪除先选为底、框选最底层为底 |
| 线条分割 | src/ops/LineSplit* | 先选为底、后选当刀；线条也可互切；刀线切口按当前描线宽度落缝 |
| 闭合笔画 | src/ops/ClosedLoops + canvas/ClosedStrokeConversion | 收笔相交或首尾 6px 内判闭合；自交按交点切环、只留外轮廓、按中心线内域转多边形；两种闭合法都成立取面积大者；笔画不吸附旁图元 |
| 函数生成图元 | src/ops/Formula* | `y=f(x)`、`x=g(y)`、参数式、极坐标；识别为内置形状认不出落曲线；区间跨度 ≤128 格、每段 ≤2048 点、16 段；多件自动成组、整次插入一条撤销；极点断链按两轴判定（PoleRule）；产物写来源备注 |
| 线稿化 | src/lineart/ | 四档参数（颜色级数固定 6）；自动扣贴边底色（底色超 98% 放弃）；CLI 12 个细项可覆盖 |
| Excalidraw 往返 | src/io/Excalidraw* | 元素级字段往返（样式、分组、frame↔图层、绑定、容器文字、图片、link、locked）；导入支持 .excalidraw 拖放与剪贴板 |
| 导出 | src/io/ExportWriter、BatchPageExport、HeadlessExport | 矢量导出 PNG/JPEG/PDF/SVG；多页合成一个 PDF 或按 `_01_画布名` 逐页；页眉页脚页码写真实页码；自适应尺寸按可见包围框 + 2px 余量；无头导出 `--export-canvas` |
| 图片 | src/io/ImageStore、ImageCompression | 内嵌图片按显示尺寸 2 倍 PNG 存放；图片填充支持拉伸 / 适应 / 平铺与裁剪（CropImageDialog） |
| 自定义图形 | src/io/CustomShapeTemplates | `.sbcanvas` 放配置目录 shapes 子目录即成模板，按子目录分页；按模板图元原类型重建，模板改动不回写已有画布 |
| 日志 | src/app/LogService | 固定英文；每画布独立文件、按条目清理 14 天前；级别可设置；只记实际变化属性及前后值 |
| 多画布 | src/app/Canvas* | 标签页、Ctrl+Tab 切换、双击改名、Ctrl+Shift+D 复制成新标签（换 uid、清撤销栈）、跨实例粘贴、批量打开 |

## 6. 自检体系（src/selftest）

- 入口登记在 `selftest/core/SelftestEntries.h`（73 个 Run* 入口），按功能分目录：core、items、layers、lineart、groups、merge、properties、scene、ui；调用顺序与历史自检断言顺序一致，段内依赖前序段场景状态。
- 运行：`QT_QPA_PLATFORM=offscreen ./build/bin/$APP --self-test build/selftest.txt`，`SUMMARY` 行给通过 / 失败数；全部通过时 `0 failed`。共 1644 条：无 ACL 干扰的环境应 0 失败；本机仓库目录因平台 ACL 必带 15 条删除 / 移动 / 恢复类失败（2026-12-07 实测 `1629 passed, 15 failed`，首条「工作目录允许删文件」必现，其余随之为连锁）。报告是边跑边写，读到 `SUMMARY` 才算跑完；自检进程会占住 `bin/StoryBoard.exe`，跑完再编译才不会 Permission denied。
- 用例取舍：界面只验按钮 / 图标 / 菜单显隐与图元互动显示；其余验编辑操作本身；翻译只审齐全性；纯布局尺寸、控件规格与顺序类断言不进自检；用例与期望值全英文化，期望值走运行时翻译。
- 注意：自检用户目录指到工作目录，不写真实配置与恢复目录；勿用 `STORYBOARD_CONFIG` 隔离（破坏配置类用例）；Windows offscreen 偶发 0xC0000005，重跑即好。

## 7. 命令行接口（src/app/CommandLineOptions.cpp）

| 参数 | 作用 |
| --- | --- |
| `位置参数 .sbcanvas` | 启动后直接打开 |
| `--lineart 图.png [--lineart-out 出.sbcanvas] [--lineart-preset 0..3]` | 图片线稿化，另有 12 个 `--lineart-*` 细项 |
| `--export-canvas 画布 [--export-formats png,jpg,pdf,svg] [--export-dpi 96] [--export-out 基名]` | 无头导出，不开主窗口 |
| `--self-test [报告路径]` | 跑全部自检并写报告 |
| `--set-language zh\|en\|system` | 写语言设置后退出 |
| `--settings-probe` / `--settings-apply-probe` | 配置读写冒烟探测 |
| `--render-demo` / `--demo-canvas` | 渲染演示 / 生成示例画布 |
| `--open-shapes-probe` | 探测自定义图形目录 |
| `--*-screenshot`（ui / settings / about / export / shape-menu / style-menu / brush-style-menu / brush-width-menu / fill-style-menu） | 截取对应界面存图（README 里失效的 `--item-properties-screenshot` 已删） |

## 8. 近期演进与当前工作树

- **0.1.x → 0.5.0 主线**：Excalidraw 完整往返 → 属性描述符体系重构 → 图层 / 分组面板 → 多画布与自动备份 → 日志体系 → 矢量多页导出 → 图片压缩与裁剪 → 锁定 / 链接 / 备注 → 画布目录迁移 → 画笔闭合转多边形 → 文字内联编辑 → 函数生成图元（0.5.0 核心）→ 恢复目录收敛为单一可配置目录（0.5.0）。
- **恢复目录链（0.5.0 收尾主旋律，已全部推送）**：单一可配置目录、换目录提示并搬旧备份、软链接按链接本体搬 / 大小写口径重映射、逐文件成败不整树回滚、跨目录按 id 配对、元数据没落成不算备份成功、旧目录内容计数如实上报。
- **0.5.0 后的 4 笔修复（`1cd530e`→`a5fcb84`，均带自检）**：
  1. `1cd530e` LayerPanel / LayerRow：tooltip 改用 `layer.id`，不再随行位置漂移；
  2. `c77349c` CanvasTextEditor 的 ShortcutOverride 收窄为 `IsTextEditingKey` 白名单——只认领输入 / 移动 / 删除 / 剪贴板 / 撤销键，Ctrl+F、Ctrl+S 等窗口级动作打字时不再被吞（TextEditShortcutTests 补断言）;
  3. `333e5b5` CanvasView 增加 `resizeEvent`，视图尺寸变化时内联编辑框重新贴合（`SyncToView`，TextEditFollowTests 补断言）；
  4. `a5fcb84` CanvasScene 记录 `m_fullExtent`，图元挪回旧范围时把撑大的 sceneRect 收回去，滚动条不再残留（ExtentFastPathTests 补断言）。
- **Windows 全量构建的两笔修复（`ad74776`、`490204d`，本轮）**：
  1. `ad74776` `IconId::DELETE` 与 `winnt.h` 的 `DELETE` 宏冲突，Windows 全量编译在 `DocumentController.cpp` 直接报错（Linux 构建看不到）；改名 `IconId::TRASH`，同步 `UiActionFactory`、`FillStrokeRows`、`IconFileEditIcons` 共 5 处引用；
  2. `490204d` `MultiCanvasTests` 4 处内联读盘 lambda 收敛为 `ReadFileBytes` 辅助并判 `QFile::open` 返回值，消掉 Qt 6.12 `nodiscard` 的 5 处 `-Wunused-result` 告警。
  - 验证结果：`--clean-first` 全量重建 0 warning / 0 error；offscreen 自检 1631 passed / 0 failed；clang-format 18.1.8 dry-run 与 naming-check 均通过。
- **`c12ce3c` 撤除空心箭头类型 `ARROW`（本轮）**：enum 值、`ArrowItem` 类、`ShapeFactory` 条目、`ShapePathBuilder::ArrowPath`、`ShapePainter` / `ShapeHitGeometry` 的 ARROW 特判、图形名称一并删除（工厂条目 18 → 17、枚举 19 → 18）；演示场景两支箭头改为「直线 + 开口箭头」（`StraightLineItem` + `ArrowStyle::OPEN_ARROW`），`examples/demo-canvas.sbcanvas` 按当前场景重新生成。**不做老文件兼容**：旧 `shapeType: "arrow"` 读入按未知类型退化为矩形（`ShapeMeta::TypeFromString` 兜底）。
  - 验证结果：全量重建 0 warning / 0 error；offscreen 自检 1635 passed / 12 failed，失败项与改动前的旧二进制逐条一致（全部是删除 / 移动 / 恢复目录类用例），根因是本机仓库目录带 `Everyone:(DENY)(DC)` 的 ACL，应用进程删子项不生效，与代码无关；clang-format dry-run、naming-check、`check-translation-coverage.py`（missing 0 / absent 0 / 上下文错配 0）均通过。
- **本轮整型删除立方体（`0292e46`）**：`ShapeType::CUBE`、`CubeItem`、`ShapePathBuilder::CubePath`、工厂条目与插入控制器里的三面组合分支一并撤除，圆柱体（`InsertCompositeShape` 的另一条分支）保留；译文删 `Cube` / `Cube top` / `Cube left` / `Cube right`；自检删掉立方体三条分组与两条缝合几何用例，圆柱体用例改为独占窗口（条目 2–5 号由 3 起算改为 0 起算）。旧画布 `shapeType: "cube"` 不兼容，按未知类型兜底成矩形。
- **本轮交互三项（`871524a`）**：`Ctrl+T` 插入文字改为 `Qt::ApplicationShortcut`，面板拖成浮窗或全屏 HUD 激活时也能用，模态框开着、焦点在输入框 / 画布内联编辑器（`QTextEdit`）里时让位；圆角矩形预置项从菜单与工具栏首位移到「三角形」之后（首个菜单项回到椭圆）；全屏浮动栏的函数按钮按图形按钮的 26px 重绘，图标不再比旁边小一号。
- **本轮菜单与快捷键收敛（`1715c1a`）**：直角矩形、45° 直角三角形预置项、立方体从「常见图形」撤出——矩形与立方体只把 `menuOrder` 置 -1（立方体随后在 `0292e46` 整型撤除；矩形仍是未知类型兜底），圆角矩形预置项独立排在菜单首位（后改为紧跟三角形，见下）、工具栏同位置补一枚按钮；插入文字 `T` → `Ctrl+T`；插入菜单「函数…」改名「插入函数」。自检同步：菜单预置项顺序、工具栏按钮数（19 内建 + 3 预置）、语言切换首项、形状画布条目数（15 + 1 个矩形）。
- **本机环境坑（自检相关）**：① 仓库树（含 `build/`、`examples/`）带平台 ACL：应用进程**无法在 `examples/` 里写文件**，`--demo-canvas` 要先写到 `build/` 再拷回；② PowerShell 用 `&` 或 `Start-Process -Wait` 都必须确认进程真正结束，两个自检并发共用一个工作目录会把删除 / 移动 / 恢复类用例踩成假失败；③ 传给 `--self-test` 的报告路径若在仓库外（如 `D:\temp`），进程会异常走到导出模式，报告落不下来——报告路径放仓库 `build\` 内。
- **遗留注意**：ItemByUid 线性查找在千级图元下会掉帧（历史分析遗留，批量路径已用名称与高度索引）；GUI 运行期行为未在无头环境复验；本机增量构建被打断后可能残留 0 字节 `.obj` 导致链接报 “member ... is not an object”，删掉该 `.obj` 重编即可。
- **本文档的核对方式**：结构与数字均以本机 `src/` 实测为准（控制器 13 个、friend 17 处、`ShapeType` 17 个值 / 工厂 16 条 / 菜单 15 项、`CanvasScene` 12 个分片 TU、`QUndoCommand` 21 类、自检入口 73 个、自检 1644 条：1629 通过 + 15 条环境性失败），README 的功能与命令行表述已同源核对（6px 闭合、300 步撤销、128 格 / 2048 点 / 16 段、预览 10%–400% 且 100% 为 2 格宽、`Ctrl+F` 插入函数、`Ctrl+T` 插入文字）；改代码后需重新核对。

## 9. 工具链与开发约定

| 项 | 约定 |
| --- | --- |
| 代码规模 | 新 `.cpp` 按 cloc ≤500 行；QWidget 子类 ≤800 行；超限按职责拆分 |
| 格式化 | 根目录 `.clang-format`（4 空格、120 列、函数大括号换行、枚举值一行一个），clang-format 18.1.8，提交前跑 `scripts/check-format.sh` |
| 命名 | 华为风格：类型 / 函数大驼峰、成员 `m_aaaBbb`、静态 `s_`（白名单）、全局 `g_aaaBbb`、局部与参数小驼峰、枚举值与常量全大写；Qt 虚函数覆盖豁免；`scripts/naming-check.sh` 随 pre-commit 跑（缺 clang-tidy 时跳过；非 .cpp 提交需 `SKIP_NAMING_CHECK=1`） |
| 文件名 | `<领域><职责>`，禁用 Helpers / Utils / Common；`scripts/check-file-names.py` 体检 |
| 快捷键 | 一个动作一个主键，标准键可作副键；新动作按「文件 → 视图 → 编辑 → 插入 → 帮助」插入 |
| 翻译 | `storyboard_zh.ts` 手工维护（uiText 用独立 StoryBoard 上下文），禁跑 lupdate；`check-translations.py` 只读对账；打 tag 前跑 `check-translation-coverage.py` 反推缺口补齐 |
| 文档 | README 以简洁为主（命令行与时间信息照实保留）；`docs/StoryBoard-知识库.md` 随仓库入库、固定文件名；方案 / 需求 / 变更留档不入库；一次性文档文件名带日期时间后缀（精确到分钟），文内注明修改时间 |
| Git | 分功能提交；本地未经明确指示不 push；win_sign 分支忽略；平台相关（沙箱 / 豆包）脚本与注释禁止入库 |
| 打 tag / 打包 | 打 tag 前按最新功能刷新文档、补译文缺口；用户未明确要求不打 tag、不打包；版本号只在用户明确要求时 +1；便携包内须含 README.md（`scripts/package-portable.sh`） |
| 打包 | Windows 用 windeployqt + qoffscreen；便携自检基线随版本核对 |

## 10. 已知限制

- 分组要求同层，可嵌套但只能整体解组；文字不支持同图元混排字号与颜色。
- 布尔产物都是多边形：保留路径与样式（虚线、纹理填充），圆角、图形类型、文字内容不可再编辑，不可拆回原图元。
- 自定义图形按模板矢量图元原类型重建，模板文字与图片不进图形；模板改动不回写已有画布。
- 内嵌照片类图片体积偏大；撤销历史上限 300 步。
- 函数产物是普通图元，不能回改成公式；振幅超限整条等比缩小。
- macOS / Linux 构建与打包分支已提供但未实机验证。

---

## 附：README.md 全文

> README 是仓库门面：功能、快捷键、命令行、构建、打包、自检、开发约定、项目结构、已知限制与许可证。以下为仓库 README.md 在 2026-12-07 23:59 的全文快照（截图略），改动以仓库文件为准。

使用 **Qt 6 / C++17 / CMake** 编写的轻量故事板应用。一张画布由多个图层组成，图层里放曲线、直线、图片、文字和图形；画布保存为 UTF-8 JSON（`.sbcanvas`），可继续编辑，也可导出 PNG / JPEG / PDF。

### 功能

特色能力在前，文件、视图与设置合并放末尾；快捷键见「快捷键」。

- **常见图形与曲线**：工具栏与插入菜单提供 15 种图形和直线、箭头、花括号、弧线、正弦波，插入后可调大小、半轴、角度与描线。把 `.sbcanvas` 放进配置目录的 `shapes` 子目录即成自定义图形，随包附 25 个儿童简笔画。
- **函数生成图元**：插入菜单「插入函数」（`Ctrl+F`）按数学文本生成图元，1 单位 = 1 格 = 64px，y 向下为正；支持 `y=f(x)`、`x=g(y)`、参数式与极坐标，`;` 分段、`|` 多段。能认成直线、弧、正弦、角线或椭圆、扇形、矩形、三角形、平行四边形、菱形、正六边形，认不出就落成曲线；闭合链再加一个无描线的填充面。多件自动成组，整次插入只占一条撤销；预览默认 2 格宽，10%–400% 可调。
- **画笔与闭合**：画笔按描线样式画曲线，只按自己画过的轨迹成形，不吸附旁边的图元；`Ctrl+Shift+B` 简化拐点。收笔与已有轨迹相交、或首尾相距 6px 内才算闭合，相交时按交点切出轨迹真正围出的那一环——环外的引线与尾巴不进填充区，交点也不留残线；两种闭合法都成立时取面积大的那个（圈内再画小圈仍取外圈）。结果按中心线内域转成多边形，只留外轮廓，填充为「无」时只不填色。
- **文字与排版**：`Ctrl+T`（插入菜单「插入文字…」）在当前光标处内联输入，文字可绑定图形随容器折行，支持下划线、删除线、对齐与竖排；拐点可拖旋钮逐个改，旋钮只挑较尖的拐点、彼此留足间距，外框缩放方块与之重叠时优先认顶点。
- **图元编辑与结构**：多选可联合、组合、拆分、相交、剪除，也能用直线或曲线分割填充图形，先选为底、后选当刀，线条之间也能互切，刀线切口按当前描线宽度落缝；支持嵌套分组、六向对齐与等间距。`Ctrl` 点选加选不会被手柄或图层优先抢走；框选与全选按叠放自下而上排序（剪除以最底层为底），逐个点选保持点击先后。锁定图元仍可选中查看但不能改，画布显示锁角标，链接随 Excalidraw 导出带出。
- **图片填充与线稿化**：图片随图元缩放旋转，也可作填充按拉伸、适应、平铺摆放并支持裁剪；线稿化四档转可编辑曲线，保存时按显示尺寸压缩内嵌图片。
- **多页与矢量导出**：`Ctrl+E` 导出当前或全部画布，多页合成一个 PDF 或按 `_01_画布名` 逐页出图；支持页眉、页脚与页码，SVG 与位图同写真实页码；也可整文件导出 Excalidraw，半透明描边往返不丢透明度。
- **画布复制与恢复**：`Ctrl+Shift+D` 复制当前画布成新标签，副本换新 uid、清空撤销栈，画布内复制保持组记录与绑定关系；未保存改动自动备份到一个固定的恢复目录（默认在用户数据目录，可在设置里改），异常退出后从该目录恢复。
- **常用文件与视图**：新建 / 打开 / 保存 / 另存为、最近画布、撤销 / 重做、复制 / 粘贴、缩放 / 平移；`F11` 全屏只留画布与悬浮工具栏。3200 件图元的画布上，批量插入、全选与拖动提交都按整批刷新。
- **画布与设置**：双击标签改名，关闭按钮仅悬浮时显示；设置可改画布目录并迁移旧文件、恢复目录、界面语言、日志级别与目录。日志固定英文，每个画布保留最近 14 天。

### 快捷键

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

### 命令行

无参数启动进入图形界面；第一个存在的 `.sbcanvas` 位置参数启动后直接打开：

```bash
StoryBoard.exe examples/demo-canvas.sbcanvas
```

#### 图片线稿化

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

#### 无头导出

`--export-canvas 画布.sbcanvas` 读画布直接出图，不开主窗口。范围取画板矩形，`--export-dpi`（默认 96）换算像素，`--export-formats png,jpg,pdf,svg` 逗号分隔、默认 png，`--export-out` 指定输出基名（省略则与输入同目录同名）。成功逐行打印路径，失败打印原因并返回非 0。

```bash
StoryBoard.exe --export-canvas demo.sbcanvas --export-out build/demo --export-dpi 192
StoryBoard.exe --export-canvas demo.excalidraw --export-formats png,pdf,svg
```

#### 自检与诊断

| 参数 | 作用 |
| --- | --- |
| `--self-test [报告路径]` | 跑全部自检并写报告，`SUMMARY` 行给出通过 / 失败数 |
| `--set-language zh\|en\|system` | 写入界面语言设置后退出 |
| `--settings-probe` / `--settings-apply-probe` | 配置文件读 / 写冒烟探测 |
| `--render-demo` / `--demo-canvas` | 渲染演示画布、生成示例 `.sbcanvas` |
| `--open-shapes-probe` | 探测自定义图形目录能否打开并打印结果 |
| `--ui-screenshot`、`--settings-screenshot`、`--about-screenshot`、`--export-screenshot`、`--shape-menu-screenshot`、`--style-menu-screenshot`、`--brush-style-menu-screenshot`、`--brush-width-menu-screenshot`、`--fill-style-menu-screenshot` | 截取对应界面保存为图片 |

### 构建与运行

要求 Qt 6.5+、C++17、CMake 3.21+；Windows / Linux 验证链为 GCC 15.1（Qt 官方 mingw1510_64），macOS 用 Qt 官方 AppleClang。项目名取仓库根目录名，版本只在 `CMakeLists.txt` 的 `project(... VERSION ...)` 维护，当前 **0.5.0**。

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

### 打包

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

### 自检

```bash
APP=$(basename "$PWD")
QT_QPA_PLATFORM=offscreen ./build/bin/$APP --self-test build/selftest.txt
```

全部通过时 `SUMMARY` 行为 `0 failed`。自检需 offscreen 插件，打包脚本会自动补齐。删文件被安全软件或受限账号拦掉时，开头「工作目录允许删文件」一条会先报出来。

用例取舍：界面只验按钮、图标与菜单的显隐，以及图元在各模式与编辑状态下的显示与互动；其余用例验证编辑操作本身（几何、图层、分组、合成、文字、图片、格式读写、导出）。翻译只审齐全性——条目能否按上下文取到、有无空译文或残缺条目，不比对文案。纯布局尺寸、控件规格与顺序类断言不进自检。

### 开发约定

| 项目 | 约定 |
| --- | --- |
| 代码规模 | 新 `.cpp` 按 `cloc` 控制在 500 行内；界面或控件类（`QWidget` 子类）800 行内，超限按职责拆分 |
| 格式化 | 以根目录 `.clang-format` 为准（4 空格、120 列、函数大括号换行、枚举值一行一个）；统一用 clang-format 18.1.8，提交前跑 `scripts/check-format.sh` |
| 命名检查 | `.clang-tidy` 只启用 `readability-identifier-naming`；`scripts/naming-check.sh` 可查指定文件或暂存改动，`.githooks/pre-commit` 随提交自动跑 |
| 快捷键 | 一个动作一个主键，标准键可作副键；新动作按「文件 → 视图 → 编辑 → 插入 → 帮助」插入 |
| 翻译 | `translations/*.ts` 手工维护，不直接跑 `lupdate`；`scripts/check-translations.py` 只读对账条目；打 tag 前先跑 `scripts/check-translation-coverage.py`，从源码串反推缺口并补齐再打包 |
| 文件名 | 用 `<领域><职责>`，禁用 `Helpers` / `Utils` / `Common` 兜底名 |
| 文档 | 以简洁为主，命令行与时间照实保留；每条功能三句以内并写明入口 |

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
bash scripts/naming-check.sh src/ArcItem.cpp
git config core.hooksPath .githooks        # 让格式与命名检查随提交自动跑
```

用 `--fix` 改名时逐个 TU 串行，避免并行写同一头文件。

### 项目结构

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

### 已知限制

- 分组要求同层，可嵌套但只能整体解组；文字不支持同一图元内混排字号与颜色。
- 联合 / 组合 / 相交 / 剪除 / 拆分的结果都是多边形，不连通的部分各成一个图元，都不能拆回原图元。
- 多边形保留路径与样式（含虚线、纹理填充），但圆角、图形类型与文字内容不再可编辑。
- 自定义图形按模板里的矢量图元原类型重建，模板中的文字与图片不进入图形；模板改动不回写已有画布。
- 图层删除仅支持空图层；顺序可在面板里拖拽或用按钮上移 / 下移。
- 内嵌图片按显示尺寸 2 倍以 PNG 存放，照片类体积偏大；撤销历史上限 300 步。
- 线稿化会自动扣掉贴边平整的底色；底色被阴影打散或切成大色差碎块时仍可能留描边，底色超 98% 则放弃扣除。
- 函数产物是普通图元，不能回改成公式；区间跨度上限 128 格，每段最多 2048 点、16 段，振幅超限时整条等比缩小。
- macOS / Linux 的构建与打包分支已提供，未在对应主机实机验证。

### 许可证

本项目采用 [GNU General Public License v3.0](LICENSE)（SPDX `GPL-3.0-only`，全文见 `LICENSE`，官方原文 <https://www.gnu.org/licenses/gpl-3.0>）。

- 可自由使用、修改、分发（含商业使用）；分发时须以同一许可证公开对应完整源码，并保留版权与许可证声明。
- 本项目以动态链接方式使用 Qt 6，Qt 的 LGPLv3 归属、源码与替换方式见 [THIRD-PARTY-NOTICES.md](THIRD-PARTY-NOTICES.md)；LGPLv3 全文见 `LICENSE-LGPL-3.0`。

Copyright (C) 2026 ZoneTong

最后更新：2026-12-07 23:37
