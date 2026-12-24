#include "windowgeometry.h"

#include <QtGlobal>
#include <QtMath>

QSize WindowGeometry::displaySize(const QSize &frameSize, WindowMode mode, const QSize &availableScreenSize)
{
    if (frameSize.width() <= 0 || frameSize.height() <= 0) {
        return QSize();
    }

    // 与原 VideoForm 实现一致：按宽高比 < 1.0f 判定竖屏
    const float ratio = 1.0f * frameSize.width() / frameSize.height();
    const bool vertical = ratio < 1.0f;

    QSize showSize;
    if (mode == WindowMode::ShortSide1080) {
        // 保持设备宽高比，短边固定 1080
        if (vertical) {
            showSize.setWidth(kShortSide1080p);
            showSize.setHeight(qRound(kShortSide1080p / ratio));
        } else {
            showSize.setHeight(kShortSide1080p);
            showSize.setWidth(qRound(kShortSide1080p * ratio));
        }
        return showSize;
    }

    if (availableScreenSize.width() <= 0 || availableScreenSize.height() <= 0) {
        return QSize();
    }
    showSize = frameSize;
    if (vertical) {
        showSize.setHeight(qMin(frameSize.height(), availableScreenSize.height() - 200));
        showSize.setWidth(static_cast<int>(showSize.height() * ratio));
    } else {
        showSize.setWidth(qMin(frameSize.width(), availableScreenSize.width() / 2));
        showSize.setHeight(static_cast<int>(showSize.width() / ratio));
    }
    return showSize;
}
