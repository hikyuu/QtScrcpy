#ifndef WINDOWGEOMETRY_H
#define WINDOWGEOMETRY_H

#include <QSize>

// VideoForm 窗口模式：
// - Normal：按屏幕可用区适配设备帧尺寸；
// - ShortSide1080：MOBA 模式，保持设备宽高比、窗口短边固定 1080。
enum class WindowMode
{
    Normal = 0,
    ShortSide1080,
};

// 窗口几何纯函数（QtCore-only，不依赖 QWidget）：输入设备帧尺寸、窗口模式与屏幕可用区，
// 输出视频显示区尺寸（不含皮肤边框，边框由 VideoForm 追加）。
namespace WindowGeometry
{
const int kShortSide1080p = 1080;

// 返回显示区尺寸；设备帧尺寸无效，或 Normal 模式下屏幕可用区无效时返回空 QSize。
QSize displaySize(const QSize &frameSize, WindowMode mode, const QSize &availableScreenSize);
}

#endif // WINDOWGEOMETRY_H
