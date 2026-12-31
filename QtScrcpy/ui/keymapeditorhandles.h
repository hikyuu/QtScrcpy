#ifndef KEYMAPEDITORHANDLES_H
#define KEYMAPEDITORHANDLES_H

#include <QPointF>
#include <QSize>
#include <QString>
#include <QVector>

#include "keymap.h"

class KeyMapDocument;

// 编辑器画布上的可拖拽锚点
struct KeyMapEditorHandle
{
    int nodeIndex = -1; // -1 表示顶层 mouseMoveMap.startPos
    QString field;
    int subIndex = -1; // clickNodes 下标
    QPointF pos;
};

// 画布锚点与拖拽预览的纯逻辑：不触碰控件，便于编辑器复用与单测
namespace KeyMapEditorHandles {

QVector<KeyMapEditorHandle> collect(const KeyMapDocument &doc, int nodeIndex);
QVector<KeyMapEditorHandle> collectAll(const KeyMapDocument &doc);

// 锚点的可点击/可拖拽半径（像素）：与渲染层的大圆/方向盘的尺寸口径一致
double radiusPx(const KeyMapDocument &doc, const KeyMapEditorHandle &handle, const QSize &videoSize);

bool position(const KeyMapDocument &doc, int nodeIndex, const QString &field, int subIndex, QPointF *pos);
void setPosition(KeyMapDocument &doc, int nodeIndex, const QString &field, int subIndex, const QPointF &pos);

// 拖拽期间避免整份脚本反复 parse/写日志：base 不含选中节点，选中节点单独一份并原地更新位置
bool beginDragPreview(const KeyMapDocument &doc, int nodeIndex, KeyMap::ParseResult *baseResult,
                      KeyMap::ParseResult *nodeResult);
void updateDragPreview(const KeyMapDocument &doc, int nodeIndex, const QString &field, int subIndex,
                       KeyMap::ParseResult &nodeResult);

} // namespace KeyMapEditorHandles

#endif // KEYMAPEDITORHANDLES_H
