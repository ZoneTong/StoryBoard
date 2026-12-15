# StoryBoard 知识库

> 本文档随仓库入库维护（`.gitignore` 不再忽略），是长期协作知识库；采用固定文件名，便于 git 历史连续。
> 只写当前实现：规则与参数写第 5 节，历史只记功能变迁（第 8 节）。
> 修改时间：2026-12-15 11:56

## 1. 项目概览

- **定位**：Qt 6 / C++17 / CMake 轻量故事板应用。一张画布多图层，图层内放曲线、直线、图片、文字与常见图形；画布存为 UTF-8 JSON（`.sbcanvas`），可导出 PNG / JPEG / PDF / SVG / Excalidraw。
- **技术栈**：Qt 6.5+（验证链 GCC 15.1 + Qt 6.12 mingw1510_64，macOS 用 AppleClang），CMake 3.21+，C++17，AUTOMOC/AUTORCC/AUTOUIC。
- **版本管理**：版本号只在 `CMakeLists.txt` 的 `project(... VERSION ...)` 维护，Windows 版本资源由 `resources/app.rc.in` 从 `PROJECT_VERSION` 生成；README 与本文都不写当前版本号，改版本只动 `CMakeLists.txt`。
- **许可证**：GPL-3.0-only；Qt 以动态链接使用（LGPLv3），见 `LICENSE-LGPL-3.0` 与 `THIRD-PARTY-NOTICES.md`。
- **仓库状态（2026-12-08 10:20）**：`main` 与 `origin/main` 同步；`win_sign` 分支一律忽略（不取回不删除）。
- **正文分工**：功能规则只在第 5 节写一次（按功能合并），架构只讲结构（第 4 节），环境坑与未验证项在第 10 节；第 8 节只记各版本的功能变迁，不写实现过程。README 只留摘要与本文入口。各节标题都标了实现目录，改代码时先改对应小节并重核数字；文档改动随功能提交或 tag 一起提交。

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
- **Windows 头文件宏陷阱**：`FileOps.h` 引入 `qt_windows.h`，`winnt.h` 的 `DELETE`（0x00010000）会把同名标识符替换成数字，图标枚举因此用 `TRASH`；新增枚举值 / 成员 / 局部变量时避开 `DELETE`、`ERROR`、`TEXT`、`IN`、`OUT`、`SMALL`、`NEAR`、`FAR` 等 Windows 宏名。Linux 侧编译发现不了，必须在 Windows 全量构建验证。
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

本节只描述当前实现，按功能分节，不按版本记录。每节依次给出**最高约束（不变量）**、**处理流程**、**异常与回退**；处理流程按运行顺序编号，失败与回退分支集中归并，不参与顺序编排。源码位置标注在节标题中；定位一律写文件与类、结构、枚举、函数、常量名，不写行号。改代码后需回核本节常量。

### 5.1 常见图形与线条

源码：枚举 `ShapeType` / `FillStyle` 与 `ShapeMeta::AllTypes` / `TypeToString` / `TypeFromString`（`src/items/geometry/ShapeMeta.cpp`）；结构 `ShapeDescriptor`（字段 `menuOrder`）与 `ShapeFactory::Create`（`src/items/shapes/ShapeFactory.h`）；结构 `CustomShapeTemplate` / `CustomShapePart` 与 `LoadCustomShapeTemplates` / `CreateTemplateItems`（`src/io/CustomShapeTemplates.h`）

**最高约束**：图形类型与填充样式的持久化标识为字符串；解析失败统一回落为 `RECTANGLE`，不得依据枚举序号或类型表位置推断。

**处理流程**

1. 顺位来源：`ShapeDescriptor::menuOrder` 为工具栏与「插入 → 常见图形」的唯一顺序源。`ShapeMeta` 过滤 `menuOrder >= 0` 的条目并按该值升序排列，共 15 项；新增图形只改描述器，不改菜单代码。
2. 类型与创建器：`ShapeType` 定义 17 个枚举值，`ShapeFactory` 提供 16 条创建器。`RECTANGLE` 的 `menuOrder = -1`，仅作为回落类型，不进入菜单；`POLYGON` 无对应创建器，仅供布尔运算与闭合笔画产物通过 `shapeType()` 复用渲染。
3. 几何基准：插入时取 2 格边长（128 px）；此后可调整外接尺寸、椭圆半轴、旋转角、描线样式与填充样式。
4. 序列化：类型与填充均写字符串（如 `hexagon`、`scroll`）；读入时兼容旧标识别名（`flag_curl`）；新增类型插入语义相邻位置，既有枚举序号的含义不随插入改变。
5. 自定义图形模板：配置目录下 `shapes/<子目录>/*.sbcanvas` 为模板来源，子目录名即分页名；重建实例时按图元原有矢量类型还原；`examples/shapes` 随包提供 25 个儿童简笔画，构建后复制至可执行文件同目录。

