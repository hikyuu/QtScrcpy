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
    // editorDetails：编辑态附加参数文字与触摸抖动范围；运行时遮罩用默认值保持简洁
    struct RenderOptions
    {
        bool editorDetails = false;
    };

    static void paint(QPainter &painter, const QSize &size, const KeyMap &keyMap,
                      const RenderOptions &options = RenderOptions());
    // 编辑器用：仅改变 UI 绘制层级，把 topNode 抽到最后绘制（不改变脚本节点顺序）
    static void paintWithTopNode(QPainter &painter, const QSize &size, const KeyMap &keyMap,
                                 const KeyMap::KeyMapNode *topNode,
                                 const RenderOptions &options = RenderOptions());

    // 转盘触摸点绘制圆半径（也用于编辑器命中判定，保证画面与可点击范围一致）
    static double rotaryTableRadiusPx(double normalizedRadius, const QSize &size);

    static QString mouseButtonText(int button);
    static QString keyNodeText(const KeyMap::KeyNode &node);
    static QPointF normalizedToWidget(const QPointF &pos, const QSize &size);
};

#endif // KEYMAPRENDERER_H
