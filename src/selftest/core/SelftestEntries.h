#pragma once

namespace selftest {

class Context;

// 各功能段测试入口；调用顺序与历史自检中的断言顺序一致，段内依赖前序段构建的场景状态。
void RunSceneCanvasIoTests(Context& ctx);
void RunLayerModelTests(Context& ctx);
void RunStackingPriorityTests(Context& ctx);
void RunLayerVisibilityLockTests(Context& ctx);
void RunTextItemTests(Context& ctx);
void RunTextLayoutTests(Context& ctx);
void RunItemLockLinkTests(Context& ctx);
void RunItemRemarkTests(Context& ctx);
void RunItemRemarkSourceTests(Context& ctx);
void RunHeadlessExportTests(Context& ctx);
void RunShapeItemTests(Context& ctx);
void RunBindingBehaviorTests(Context& ctx);
void RunAngleAxisTests(Context& ctx);
void RunLayerPanelTests(Context& ctx);
void RunPaintOrderTests(Context& ctx);
void RunViewInteractionTests(Context& ctx);
void RunPropertyKeyTests(Context& ctx);
void RunDuplicateItemTests(Context& ctx);
void RunGroupTests(Context& ctx);
void RunGroupingModelTests(Context& ctx);
void RunRubberBandTests(Context& ctx);
void RunLockedLayerTests(Context& ctx);
void RunMainWindowFlowTests(Context& ctx);
void RunDocumentModeTests(Context& ctx);
void RunFullScreenTests(Context& ctx);
void RunMultiCanvasTests(Context& ctx);
void RunCanvasDuplicateTests(Context& ctx);
void RunTranslationAuditTests(Context& ctx);
void RunMainWindowShapeMenuTests(Context& ctx);
void RunFunctionPlotWindowTests(Context& ctx);
void RunFillStyleBasicTests(Context& ctx);
void RunFillStylePatternTests(Context& ctx);
void RunCanvasOcclusionBoundaryTests(Context& ctx);
void RunLayerExportPanelTests(Context& ctx);
void RunBatchExportTests(Context& ctx);
void RunPageStyleTests(Context& ctx);
void RunLineArtConverterTests(Context& ctx);
void RunAlignmentTests(Context& ctx);
void RunBulkAttachTests(Context& ctx);
void RunOrphanReleaseTests(Context& ctx);
void RunSelectionOrderTests(Context& ctx);
void RunAnimationTests(Context& ctx);
void RunTextEditShortcutTests(Context& ctx);
void RunTextEditFollowTests(Context& ctx);
void RunExtentFastPathTests(Context& ctx);
void RunAlignmentMenuTests(Context& ctx);
void RunGroupBoolOpsTests(Context& ctx);
void RunBoolOpsSemanticTests(Context& ctx);
void RunCustomShapeDockTests(Context& ctx);
void RunShapesFolderTests(Context& ctx);
void RunDockPanelItemStyleTests(Context& ctx);
void RunDockPanelPropertyTests(Context& ctx);
void RunToolStylePersistenceTests(Context& ctx);
void RunClipboardShortcutTests(Context& ctx);
void RunExcalidrawFormatTests(Context& ctx);
void RunLineSplitTests(Context& ctx);
void RunLineArtBackgroundTests(Context& ctx);
void RunRecentCanvasTests(Context& ctx);
void RunCanvasRenameTests(Context& ctx);
void RunExportMenuTests(Context& ctx);
void RunCanvasDirectoryTests(Context& ctx);
void RunShapesClusterTests(Context& ctx);
void RunImageFillTests(Context& ctx);
// 闭合笔画的面积转换、多边形顶点编辑与空正文文字图元不变量。
void RunClosedStrokeTests(Context& ctx);
// 多边形 JSON 存读与设计/显示尺寸的对齐。
void RunPolygonJsonTests(Context& ctx);
// 双击建文字后 Esc、插入失败不切模式、刀线切口宽度这三条按真实操作顺序验证。
void RunInteractionRegressionTests(Context& ctx);
void RunLayerPanelCurrentRowTests(Context& ctx);
void RunAutoSaveRecoveryTests(Context& ctx);
void RunFormulaPlotTests(Context& ctx);
void RunFormulaShapeTests(Context& ctx);
void RunFormulaRegionTests(Context& ctx);
void RunFormulaItemTests(Context& ctx);
void RunCropImageTests(Context& ctx);
void RunImageCompressionTests(Context& ctx);

} // namespace selftest