**异常与回退**：`arrow`、`cube` 等已不在类型表中的标识按 `RECTANGLE` 读入；模板中的文字与图片图元不参与实例化；模板文件变更不回写已打开的画布。

**边界说明**：线条族（直线、箭头、弧线、角线、正弦）与花括号不占用 `ShapeType` 枚举值，独立于图形类型表。

### 5.2 线条分割与箭头绑定

源码：`LineSplitOps::Supports` / `Apply` 与 `IsFillTarget` / `IsKnifeItem`（`src/ops/LineSplitOps.h`）；`Cut` / `MakePiece` / `ScenePolyline`（`src/ops/LineSplitPieces.h`）；结构 `BoolOpsParticipant` 与 `CollectParticipants`（`src/ops/BoolOpsParticipant.h`）

**最高约束**：刀必须为线条类图元，被分割对象必须具备填充空间（含 `FILLED_AREA` 层的多边形或形状类图元）；两者轮廓无交点时，整次操作不产生图元，也不压入撤销栈。

**处理流程**

1. 角色判定：选中集中最后一条可编辑线条为刀（交互约定：先选者为底，后选者为刀），底对象须满足 `IsFillTarget`。
2. 求交：以底图元轮廓路径与刀线路径求交，得到交点序列。
3. 切缝：在交点处按刀线当前描线宽度让出缝隙，缝宽随描线样式变化；每段结果独立构造为 `PolygonItem`，继承底图元样式。
4. 绑定维护：箭头端点以归一化轮廓位置（focus）绑定目标，目标移动或缩放期间实时重算端点；删除目标时，在同一撤销宏内清空所有指向该目标的绑定。

**异常与回退**：选中不足两个、底对象无面积层、刀非线条、轮廓无交点，均立即返回，不生成图元、不压入撤销栈；导出时不产出悬空绑定。

### 5.3 画笔与闭合笔画

源码：结构 `ClosedStrokeConversion::Style` / `Result`（字段 `gap` / `gapLimit` / `area` / `minArea` / `crossed`）与 `Convert`、常量 `MIN_GAP` / `MIN_AREA_BASE`（`src/canvas/controllers/ClosedStrokeConversion.h`）；`ClosedLoops`（`src/ops/ClosedLoops.h`）；`CanvasStrokeController`（`src/canvas/controllers/CanvasStrokeController.h`）

**最高约束**：一次闭合最多产出一个填充环；相交与首尾相接同时成立时取面积较大者。

**处理流程**

1. 采集：笔画仅由自身轨迹采样点构成，不对邻近图元吸附；采样后进入平滑。
2. 闭合判定：与已有轨迹相交，或首尾端点距离 ≤ `MIN_GAP`（6 px）。
3. 环提取：相交情形按交点对轨迹自交切分，取交点围合的单环；环外引线与尾段不纳入填充区，交点处不残留线段。
4. 面化：以中心线围合域转换为多边形，仅保留外轮廓。
5. 简化：`Ctrl+Shift+B` 调用 StrokeSmooth 简化，与闭合判定互不影响。

**异常与回退**：既不与已有轨迹相交、首尾距离又大于 6 px 时，保留开放曲线，不转面；围合面积小于 `max(MIN_AREA_BASE = 9, 描线宽度²)` 时不转面；填充样式为「无」时仅省略填充，几何不变。

### 5.4 函数生成图元

源码：枚举 `ShapeKind`、结构 `ShapeGuess`（字段 `wideSine` / `vertices`）与 `ClassifyLine` / `ClassifyFace`（`src/ops/FormulaShapeClassifier.h`）；结构 `SampleOptions`（字段 `maxSamplesPerBranch` / `maxBranches` / `maxSpanCells` / `joinTolerance`）、`Chain` / `Issue` 与 `Sample`（`src/ops/FormulaPlot.h`）

