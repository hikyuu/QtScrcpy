#include "keymappanelgeometry.h"

#include <QtGlobal>

namespace {

const int kMinPanelWidth = 160;

int coveredHandleCount(const QRect &rect, const QRect &video, const QVector<QPointF> &points)
{
    if (!rect.intersects(video)) {
        return 0;
    }
    int count = 0;
    for (int i = 0; i < points.size(); ++i) {
        const QPointF globalPoint(video.left() + points.at(i).x() * video.width(),
                                  video.top() + points.at(i).y() * video.height());
        if (rect.contains(globalPoint.toPoint())) {
            ++count;
        }
    }
    return count;
}

qint64 scoreCandidate(const QRect &rect, const QRect &video, const QVector<QPointF> &points, int side)
{
    // 优先不遮挡键位，其次减少对视频画面的遮挡面积；
    // 顶/底候选仅作为左右两侧都会遮挡键位时的备选
    const qint64 handles = coveredHandleCount(rect, video, points);
    const QRect overlap = rect.intersected(video);
    const qint64 area = overlap.isValid() ? qint64(overlap.width()) * overlap.height() : 0;
    const qint64 sidePenalty = (side >= 2) ? 200000000LL : 0;
    return handles * 1000000000LL + area + sidePenalty;
}

} // namespace

KeyMapPanelGeometryResult computeKeyMapPanelGeometry(const KeyMapPanelGeometryInput &input)
{
    KeyMapPanelGeometryResult result;
    const QRect screen = input.screenAvailable.isValid() ? input.screenAvailable : input.frameGlobal;
    const int gap = qMax(0, input.gap);
    const int margin = qMax(0, input.margin);
    const int panelWidth = qMax(kMinPanelWidth, input.panelSize.width());
    const int desiredHeight = input.panelSize.height();

    // 1. 优先停靠在主窗口外（右 → 左 → 下 → 上），要求完整落在屏幕可用区内且不压住主窗口
    if (input.allowOutside) {
        const QRect safeScreen = screen.adjusted(margin, margin, -margin, -margin);
        if (safeScreen.isValid()) {
            const int height = qBound(48, desiredHeight > 0 ? qMin(desiredHeight, input.frameGlobal.height())
                                                             : input.frameGlobal.height(),
                                      qMax(48, safeScreen.height()));
            const QRect candidates[4] = {
                QRect(input.frameGlobal.right() + 1 + gap, input.frameGlobal.top(), panelWidth, height),
                QRect(input.frameGlobal.left() - gap - panelWidth, input.frameGlobal.top(), panelWidth, height),
                QRect(input.frameGlobal.left(), input.frameGlobal.bottom() + 1 + gap, panelWidth, height),
                QRect(input.frameGlobal.left(), input.frameGlobal.top() - gap - height, panelWidth, height),
            };
            for (int i = 0; i < 4; ++i) {
                QRect candidate = candidates[i];
                if (candidate.width() > safeScreen.width() || candidate.height() > safeScreen.height()) {
                    continue;
                }
                const int maxX = safeScreen.right() - candidate.width() + 1;
                const int maxY = safeScreen.bottom() - candidate.height() + 1;
                candidate.moveLeft(qBound(safeScreen.left(), candidate.left(), maxX));
                candidate.moveTop(qBound(safeScreen.top(), candidate.top(), maxY));
                if (!safeScreen.contains(candidate) || candidate.intersects(input.frameGlobal)) {
                    continue;
                }
                result.globalGeometry = candidate;
                result.outside = true;
                result.side = i;
                return result;
            }
        }
    }

    // 2. 回退为画布内停靠：在四侧候选中按遮挡键位数 + 遮挡面积打分
    const QRect frame = input.frameGlobal;
    const int maxWidth = qMax(80, frame.width() - 2 * margin);
    const int maxHeight = qMax(48, frame.height() - 2 * margin);
    const int width = qMin(panelWidth, maxWidth);
    const int verticalHeight = qBound(48, desiredHeight > 0 ? desiredHeight : maxHeight, maxHeight);
    const int horizontalHeight = qBound(48, verticalHeight, qMax(48, frame.height() / 2));

    QRect candidates[4] = {
        QRect(frame.right() - margin - width + 1, frame.top() + margin, width, verticalHeight),
        QRect(frame.left() + margin, frame.top() + margin, width, verticalHeight),
        QRect(frame.left() + margin, frame.bottom() - margin - horizontalHeight + 1, maxWidth, horizontalHeight),
        QRect(frame.left() + margin, frame.top() + margin, maxWidth, horizontalHeight),
    };

    qint64 bestScore = -1;
    int bestIndex = 0;
    for (int i = 0; i < 4; ++i) {
        QRect candidate = candidates[i];
        const int maxX = frame.right() - candidate.width() + 1;
        const int maxY = frame.bottom() - candidate.height() + 1;
        candidate.moveLeft(qBound(frame.left(), candidate.left(), qMax(frame.left(), maxX)));
        candidate.moveTop(qBound(frame.top(), candidate.top(), qMax(frame.top(), maxY)));
        const qint64 score = scoreCandidate(candidate, input.videoGlobal, input.handlePositions, i);
        if (bestScore < 0 || score < bestScore) {
            bestScore = score;
            bestIndex = i;
            result.globalGeometry = candidate;
        }
    }
    result.outside = false;
    result.side = bestIndex;
    return result;
}
