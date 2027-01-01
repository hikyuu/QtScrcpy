#ifndef KEYMAPOVERLAYCOLORS_H
#define KEYMAPOVERLAYCOLORS_H

#include <QColor>

// 键位遮罩 / 图形化编辑器的统一配色（"Studio" 叠加层）。
// 遮罩绘制在任意投屏画面之上，因此采用深墨底板 + 暖纸色文字，
// 以青瓷（普通按键）、黄铜（主目标 / 选中）、钢蓝（虚拟摇杆 / 视角）、
// 雾紫（转盘）、珊瑚（取消）区分语义，避免高饱和霓虹色。
namespace KeyMapOverlayColors
{
inline QColor ink(int alpha = 150) { return QColor(10, 17, 21, alpha); }
inline QColor text(int alpha = 240) { return QColor(244, 237, 223, alpha); }
inline QColor celadon(int alpha = 255) { return QColor(123, 211, 181, alpha); }
inline QColor brass(int alpha = 255) { return QColor(234, 180, 92, alpha); }
inline QColor steel(int alpha = 255) { return QColor(143, 188, 218, alpha); }
inline QColor iris(int alpha = 255) { return QColor(179, 162, 216, alpha); }
inline QColor coral(int alpha = 255) { return QColor(224, 121, 106, alpha); }
inline QColor coralText(int alpha = 240) { return QColor(247, 190, 181, alpha); }
inline QColor irisText(int alpha = 235) { return QColor(214, 205, 235, alpha); }
inline QColor selection(int alpha = 255) { return QColor(255, 209, 134, alpha); }
inline QColor hover(int alpha = 255) { return QColor(176, 220, 240, alpha); }
}

#endif // KEYMAPOVERLAYCOLORS_H