**最高约束**：解析或采样任一项越限即失败返回，不产生图元；单次插入的全部产物共处一条撤销记录。

**处理流程**

1. 坐标系：1 数学单位 = 1 格 = 64 px，y 轴向下为正；公式坐标直接映射至逻辑坐标。
2. 表达式解析：支持 `y=f(x)`、`x=g(y)`、参数方程与极坐标；`;` 分隔分段，`|` 分隔多条。
3. 采样：`maxSamplesPerBranch = 2048`（每段上限，下限 16 点）、`maxBranches = 16`、`maxSpanCells = 128`；相邻段端点距离 ≤ `joinTolerance = 16` px 视为相接。
4. 线类识别：按 直线 → 正弦 → 弧 → 角线 顺序逐一判定，命中即终止；正弦周期过密时仍以 `wideSine` 标记保留并提示。
5. 面类识别：按 椭圆 → 扇形 → 多边形 顺序判定，仅对闭合链生效。
6. 图元生成：命中即转为对应内置图形；闭合链追加一个无描线填充面；极点处断链按两轴分别判定（PoleRule）。
7. 组织与来源：产物多件时自动成组，整次操作一条撤销；每件写入来源备注；产物为普通图元，不可回改公式。
8. 预览：默认宽度 2 格（100%），可调范围 10%–400%。

**异常与回退**：解析失败，或点数、段数、区间跨度任一项越限时报错返回，不落图元；线类全部未命中时回落为曲线；面类抽稀后点数 < 4 或首尾开口 > 4 px 时不进入面族识别；定义域外采样点不写入 (0, 0)。

### 5.5 文字与排版

源码：类 `TextItem`（`ToJson` / `FromJson` / `GeometryOutline`）、`src/items/properties/TextAttributes`、类 `CanvasTextEditor`（`SyncToView`，`src/canvas/controllers/CanvasTextEditor.h`）

**最高约束**：无正文的文字图元不得保留，退出编辑即丢弃，且不产生撤销记录。

**处理流程**

1. 入口：`Ctrl+T`（或「插入 → 插入文字…」）在光标处创建内联编辑框；该快捷键为应用级，面板浮窗与全屏 HUD 激活时仍生效。
2. 排版：绑定容器时按容器宽度折行，整块处于容器左 / 右外侧时改按文字自然宽折行；支持字号、下划线、删除线、水平对齐与竖排；同一图元内字号与颜色保持统一。
3. 容器文字交互：拖拽永不改变归属——自由文字拖入图形不绑定、容器文字拖出 / 拖入都不解绑也不换绑，松手即普通位移并入 `Move item` 记录；位置按派生偏移（文字中心相对容器中心的位移，不落盘）随容器移动 / 缩放跟随；等比缩放写真实字号——拖文字自身角柄按指针到对角锚点的距离比，缩放容器按宽比带动，撤销与几何合成一条宏；编辑面板「所属图形」行提供解绑与位置预设下拉（上 / 下 / 中心 / 左 / 右，边档贴容器外缘留 4px 间隙，左 / 右档按自然宽折行），预设走一条几何撤销记录。
4. 按键分流：`ShortcutOverride` 仅认领文字输入、移动、删除、剪贴板与撤销类按键，其余交由场景处理。
5. 视图跟随：视图缩放或窗口尺寸变化时调用 `SyncToView` 重新贴合编辑框。

**异常与回退**：正文为空或仅含空白时丢弃图元；焦点位于输入控件或模态弹窗内时，窗口级动作（`Ctrl+T`、`Ctrl+F` 等）让位给输入。

### 5.6 图元编辑与结构

源码：枚举 `BoolOps::Operation` 与 `BoolOps::Supports` / `Apply`（`src/ops/BoolOps.h`）；结构 `BoolOpsParticipant` 与 `CollectParticipants`（`src/ops/BoolOpsParticipant.h`）；类 `GroupDomain`（`SetParent` / `ChildGroups`，`src/scene/GroupDomain.h`）；类 `LayerDomain`（`SetLayers` / `ActiveLayerId`，`src/scene/LayerDomain.h`）；结构 `CanvasLayer`（`src/items/CanvasTypes.h`）

**最高约束**：布尔与分割产物一律为 `PolygonItem`，保留样式但不可再编辑，且不可拆回原图元。

**处理流程**

