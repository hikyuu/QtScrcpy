#ifndef QTSCRCPY_FRAMECOPY_H
#define QTSCRCPY_FRAMECOPY_H

#include <QtGlobal>
#include <cstring>

namespace renderutil
{
// 把带行跨度(stride)的源平面按行拷贝为紧凑排列的 dst（行字节数 rowBytes = 平面宽度）
inline void copyPlaneRows(quint8 *dst, const quint8 *src, int rowBytes, int rows, quint32 stride)
{
    if (stride == static_cast<quint32>(rowBytes)) {
        memcpy(dst, src, static_cast<size_t>(rowBytes) * static_cast<size_t>(rows));
        return;
    }
    for (int row = 0; row < rows; ++row) {
        memcpy(dst + static_cast<size_t>(row) * rowBytes,
               src + static_cast<size_t>(row) * stride,
               static_cast<size_t>(rowBytes));
    }
}
}

#endif // QTSCRCPY_FRAMECOPY_H
