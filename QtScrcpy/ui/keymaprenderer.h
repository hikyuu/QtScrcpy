#ifndef KEYMAPRENDERER_H
#define KEYMAPRENDERER_H

#include <QPainter>
#include <QSize>
#include <QString>

#include "keymap.h"

// 键位布局绘制：只读遮罩 MaskWidget 与编辑器叠加层共用同一套绘制逻辑。
class KeyMapRenderer
{
public:
    static void paint(QPainter &painter, const QSize &size, const KeyMap &keyMap);

    static QString mouseButtonText(int button);
    static QString keyNodeText(const KeyMap::KeyNode &node);
    static QPointF normalizedToWidget(const QPointF &pos, const QSize &size);
};

#endif // KEYMAPRENDERER_H