1. 选择顺序：逐个点选保持点击先后；框选与全选按叠放自下而上生成序列；`Ctrl` 加选不被手柄或图层行抢占。
2. 参与者过滤：仅收纳可编辑图元；线条类（直线、箭头、括号、弧、曲线，以及无 `FILLED_AREA` 层的多边形）排除；组按整棵组树计为一个参与者。
3. 几何来源：取图元完整轮廓（`OutlineShape` / `PaintedShape`），而非可见涂色区；无填充或纹理填充的闭合图形同样按完整轮廓参与，否则联合结果被挖空。
4. 样式来源（donor）：具有填充空间者整体优先于零面积描线；同类之间按 `PriorityLess`（层 → `ZOrder` → `zValue`）比较，末位为 donor；绘制次序另行由叠放固定，不受 donor 选择影响。
5. 分层输出：填充区、描线带、文字字形分三层保存；文字仅填字形不描边；线条不叠加描线层。
6. 底图元：减法以先选者为底，框选情形以最底层为底。
7. 分组：仅同层可成组，支持嵌套，解组只能整体进行；组记录随复制 / 粘贴重建，引用改指副本。
8. 图层与锁定：粘贴落入活动图层；顺序以拖拽或上移 / 下移调整；锁定图元仍可选中查看，不可修改。

**异常与回退**：参与者为空或全部被过滤时不执行；跨层成组被拒绝；图层非空时不能删除；结果不连通时按连通域各自成图元，不可拆回原图元。

### 5.7 图片与线稿化

源码：结构 `LineArtConverter::Options`（字段 `colorLevels` / `paletteMergeDistance` / `minRegionArea` / `maxRegions` / `adaptiveDownscale`）与 `Result`、`Convert`（`src/lineart/LineArtConverter.h`）；`LineArtInternal::ExtractAtSide`（`src/lineart/LineArtPipeline.h`）；`src/io/ImageStore`、`src/io/ImageCompression`

**最高约束**：底色蒙版覆盖率达 98% 视为误判并回退为不扣底；尺寸不足或判定为纯色时直接报错，不以近似结果代替输出。

**处理流程**

1. 置入与内嵌：图片随图元缩放、旋转；可作填充按拉伸 / 适应 / 平铺并裁剪；内嵌按显示尺寸 2 倍保存 PNG，照片类体积偏大。
2. 预缩放：按长边上限（默认 11800 px，可由 `--lineart-max-side` 覆盖）等比缩放至处理尺寸。
3. 底色扣除：按贴边底色整片扣除。
4. 色块筛选（按序跳过）：贴边且面积 ≥ 整幅 1/5 的底色块；横跨或纵贯整幅的条带；小于最小面积的碎块。剩余区域数超过 `--lineart-max-regions` 时按自适应降采样重算（可关闭）。
5. 描边与简化：抗锯齿细条带平均宽度低于阈值（默认 1 px）不描边；轮廓按 RDP 容差简化为折线。
6. 参数体系：四档预置；颜色级数固定为 6；12 个 `--lineart-*` 细项逐项覆盖预置值，且不写回配置。

**异常与回退**：长或宽 < 4 px 时报「图片太小」；整幅与首像素差 ≤ 24 的近似纯色报「没有可描内容」；蒙版覆盖 ≥ 98% 回退为不扣底；`--lineart` 失败时打印原因并返回非 0。

### 5.8 导出与 Excalidraw 往返

源码：类 `ExportWriter`（`RenderPage` / `WriteImage` / `WriteSvg` / `WriteVectorPdf`，常量 `MAX_SIDE` / `POINTS_PER_INCH`）与结构 `VectorPage`（`src/io/ExportWriter.h`）；结构 `PageStyle`（`src/io/PageStyle.h`）；`RunHeadlessCanvasExport`（`src/io/HeadlessExport.h`）；`Excalidraw::SceneToStoryBoard` / `StoryBoardToScene` / `ElementsToItems`（`src/io/ExcalidrawFormat.h`）；`src/io/BatchPageExport`

**最高约束**：单边 12000 px（`MAX_SIDE`）为硬上限，超出时整张等比缩小，不裁切、不分块。

**处理流程**

