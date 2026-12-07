# StoryBoard 知识库

> 本文档随仓库入库维护（`.gitignore` 不再忽略），是长期协作知识库；采用固定文件名，便于 git 历史连续。
> 基线：`v0.5.3`（文档版，无源码改动）之后的文档整理；版本 0.5.4。
> 修改时间：2026-12-08 01:55

## 1. 项目概览

- **定位**：Qt 6 / C++17 / CMake 轻量故事板应用。一张画布多图层，图层内放曲线、直线、图片、文字与常见图形；画布存为 UTF-8 JSON（`.sbcanvas`），可导出 PNG / JPEG / PDF / SVG / Excalidraw。
- **技术栈**：Qt 6.5+（验证链 GCC 15.1 + Qt 6.12 mingw1510_64，macOS 用 AppleClang），CMake 3.21+，C++17，AUTOMOC/AUTORCC/AUTOUIC。
- **版本管理**：版本号只在 `CMakeLists.txt` 的 `project(... VERSION ...)` 维护（当前 0.5.4），Windows 版本资源由 `resources/app.rc.in` 从 `PROJECT_VERSION` 生成；每次版本 +1 须同步 README。
- **许可证**：GPL-3.0-only；Qt 以动态链接使用（LGPLv3），见 `LICENSE-LGPL-3.0` 与 `THIRD-PARTY-NOTICES.md`。
- **仓库状态（2026-12-08 01:55）**：`main` 到 `v0.5.3` 之后的文档提交（`v0.5.4` 随本次推送）；`win_sign` 分支一律忽略（不取回不删除）。
- **正文分工**：功能规则只在第 5 节写一次（按功能合并），架构只讲结构（第 4 节），环境坑与未验证项在第 10 节；README 只留摘要并指向本文。各节标题都标了实现目录，改代码时先改对应小节并重核数字；文档改动随功能提交或 tag 一起提交。

## 2. 目录结构与规模

代码行按「去掉空行与注释」统计，2026-12-08 按本机 `src/` 实测；新增文件后重跑统计再改表。

| 目录 | 职责 | 文件数 | 代码行 |
| --- | --- | --- | --- |
| src/app | 启动、设置、日志、自动备份、标签页 / 文档 / 全屏 / 停靠 / 快捷键控制器 | 38 | 6 272 |
| src/scene | CanvasScene：图元集合、图层、分组、层内叠放、序列化、撤销命令 | 30 | 7 358 |
| src/canvas | CanvasView 与画布交互控制器族 | 30 | 3 821 |
| src/items | CanvasItem 基类，下分 shapes / lines / text / polygon / properties / geometry | 118 | 10 116 |
| src/ui | MainWindow、面板、对话框、图标、builder、widgets | 106 | 13 996 |
| src/io | Excalidraw 往返、图片导入导出、内嵌图片压缩、自定义图形模板 | 24 | 2 878 |
| src/ops | 布尔运算、区域合并、对齐、按线分割、函数公式解析 / 采样 / 识别 | 29 | 4 158 |
| src/lineart | 图片线稿化流水线与参数对话框 | 16 | 1 177 |
| src/selftest | 自检上下文与按功能分组用例 | 75 | 19 138 |
| **合计** | | **466** | **68 914** |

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

- **CanvasScene（src/scene，QGraphicsScene 子类）**是唯一状态源：图元集合、图层（LayerDomain）、分组（GroupDomain）、层内叠放、背景、画布尺寸、序列化。按职责拆成 12 个分片（Items / ItemLifecycle / ItemStacking / Layers / LayerStack / Groups / Clipboard / Serialization / Canvas / Hit / Text / Bindings）+ `CanvasScene.cpp` 本体，共 13 个 TU，另有 ItemHeightPlanner、ItemNameService、ItemTypeConversion、ObscurationAnalyzer。
- **CanvasView（src/canvas，QGraphicsView 子类）**负责视口交互，交互逻辑拆成控制器族：Stroke（画笔）、TextEditor（内联文字）、ItemInteraction、ItemHandles（手柄）、Resize、Pan、Zoom、Background、ContextMenu、GroupBox、HitTester、ClosedStrokeConversion、ViewCursor。
- **ui/ 主窗口拆分**：`mainwindow/`（App / EditActions / Insert 控制器，函数插入是 MainWindow 成员而非独立控制器）、`builder/`（菜单 / 工具栏 / 状态栏 / 动作工厂）、`panels/`（layers、properties、customshape）、`dialogs/`、`settings/`（按页拆分的设置控件）、`icons/`（IconFactory 分族绘制）、`widgets/`（属性行 ValueRows / FillStrokeRows、RowMetrics、StyleController 等）。

