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
    // 编辑器用：仅改变 UI 绘制层级，把 topNode 抽到最后绘制（不改变脚本节点顺序）
    static void paintWithTopNode(QPainter &painter, const QSize &size, const KeyMap &keyMap,
                                 const KeyMap::KeyMapNode *topNode);

    static QString mouseButtonText(int button);
    static QString keyNodeText(const KeyMap::KeyNode &node);
    static QPointF normalizedToWidget(const QPointF &pos, const QSize &size);
};

#endif // KEYMAPRENDERER_H