1. 范围：取画板矩形并叠加页眉、页脚，按页排布。
2. 像素换算：由 `--export-dpi`（默认 96）换算像素尺寸；任一轴超过 `MAX_SIDE` 时按 `min(12000 / 宽, 12000 / 高)` 统一缩放，保证两轴均不超限。
3. 格式输出：`--export-formats` 逗号分隔，默认 png；PDF 多页合并为单一文件（`POINTS_PER_INCH = 72`）；位图按 `_01_画布名` 逐页命名；SVG 与位图均写入真实页码。
4. 无头导出：`--export-canvas` 不创建主窗口，成功时逐行打印输出路径。
5. Excalidraw 往返：按元素级字段映射（样式、分组、frame ↔ 图层、绑定、容器文字、图片、link、locked）；半透明描边保留透明度；备注经 customData 往返。

**异常与回退**：失败时打印原因并返回非 0，不保留半成品文件；超限时整体缩放，不做裁切或分块。

### 5.9 画布、文件与备份恢复

源码：命名空间 `PathUtils` 的 `SamePath` / `NormalizedPath` / `PathCaseSensitivity` / `IsInside`（`src/app/PathUtils.h`）；类 `AutoSaveService`（`Watch` / `MarkSaved` / `ScanOnStartup`，`src/app/AutoSaveService.h`）；`CanvasTabsController` 中以 `SamePath` 判同页处（`src/app/CanvasTabsController.cpp`）；类 `DocumentController`（`src/app/DocumentController.cpp`）

**最高约束**：同一文件至多打开为一页；同一性判定顺序固定，不得以字符串相等直接判定。

**处理流程**

1. 页面同一性判定（依序）：任一侧路径为空即判不同；两侧均可解析到文件实体时按平台口径比较 canonical 路径（Windows 不区分大小写，Linux 区分）；否则退回规范化路径比较，标签口径不区分大小写。
2. 开页与复制：`Ctrl+Tab` 轮换页面；`Ctrl+Shift+D` 复制为新标签（分配新 uid、清空撤销栈）；画布内复制保留组记录与绑定，支持跨实例粘贴与批量打开。
3. 自动备份：全进程仅一枚跨画布共享定时器；恢复目录单一且可配置；目录解析结果进程内缓存，配置写入即失效。
4. 更换目录：提示后搬迁旧备份；软链接按链接本体搬迁，跨目录按条目 id 配对。
5. 恢复：按条目 id 跨目录配对；目标目录已存在的文件按盘上实际文件名比较。

**异常与回退**：`probe.png` 与 `PROBE.PNG` 判为同一页；`A.png` 与 `a.png` 在 Linux 上判为两页；MinGW 的 `std::filesystem::equivalent` 恒真，不可用于实体同一性判定；目标等于自身或位于自身内时拒绝搬迁；写盘按文件逐个判定成败，不做整树回滚，元数据未落成不计为成功；目录被删除后于下一轮重建。

**性能约束**：`ItemByUid` 为线性查找，千级图元时交互掉帧；批量路径改用名称与高度索引；GUI 路径未做基准测量。

### 5.10 设置、日志与语言

源码：类 `AppSettings` 与枚举 `AppSettings::ShapesFolderError`（`src/app/Settings.h`）；`src/app/LogService`；`translations/`

**最高约束**：日志正文固定英文，仅记录实际发生变化的属性；版本号只维护于 `CMakeLists.txt`，文档不跟随版本号变动。

**处理流程**

1. 设置页：分为画布、画笔、线稿、日志四页；画布目录迁移与恢复目录换址均经 `FileOps` 原子搬迁。
2. 日志：每个画布一个独立日志文件；按条目清理 14 天前记录；每条记录属性修改前后的值。
3. 语言：zh / en / system 三档；`--set-language` 写入配置后退出。

**异常与回退**：`storyboard_zh.ts` 手工维护，不执行 lupdate；执行会把无 location 的手工条目标记为 vanished（见第 9 节）。

## 6. 自检体系（src/selftest）

- 入口登记在 `selftest/core/SelftestEntries.h`（73 个 Run* 入口），按功能分目录：core、items、layers、lineart、groups、merge、properties、scene、ui；调用顺序与历史自检断言顺序一致，段内依赖前序段场景状态。
- 运行：`QT_QPA_PLATFORM=offscreen ./build/bin/$APP --self-test build/selftest.txt`，共 1644 条，`SUMMARY` 行给通过 / 失败数（全部通过时 `0 failed`）。报告是边跑边写，读到 `SUMMARY` 才算跑完；自检进程会占住 `bin/StoryBoard.exe`，跑完再编译才不会 Permission denied。
- 基线：整包拷到仓库外（如 `%TEMP%`）跑应 0 failed；本机仓库目录因 ACL 会有固定的环境性失败，成因与环境坑见第 10 节。
- 用例取舍：界面只验按钮 / 图标 / 菜单显隐与图元在各模式下的显示互动；其余验编辑操作本身（几何、图层、分组、合成、文字、图片、格式读写、导出）；翻译只审齐全性，不比对文案；纯布局尺寸、控件规格与顺序类断言不进自检；用例与期望值全英文化，期望值走运行时翻译。