### 4.2 图元体系（src/items）

- **CanvasItem（QGraphicsObject）**是所有图元基类，带稳定 uid；几何辅助在 `CanvasItemGeometry.*` / `ItemPlacement` / `ItemStack`；遍历走 `CanvasItemVisitor` 双分派。
- **shapes/**：`ShapeAbstractItem` 抽象基类 + 按图形各成类（Ellipse、Triangle、Hexagon、Star、Star4、Hexagram、Heart、FlagWave、Scroll、Cylinder、Diamond、Parallelogram 家族、DoubleArrow、Callout、Sector 等）+ `Rectangle`（兜底类型）；工厂在 `ShapeFactory`，菜单顺位在 `ShapeMeta`。图形类型集合与菜单口径见 5.1。
- **lines/**：LineAbstractItem 基类 + StraightLine、Curve、Arc、Angle、Sine（正弦波）；端点吸附与绑定下沉在 LineAbstractItem。
- **polygon/**：PolygonItem 专指布尔运算 / 闭合笔画的合并产物；`PolygonAccess` 提供访问入口，顶点旋钮在 VertexAngleKnob。
- **text/**：TextItem，容器绑定折行、下划线 / 删除线、对齐、竖排。
- **properties/**：FillAttributes / StrokeAttributes / TextAttributes / ImageFill / ArrowStyle + `ItemPropertyCatalog` 描述符目录；属性行按属性键动态生成，读写走描述符回调，提交统一走 PropertyCommitService / ItemPropertyCommand。
- **geometry/**：StrokePath / StrokeGeometry / StrokeSmoothing（画笔轨迹）、ShapePathBuilder / ShapePainter / ShapeHitGeometry、CurveGeometry、EllipseGeometry / EllipseAxis、TriangleGeometry、LineGlyph。

### 4.3 撤销体系（src/scene/Commands.h）

21 类 QUndoCommand：AddItem / AddItems（批量整批一条命令）/ RemoveItems、Geometry、PolygonPath、Group / GroupRename、Background、CanvasSize、ItemStack、TextItem、TextContainer、Rotation、ConvertItem、LineRoute、Mirror、StrokeSmooth、ArrowBinding、ItemProperty、ItemFlags、LayerState。撤销历史上限 300 步，挤出时释放孤儿图元；生命周期命令不得写幽灵撤销。

## 5. 功能与规则

每项功能只在本节出现一次：入口、实现位置、规则、限制写在一起。README 的同类条目只留三句摘要。

### 5.1 常见图形与线条（src/items/shapes、src/items/lines、src/io/CustomShapeTemplates）

- **入口**：工具栏与「插入 → 常见图形」共用 `ShapeMeta::AllTypes` 的 `menuOrder`，15 项进菜单；`ShapeType` 共 17 个值，工厂 16 条。
- **类型口径**：`RECTANGLE`（直角矩形）已退出菜单、`menuOrder = -1`，是未知 `shapeType` 的兜底类型，函数识别等内部路径仍在用；`POLYGON` 没有工厂条目，仅为布尔 / 闭合产物的 `shapeType()` 占位。空心箭头 `ARROW` 与立方体 `CUBE` 已整型撤除，旧文件里的 `shapeType: "arrow"` / `"cube"` 按未知类型退化成矩形（不做兼容）。
- **落盘与顺序**：一律存字符串（如 `hexagon`、`scroll`，旧 `flag_curl` 兼容读入）；枚举值只影响内存序，新增插在语义位置而非追加末尾；菜单顺序只有 `menuOrder` 一个来源，工具栏与菜单共用。
- **插入后可调**：大小、半轴、角度、描线与填充样式。
- **线条**：直线、箭头、弧线、角线、正弦；花括号已改为曲线图元，不占 `ShapeType`。
- **自定义图形**：`.sbcanvas` 放进配置目录 `shapes` 子目录即成模板，按子目录分页；按模板里的矢量图元原类型重建，模板中的文字与图片不进图形，模板改动不回写已有画布；`examples/shapes` 随包附 25 个儿童简笔画，构建后自动拷到可执行文件旁。

### 5.2 线条分割与箭头绑定（src/ops/LineSplit*、src/items/lines）

- **分割**：先选为底、后选当刀；线条之间也能互切；刀线切口按当前描线宽度落缝。
- **绑定**：箭头端点绑定目标图元（focus 存归一化轮廓位置），拖动 / 缩放期间实时重算；删除目标时在同一条撤销宏内清空指向它的绑定；导出不写悬空绑定。

### 5.3 画笔与闭合笔画（src/canvas/Stroke*、ClosedStrokeConversion、src/ops/ClosedLoops）

- **画笔**：按描线样式画曲线，只按自己画过的轨迹成形，不吸附旁边的图元；`Ctrl+Shift+B` 简化选中曲线的拐点（StrokeSmooth 命令）。
- **判闭合**：收笔与已有轨迹相交，或首尾相距 6px 内。
- **相交闭合**：按交点切出轨迹真正围出的那一环——环外的引线与尾巴不进填充区，交点也不留残线；两种闭合法都成立时取面积大的那个（圈内再画小圈仍取外圈）。
- **产物**：按中心线内域转成多边形，只留外轮廓；填充为「无」时只不填色。

### 5.4 函数生成图元（src/ops/Formula*）

- **入口**：「插入函数」（`Ctrl+F`）；1 单位 = 1 格 = 64px，y 向下为正。
- **表达式**：`y=f(x)`、`x=g(y)`、参数式、极坐标；`;` 分段、`|` 多段。
- **识别**：直线、弧、正弦、角线，以及椭圆、扇形、矩形、三角形、平行四边形、菱形、正六边形；认不出落成曲线；闭合链再加一个无描线的填充面；极点断链按两轴判定（PoleRule）。
- **组织**：一次插入的多件自动成组，整次插入只占一条撤销；产物写来源备注，是普通图元，不能回改成公式。
- **预览**：默认 2 格宽（100%），10%–400% 可调。
- **限制**：区间跨度上限 128 格，每段最多 2048 点、16 段；振幅超限时整条等比缩小。

### 5.5 文字与排版（src/items/text、src/canvas/CanvasTextEditor）

- **输入**：`Ctrl+T`（插入菜单「插入文字…」）在当前光标处内联输入，应用级快捷键，面板浮窗或全屏 HUD 激活时同样可用；输入控件与弹窗内让位；没有正文的文字图元不允许存在。
- **排版**：可绑定图形随容器折行；支持下划线、删除线、对齐与竖排；同一图元内不支持混排字号与颜色。
- **编辑跟随**：视图尺寸变化时内联编辑框重新贴合（`SyncToView`）；ShortcutOverride 只认领输入 / 移动 / 删除 / 剪贴板 / 撤销键，窗口级动作打字时不被吞。

### 5.6 图元编辑与结构（src/ops/BoolOps*、src/scene/GroupDomain / LayerDomain）

- **布尔**：多选可联合、组合、相交、剪除、拆分，产物全是 PolygonItem——保留路径与样式（含虚线、纹理填充），圆角、图形类型与文字内容不再可编辑，不连通部分各成一个图元，都不能拆回原图元。
- **参与者**：合并只收填充图形与文字，线条类排除；剪除以最先选中图元为底，框选时以最底层为底。
- **分组**：同层才可成组、可嵌套、只能整体解组；GroupDomain 是 groupId 登记表（非 Composite），复制 / 粘贴重建组记录并把引用改指副本。
- **图层**：粘贴落活动图层；删除仅支持空图层；顺序用面板拖拽或按钮上移 / 下移；面板支持图元行与按组显示。
- **选中顺序**：逐个点选保持点击先后；框选与全选按叠放自下而上；`Ctrl` 点选加选不会被手柄或图层优先抢走。
- **锁定与链接**：锁定图元仍可选中查看但不能改，画布显示锁角标，link 随 Excalidraw 导出带出。
- **顶点与对齐**：多边形顶点可用旋钮逐个拖，旋钮只挑较尖的拐点、彼此留足间距，与外框缩放方块重叠时优先认顶点；另有六向对齐与等间距。

### 5.7 图片与线稿化（src/io/ImageStore、ImageCompression、src/lineart）

- **图片**：随图元缩放旋转；可作填充按拉伸、适应、平铺摆放并裁剪（CropImageDialog）。
- **内嵌**：按显示尺寸 2 倍以 PNG 保存，照片类体积偏大。
- **线稿化**：四档（保留细节 / 均衡 / 线条干净 / 大块概括）把位图转成可编辑曲线，颜色级数固定 6，档位差异在同色 / 相邻合并距离与简化容差（参数表见 README「命令行」）。
- **底色**：自动扣掉贴边平整的底色，底色被阴影打散或切成大色差碎块时仍可能留描边，底色超 98% 则放弃扣除。
- **命令行**：`--lineart-*` 细项可逐个覆盖档位值（参数见第 7 节），不写回配置。

### 5.8 导出与 Excalidraw 往返（src/io/ExportWriter、BatchPageExport、HeadlessExport、Excalidraw*）

- **导出**：`Ctrl+E` 导出当前或全部画布；多页合成一个 PDF，或按 `_01_画布名` 逐页出图；支持页眉、页脚与页码，SVG 与位图同写真实页码；格式 PNG / JPEG / PDF / SVG。
- **范围与像素**：默认取画板矩形，`--export-dpi`（默认 96）换算像素；单边超过 12000 px 时整张等比缩小（`ExportWriter` 的 `MAX_SIDE`）。
- **无头导出**：`--export-canvas` 不开主窗口，成功逐行打印路径，失败打印原因并返回非 0。
- **Excalidraw**：元素级字段往返（样式、分组、frame↔图层、绑定、容器文字、图片、link、locked），半透明描边往返不丢透明度；导入支持 `.excalidraw` 拖放与剪贴板。

### 5.9 画布、文件与备份恢复（src/app/Canvas*、Document*、Backup*、PathUtils）

- **多画布**：标签页；`Ctrl+Tab` 切换；双击改名，关闭按钮仅悬浮时显示；`Ctrl+Shift+D` 复制成新标签（副本换新 uid、清空撤销栈）；画布内复制保持组记录与绑定关系；支持跨实例粘贴、批量打开与最近画布。
- **路径同一性**：Windows 按盘的口径比 canonical、不区分大小写（`probe.png` 与 `PROBE.PNG` 是同一份，不开第二页），Linux 区分大小写（`A.png` 与 `a.png` 是两份）；一侧还没落盘时退回「不区分大小写」的标签口径。MinGW libstdc++ 的 `std::filesystem::equivalent` 在本机恒真，不能用来判实体同一。
- **自动备份**：只一枚跨画布共享定时器；恢复目录固定单一且可设置（默认用户数据目录）；换目录时提示并搬走旧备份，软链接按链接本体搬、跨目录按 id 配对，逐文件成败不整树回滚，元数据没落成不算备份成功；解析结果进程内缓存，配置写入后失效。
- **遗留**：ItemByUid 线性查找在千级图元下会掉帧（批量路径已改用名称与高度索引）；GUI 运行期性能未做基准测试。

### 5.10 设置、日志与语言（src/app/Settings*、LogService、translations）

- **设置页**：画布 / 画笔 / 线稿 / 日志四页；画布目录可迁移旧文件，恢复目录、界面语言、日志级别与日志目录可改。
- **日志**：固定英文；每个画布独立文件，按条目清理 14 天前；只记实际变化的属性及前后值。
- **语言**：zh / en / system 三档，`--set-language` 写入后退出；`storyboard_zh.ts` 手工维护，禁跑 lupdate（见 9 节翻译约定）。

## 6. 自检体系（src/selftest）

- 入口登记在 `selftest/core/SelftestEntries.h`（73 个 Run* 入口），按功能分目录：core、items、layers、lineart、groups、merge、properties、scene、ui；调用顺序与历史自检断言顺序一致，段内依赖前序段场景状态。
- 运行：`QT_QPA_PLATFORM=offscreen ./build/bin/$APP --self-test build/selftest.txt`，共 1644 条，`SUMMARY` 行给通过 / 失败数（全部通过时 `0 failed`）。报告是边跑边写，读到 `SUMMARY` 才算跑完；自检进程会占住 `bin/StoryBoard.exe`，跑完再编译才不会 Permission denied。
- 基线：整包拷到仓库外（如 `%TEMP%`）跑应 0 failed；本机仓库目录因 ACL 会有固定的环境性失败，成因与环境坑见第 10 节。
- 用例取舍：界面只验按钮 / 图标 / 菜单显隐与图元在各模式下的显示互动；其余验编辑操作本身（几何、图层、分组、合成、文字、图片、格式读写、导出）；翻译只审齐全性，不比对文案；纯布局尺寸、控件规格与顺序类断言不进自检；用例与期望值全英文化，期望值走运行时翻译。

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

## 8. 近期演进

- **0.5.4（文档版，tag `v0.5.4`）**：无源码改动。知识库按功能合并去重——原「功能模块地图」表格与「功能细节」并为第 5 节（5.1–5.10），原「关键领域规则」拆入对应小节，「已知限制」回到各功能条目，第 10 节只留跨功能的环境坑；同时按本机 `src/` 校正数据：各目录代码行（合计 68 914）、`CanvasScene` 12 分片 + 本体、导出单边 12000 px 上限，删掉无实现的「2px 余量」与「3200 件图元整批刷新」说法。约定文档随功能提交或 tag 一起提交。
- **0.5.3（文档版，tag `v0.5.3`）**：无源码改动。README 功能压到每条三句以内、细节并入本文第 5 节，三张截图按 0.5.2 界面重拍（`--ui-screenshot` / `--settings-screenshot` 走 `QT_QPA_PLATFORM=windows` 出图，离屏平台无 CJK 字体会出方框）。
- **0.5.2（路径判定修复，tag `v0.5.2`）**：`PathUtils::SamePath` 原先在两份都落盘时直接比 `canonicalFilePath()` 字符串，而 Qt 6.12 的 canonical 保留调用方传入的写法，`probe.png` 与 `PROBE.PNG` 被判成两份、同一画布开出第二个标签；改为按平台口径比 canonical，自检里「Existing files…」的真名基准改用写读内容判定（现行判据见 5.9）。
- **0.5.1（tag `v0.5.1`，`1715c1a` → `0292e46`）**：撤除空心箭头与立方体——`ArrowItem`、`CubeItem`、对应 `ShapePathBuilder` 分支、工厂条目、译文与相关自检一并删除（工厂 18 → 17、枚举 19 → 18），演示场景两支箭头改「直线 + 开口箭头」并重新生成 `examples/demo-canvas.sbcanvas`（现行类型口径见 5.1）。同时收敛菜单与快捷键：直角矩形移出菜单、圆角矩形预置项排到三角形之后（首个菜单项回到椭圆）、直线箭头紧随直线；`Ctrl+T` 升 `Qt::ApplicationShortcut`（模态框与内联编辑器里让位）；插入文字 `T` → `Ctrl+T`，「函数…」改名「插入函数」；全屏浮动栏函数按钮按 26px 重绘。自检同步菜单顺序、工具栏按钮数（19 内建 + 3 预置）、形状画布条目数与语言切换首项。
- **0.1.x → 0.5.0 主线**：Excalidraw 完整往返 → 属性描述符体系重构 → 图层 / 分组面板 → 多画布与自动备份 → 日志体系 → 矢量多页导出 → 图片压缩与裁剪 → 锁定 / 链接 / 备注 → 画布目录迁移 → 画笔闭合转多边形 → 文字内联编辑 → 函数生成图元（0.5.0 核心）→ 恢复目录收敛为单一可配置目录（0.5.0）。
- **恢复目录链（0.5.0 收尾）**：把恢复目录收敛为单一可配置目录（旧备份搬移、软链接与大小写口径、跨目录配对等迁移规则见 5.9）。
- **0.5.0 后的 4 笔修复（`1cd530e`→`a5fcb84`，均带自检）**：
  1. `1cd530e` LayerPanel / LayerRow：tooltip 改用 `layer.id`，不再随行位置漂移；
  2. `c77349c` CanvasTextEditor 的 ShortcutOverride 收窄为 `IsTextEditingKey` 白名单（TextEditShortcutTests 补断言）；
  3. `333e5b5` CanvasView 增加 `resizeEvent`，视图尺寸变化时内联编辑框重新贴合（TextEditFollowTests 补断言）；
  4. `a5fcb84` CanvasScene 记录 `m_fullExtent`，图元挪回旧范围时把撑大的 sceneRect 收回去，滚动条不再残留（ExtentFastPathTests 补断言）。
- **Windows 全量构建的两笔修复（`ad74776`、`490204d`）**：`IconId::DELETE` 与 `winnt.h` 宏冲突改名 `TRASH`（同步 5 处引用）；`MultiCanvasTests` 4 处内联读盘收敛为 `ReadFileBytes` 并判返回值，消掉 Qt 6.12 `nodiscard` 告警。验证：`--clean-first` 0 warning / 0 error，自检 0 failed，格式与命名检查通过。
- **核对方式**：结构与数字以本机 `src/` 实测为准；改代码后先回第 5 节改规则，再回第 8 节补演进，README 的功能与命令行表述与本文同源。

## 9. 工具链与开发约定

| 项 | 约定 |
| --- | --- |
| 代码规模 | 新 `.cpp` 按 cloc ≤500 行；QWidget 子类 ≤800 行；超限按职责拆分 |
| 格式化 | 根目录 `.clang-format`（4 空格、120 列、函数大括号换行、枚举值一行一个），clang-format 18.1.8，提交前跑 `scripts/check-format.sh` |
| 命名 | 华为风格：类型 / 函数大驼峰、成员 `m_aaaBbb`、静态 `s_`（白名单）、全局 `g_aaaBbb`、局部与参数小驼峰、枚举值与常量全大写；Qt 虚函数覆盖豁免；`scripts/naming-check.sh` 随 pre-commit 跑（缺 clang-tidy 时跳过；非 .cpp 提交需 `SKIP_NAMING_CHECK=1`） |
| 文件名 | `<领域><职责>`，禁用 Helpers / Utils / Common；`scripts/check-file-names.py` 体检 |
| 快捷键 | 一个动作一个主键，标准键可作副键；新动作按「文件 → 视图 → 编辑 → 插入 → 帮助」插入 |
| 翻译 | `storyboard_zh.ts` 手工维护（uiText 用独立 StoryBoard 上下文），禁跑 lupdate；`check-translations.py` 只读对账；打 tag 前跑 `check-translation-coverage.py` 反推缺口补齐 |
| 文档 | README 以简洁为主（命令行与时间信息照实保留）；本文随仓库入库、固定文件名，功能规则只写在第 5 节；方案 / 需求 / 变更留档不入库；一次性文档文件名带日期时间后缀（精确到分钟），文内注明修改时间；**文档改动不单独提交，随功能提交或 tag 一起提交**，改代码时同步改对应小节 |
| Git | 分功能提交；本地未经明确指示不 push；win_sign 分支忽略；平台相关（沙箱 / 豆包）脚本与注释禁止入库 |
| 打 tag / 打包 | 打 tag 前按最新功能刷新文档、补译文缺口；用户未明确要求不打 tag、不打包；版本号只在用户明确要求时 +1；便携包内须含 README.md（`scripts/package-portable.sh`） |
| 打包 | Windows 用 windeployqt + qoffscreen；便携自检基线随版本核对 |
| 本机工具链 | Qt `D:\Qt\6.12.0\mingw_64`、GCC `D:\Qt\Tools\mingw1510_64`、CMake `D:\Qt\Tools\CMake_64\bin`、Git `D:\Program Files\Git\cmd\git.exe`；构建目录为 MinGW Makefiles，命令行需自行前置这些目录（PATH 不含 System32）；clang-format 18.1.8 可用 `python -m pip install clang-format==18.1.8` 取得 |

## 10. 环境性限制与待验证

- **仓库树 ACL**：本机仓库目录（含 `build/`、`examples/`）带平台 ACL，应用进程删 / 移 / 恢复类用例必现 14 条失败（首条「工作目录允许删文件」），与代码无关；把整包拷到系统临时目录再跑即 0 failed。应用进程也无法在 `examples/` 里写文件，`--demo-canvas` 要先写到 `build/` 再拷回。
- **自检与进程**：自检用户目录指到工作目录，不写真实配置与恢复目录，勿用 `STORYBOARD_CONFIG` 隔离（会破坏配置类用例）；报告路径决定工作目录（`<报告所在目录>/storyboard-selftest-work`），指到包外陌生目录会走成导出模式、退出码 1 且不写报告；两个自检并发共用一个工作目录会把删除 / 移动类用例踩成假失败；Windows offscreen 偶发 `0xC0000005`，重跑即好。
- **增量构建**：构建被打断可能残留 0 字节 `.obj`，链接报 “member ... is not an object”，删掉该 `.obj` 重编即可。
- **未验证项**：GUI 运行期行为未在无头环境复验；macOS / Linux 的构建与打包分支已提供，未在对应主机实机验证。
