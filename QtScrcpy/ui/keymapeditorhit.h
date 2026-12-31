#ifndef KEYMAPEDITORHIT_H
#define KEYMAPEDITORHIT_H

#include <QPointF>
#include <QRect>
#include <QString>
#include <QVector>

// 画布上单个可交互锚点（归一化坐标 + 已经换算好的命中半径）
struct KeyMapHitAnchor
{
    int nodeIndex = -2;
    QString field;
    int subIndex = -1;
    QPointF pos;
    double radiusPx = 14.0;
    int order = 0; // 收集顺序，越大表示越靠后（叠在上层）
};

struct KeyMapHitCandidate
{
    int anchorIndex = -1; // 对应输入 anchors 的下标
    int nodeIndex = -2;
    int subIndex = -1;
    QString field;
    double distancePx = 0.0;
    double relativeDistance = 0.0;
    double radiusPx = 0.0;
};

// 命中测试：返回所有包含该点的锚点，按优先级排序
// 选中节点优先 > 命中半径更小（更具体）> 相对距离更近 > 靠后采集（上层）
QVector<KeyMapHitCandidate> keyMapHitCandidates(const QPointF &widgetPos, const QRect &videoRect,
                                                const QVector<KeyMapHitAnchor> &anchors,
                                                int selectedNodeIndex);

// 重叠切换：在候选列表中找当前锚点的下一个（循环）；找不到则返回首候选
int keyMapNextCandidateAnchorIndex(const QVector<KeyMapHitCandidate> &candidates, int currentAnchorIndex);

#endif // KEYMAPEDITORHIT_H
