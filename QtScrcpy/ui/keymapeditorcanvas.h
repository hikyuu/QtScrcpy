#ifndef KEYMAPEDITORCANVAS_H
#define KEYMAPEDITORCANVAS_H

#include <QPointF>
#include <QString>
#include <QVector>
#include <QWidget>

#include "keymap.h"
#include "keymapeditorhandles.h"

class KeyMapEditorSession;

// 编辑器画布：绘制键位与选中/悬停/拖拽预览，处理命中、重叠循环与拖拽。
// 只通过 Session 读写文档与选中状态，不直接触碰面板控件。
class KeyMapEditorCanvas : public QWidget
{
    Q_OBJECT
public:
    explicit KeyMapEditorCanvas(KeyMapEditorSession *session, QWidget *parent = nullptr);

    void setVideoRect(const QRect &rect);

signals:
    void closeRequested();

protected:
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    void leaveEvent(QEvent *event) override;

private:
    // 重叠感知命中：按优先级返回候选节点（同节点多锚点去重，保持优先级顺序）
    QVector<KeyMapEditorHandle> hitTestAnchors(const QPointF &widgetPos) const;
    void updateHoverState(const QPointF &widgetPos);
    void clearHoverState();
    // 找到当前选中节点在已解析 KeyMap 中的节点指针（用于仅 UI 层级置顶）
    const KeyMap::KeyMapNode *selectedTopNode() const;

    KeyMapEditorSession *m_session = nullptr;
    QRect m_videoRect;

    KeyMap::ParseResult m_dragBaseResult;
    KeyMap::ParseResult m_dragNodeResult;
    bool m_dragPreviewPrepared = false;
    bool m_dragPreviewActive = false;

    // 画布拖拽/点击状态
    bool m_pressed = false;
    QPointF m_pressWidgetPos;
    QVector<KeyMapEditorHandle> m_cycleHandles;
    int m_cycleIndex = -1;
    bool m_cycleAdvanceOnRelease = false;
    QPointF m_lastClickPos;
    bool m_hasLastClick = false;
    bool m_hasHover = false;
    KeyMapEditorHandle m_hoverHandle;
    int m_hoverCount = 0; // 当前候选数（命中锚点数）

    bool m_dragging = false;
    bool m_dragUndoPushed = false;
    int m_dragNode = -1;
    int m_dragSubIndex = -1;
    QString m_dragField;
    QPointF m_dragOffset;
};

#endif // KEYMAPEDITORCANVAS_H
