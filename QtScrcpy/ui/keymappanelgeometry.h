#ifndef KEYMAPPANELGEOMETRY_H
#define KEYMAPPANELGEOMETRY_H

#include <QPointF>
#include <QRect>
#include <QSize>
#include <QVector>

// 编辑器面板定位的纯几何计算（全部为屏幕全局坐标，便于单测）
struct KeyMapPanelGeometryInput
{
    QRect frameGlobal;     // 主窗口外框（全局）
    QRect videoGlobal;     // 视频显示区（全局）
    QRect screenAvailable; // 主窗口所在屏幕的可用区域（全局）
    QSize panelSize;       // 面板期望尺寸（宽, 高；高为 0 表示填满窗口高度）
    QVector<QPointF> handlePositions; // 归一化到视频区内的键位点，用于遮挡评分
    int gap = 8;           // 面板与窗口的间距
    int margin = 8;        // 屏幕/窗口边缘留白
    bool allowOutside = true; // 全屏/最大化时为 false
};

struct KeyMapPanelGeometryResult
{
    QRect globalGeometry; // 屏幕全局坐标
    bool outside = false; // true=独立工具窗口停靠在主窗口外
    int side = 0;         // 0=右 1=左 2=下 3=上
};

KeyMapPanelGeometryResult computeKeyMapPanelGeometry(const KeyMapPanelGeometryInput &input);

#endif // KEYMAPPANELGEOMETRY_H