## 7. 命令行接口（`CommandLineOptions::Parse`，`src/app/CommandLineOptions.cpp`）

无参数启动进图形界面；第一个存在的 `.sbcanvas` 位置参数启动后直接打开。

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
| `--*-screenshot`（ui / settings / about / export / shape-menu / style-menu / brush-style-menu / brush-width-menu / fill-style-menu） | 截取对应界面存图 |

### 7.1 图片线稿化

`--lineart 图片.png [--lineart-out 输出.sbcanvas]`：按档位把位图转成曲线画布。默认均衡档、1 px 最细条带、线宽 1；长边超过 11800 px 先等比缩小，四周留 20 px 边距；失败打印原因并返回非 0。档位 0–3 依次为保留细节 / 均衡（默认）/ 线条干净 / 大块概括：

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

档位外的 12 个细项可逐个覆盖，不传取档位默认值，均不写回配置：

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

### 7.2 无头导出

`--export-canvas 画布.sbcanvas` 读画布直接出图，不开主窗口。范围取画板矩形，`--export-dpi`（默认 96）换算像素，`--export-formats png,jpg,pdf,svg` 逗号分隔、默认 png，`--export-out` 指定输出基名（省略则与输入同目录同名）。成功逐行打印路径，失败打印原因并返回非 0。

```bash
StoryBoard.exe --export-canvas demo.sbcanvas --export-out build/demo --export-dpi 192
StoryBoard.exe --export-canvas demo.excalidraw --export-formats png,pdf,svg
```

### 7.3 自检与诊断

| 参数 | 作用 |
| --- | --- |
| `--self-test [报告路径]` | 跑全部自检并写报告，`SUMMARY` 行给出通过 / 失败数 |
| `--set-language zh\|en\|system` | 写入界面语言设置后退出 |
| `--settings-probe` / `--settings-apply-probe` | 配置文件读 / 写冒烟探测 |
| `--render-demo` / `--demo-canvas` | 渲染演示画布、生成示例 `.sbcanvas` |
| `--open-shapes-probe` | 探测自定义图形目录能否打开并打印结果 |
| `--ui-screenshot`、`--settings-screenshot`、`--about-screenshot`、`--export-screenshot`、`--shape-menu-screenshot`、`--style-menu-screenshot`、`--brush-style-menu-screenshot`、`--brush-width-menu-screenshot`、`--fill-style-menu-screenshot` | 截取对应界面保存为图片 |

`--self-test` 的报告路径决定工作目录（`<报告所在目录>/storyboard-selftest-work`），详见第 6 节与第 10 节。

## 8. 版本演进

只记功能变迁，不写实现过程；当前实现以第 5 节为准。

| 版本 | 日期 | 功能变迁 |
| --- | --- | --- |
| 0.1.0–0.1.9 | 2026-11-09 ～ 11-26 | 画布与图形基础、属性描述符体系、`F11` 全屏与悬浮工具栏、分组刚体化、设计模式重构 |
| 0.2.0–0.2.3 | 11-26 ～ 11-27 | Excalidraw 往返、图元 uid 与箭头绑定、曲线特征点吸附 |
| 0.3.0–0.3.3 | 11-27 ～ 11-28 | 多画布标签、批量打开、自动备份、跨实例粘贴、日志体系 |
| 0.4.5–0.4.11 | 11-29 ～ 12-04 | 文字排版、锁定与链接、无头导出、自检隔离、命名与格式门禁 |
| 0.5.0 | 12-06 | 函数生成图元、图元来源备注、闭合口径统一 6px、线条分割后选当刀、恢复目录收敛为单一可配置目录 |
| 0.5.1 | 12-08 | 撤除空心箭头与立方体两种图元；菜单与快捷键收敛；`Ctrl+T` 全局插入文字 |
| 0.5.2 | 12-08 | 同一文件不再因路径大小写开出第二个标签 |
| 0.5.3 | 12-08 | 文档版：README 精简到每条三句内，截图重拍 |
| 0.5.4 | 12-08 | 文档版：知识库按功能合并去重，并按 `src/` 实测校正数字 |

