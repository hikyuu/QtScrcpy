#include "keymapeditorhit.h"

#include <QLineF>

#include <algorithm>

QVector<KeyMapHitCandidate> keyMapHitCandidates(const QPointF &widgetPos, const QRect &videoRect,
                                                const QVector<KeyMapHitAnchor> &anchors,
                                                int selectedNodeIndex)
{
    QVector<KeyMapHitCandidate> candidates;
    if (videoRect.width() <= 0 || videoRect.height() <= 0) {
        return candidates;
    }

    for (int i = 0; i < anchors.size(); ++i) {
        const KeyMapHitAnchor &anchor = anchors.at(i);
        if (anchor.radiusPx <= 0.0) {
            continue;
        }
        const QPointF center(videoRect.left() + anchor.pos.x() * videoRect.width(),
                             videoRect.top() + anchor.pos.y() * videoRect.height());
        const double distance = QLineF(widgetPos, center).length();
        if (distance > anchor.radiusPx + 0.0001) {
            continue;
        }
        KeyMapHitCandidate candidate;
        candidate.anchorIndex = i;
        candidate.nodeIndex = anchor.nodeIndex;
        candidate.subIndex = anchor.subIndex;
        candidate.field = anchor.field;
        candidate.distancePx = distance;
        candidate.relativeDistance = distance / anchor.radiusPx;
        candidate.radiusPx = anchor.radiusPx;
        candidates.append(candidate);
    }

    std::sort(candidates.begin(), candidates.end(),
              [&anchors, selectedNodeIndex](const KeyMapHitCandidate &a, const KeyMapHitCandidate &b) {
                  const KeyMapHitAnchor &ha = anchors.at(a.anchorIndex);
                  const KeyMapHitAnchor &hb = anchors.at(b.anchorIndex);
                  const bool selectedA = selectedNodeIndex != -2 && ha.nodeIndex == selectedNodeIndex;
                  const bool selectedB = selectedNodeIndex != -2 && hb.nodeIndex == selectedNodeIndex;
                  if (selectedA != selectedB) {
                      return selectedA;
                  }
                  if (ha.radiusPx != hb.radiusPx) {
                      return ha.radiusPx < hb.radiusPx;
                  }
                  if (a.relativeDistance != b.relativeDistance) {
                      return a.relativeDistance < b.relativeDistance;
                  }
                  if (ha.order != hb.order) {
                      return ha.order > hb.order;
                  }
                  return a.anchorIndex > b.anchorIndex;
              });
    return candidates;
}

int keyMapNextCandidateAnchorIndex(const QVector<KeyMapHitCandidate> &candidates, int currentAnchorIndex)
{
    if (candidates.isEmpty()) {
        return -1;
    }
    for (int i = 0; i < candidates.size(); ++i) {
        if (candidates.at(i).anchorIndex == currentAnchorIndex) {
            return candidates.at((i + 1) % candidates.size()).anchorIndex;
        }
    }
    return candidates.first().anchorIndex;
}
