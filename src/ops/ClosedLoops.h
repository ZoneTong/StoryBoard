#pragma once

#include <QList>
#include <QPointF>
#include <QPolygonF>
#include <QVector>

// 一条折线圈（闭合或开口）按自交点拆成若干互不自交的圈。
// 画笔的收笔转换与函数生成的闭合链共用这一份实现，只在口径参数上分叉：
// 画笔笔画是开口的、要给逐对求交留预算；函数链首尾已经重合，按闭合圈处理。
namespace ClosedLoops {

struct Options {
    // 端点相接不算自交：环首尾本来就重合，段与段之间也常共点。
    qreal touchEps = 0.5;
    // 逐对求交预算：超长笔画到这里就放弃自交判定，宁可少切一刀，也不能收笔时顿住。
    // 消耗不完的笔迹不会截断结果，只是不再继续找交点。
    int maxPairChecks = 400000;
    // 递归层数上限，防止病态输入把切环变成无底洞。
    int maxDepth = 12;
    // 最多拆出的圈数；到上限后剩余的圈原样收下。
    int maxLoops = 32;
    // 圈是否已闭合（首点与末点同一点不算一条边）。
    bool closedRing = true;
    // 交点落在起笔点上时不算自交：画笔那是收笔回到起点，交给首尾靠拢口径。
    bool skipStartHit = false;
};

struct Result {
    QList<QPolygonF> loops;
    // 是否真的找到过自交；false 表示这条线本来就是一个圈。
    bool crossed = false;
    // 预算或层数用完，切割提前收手。
    bool truncated = false;
    int pairChecks = 0;
};

// ring 至少 3 点；返回的每个圈都不自交，但未闭合（末点不重复首点）。
Result Split(const QPolygonF& ring, const Options& options);

// 只取「面积最大的那个交点环」：画笔收笔转多边形用这条，环外轨迹一律丢掉。
// 与 Split 共用同一套求交与口径，差别只在取舍：Split 全留，这里挑一圈。
bool LargestLoop(const QPolygonF& ring, const Options& options, QPolygonF* loop, qreal* area);

} // namespace ClosedLoops