- **核对方式**：结构与数字以本机 `src/` 实测为准；改代码后先改第 5 节，确需记变迁时在第 8 节补一行，README 的功能摘要与本文同源。

## 9. 工具链与开发约定

| 项 | 约定 |
| --- | --- |
| 代码规模 | 新 `.cpp` 按 cloc ≤500 行；QWidget 子类 ≤800 行；超限按职责拆分 |
| 格式化 | 根目录 `.clang-format`（4 空格、120 列、函数大括号换行、枚举值一行一个），clang-format 18.1.8，提交前跑 `scripts/check-format.sh` |
| 命名 | 华为风格：类型 / 函数大驼峰、成员 `m_aaaBbb`、静态 `s_`（白名单）、全局 `g_aaaBbb`、局部与参数小驼峰、枚举值与常量全大写；Qt 虚函数覆盖豁免；`scripts/naming-check.sh` 随 pre-commit 跑（缺 clang-tidy 时跳过；非 .cpp 提交需 `SKIP_NAMING_CHECK=1`） |
| 文件名 | `<领域><职责>`，禁用 Helpers / Utils / Common；`scripts/check-file-names.py` 体检 |
| 快捷键 | 一个动作一个主键，标准键可作副键；新动作按「文件 → 视图 → 编辑 → 插入 → 帮助」插入 |
| 翻译 | `storyboard_zh.ts` 手工维护（uiText 用独立 StoryBoard 上下文），禁跑 lupdate；`check-translations.py` 只读对账；打 tag 前跑 `check-translation-coverage.py` 反推缺口补齐 |
| 文档 | README 只放功能摘要、依赖构建自检打包、常用用法与本文入口，不写版本号；本文随仓库入库、固定文件名，只写当前实现，规则只在第 5 节，历史只在第 8 节记功能变迁；方案 / 需求 / 变更留档不入库；一次性文档文件名带日期时间后缀（精确到分钟），文内注明修改时间；**文档改动不单独提交，随功能提交或 tag 一起提交**，改代码时同步改对应小节 |
| Git | 分功能提交；本地未经明确指示不 push；win_sign 分支忽略；平台相关（沙箱 / 豆包）脚本与注释禁止入库 |
| 打 tag / 打包 | 打 tag 前按最新功能刷新文档、补译文缺口；用户未明确要求不打 tag、不打包；版本号只在用户明确要求时 +1；便携包内须含 README.md（`scripts/package-portable.sh`） |
| 打包 | Windows 用 windeployqt + qoffscreen；便携自检基线随版本核对 |
| 本机工具链 | Qt `D:\Qt\6.12.0\mingw_64`、GCC `D:\Qt\Tools\mingw1510_64`、CMake `D:\Qt\Tools\CMake_64\bin`、Git `D:\Program Files\Git\cmd\git.exe`；构建目录为 MinGW Makefiles，命令行需自行前置这些目录（PATH 不含 System32）；clang-format 18.1.8 可用 `python -m pip install clang-format==18.1.8` 取得 |

## 10. 环境性限制与待验证

- **仓库树 ACL**：本机仓库目录（含 `build/`、`examples/`）带平台 ACL，应用进程删 / 移 / 恢复类用例必现 14 条失败（首条「工作目录允许删文件」），与代码无关；把整包拷到系统临时目录再跑即 0 failed。应用进程也无法在 `examples/` 里写文件，`--demo-canvas` 要先写到 `build/` 再拷回。
- **自检与进程**：自检用户目录指到工作目录，不写真实配置与恢复目录，勿用 `STORYBOARD_CONFIG` 隔离（会破坏配置类用例）；报告路径决定工作目录（`<报告所在目录>/storyboard-selftest-work`），指到包外陌生目录会走成导出模式、退出码 1 且不写报告；两个自检并发共用一个工作目录会把删除 / 移动类用例踩成假失败；Windows offscreen 偶发 `0xC0000005`，重跑即好。
- **增量构建**：构建被打断可能残留 0 字节 `.obj`，链接报 “member ... is not an object”，删掉该 `.obj` 重编即可。
- **未验证项**：GUI 运行期行为未在无头环境复验；macOS / Linux 的构建与打包分支已提供，未在对应主机实机验证。
