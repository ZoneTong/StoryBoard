#pragma once

#include <QString>

class CanvasScene;

// 需求 12 方案 2 / 需求 26：以一条线为刀线分割图元。
// 参与者是「最后选中的那条线」当刀，其余选中的填充图元与线条都是被切对象：
// 填充图元按刀线条带切成多个多边形；线条按刀线中心线的交点截断成多条描线，
// 断口处不再各带箭头。刀本身不被消耗；先选为底、后选当刀由选中顺序决定。
// 每块碎片样式沿用被切图元；整个过程只占一条撤销记录；
// 刀线没有切到任何图元时提示且不入栈。
namespace LineSplitOps {

// 选中集里必须有填充图元与恰好一条线类切刀。
bool Supports(CanvasScene* scene);
// 返回 true 表示至少切出了一块碎片。remark 非空时写进碎片图元的备注。
bool Apply(CanvasScene* scene, const QString& commandText, const QString& remark = QString());

} // namespace LineSplitOps
