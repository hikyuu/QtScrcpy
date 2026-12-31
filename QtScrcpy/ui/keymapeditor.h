#ifndef KEYMAPEDITOR_H
#define KEYMAPEDITOR_H

#include <QJsonObject>
#include <QJsonValue>
#include <QPointF>
#include <QVector>
#include <QWidget>
#include <functional>
#include <memory>

#include "keymap.h"
#include "keymapdocument.h"
#include "keymapeditorhandles.h"
#include "keymapeditorhit.h"

class KeyMapEditorForm;
class QComboBox;
class QLabel;
class QListWidget;
class QPushButton;
class QTimer;

// 键位脚本图形化编辑器：覆盖在投屏窗口上的透明画布 + 右侧属性面板。
// 编辑只改 JSON DOM，保存前通过 KeyMap::parse 校验并原子写入文件。
// 画布锚点与拖拽预览逻辑见 keymapeditorhandles，属性表单构建见 keymapeditorform。
class KeyMapEditorOverlay : public QWidget
{
    Q_OBJECT
public:
    explicit KeyMapEditorOverlay(QWidget *parent, const QString &filePath, const QString &scriptText);
    ~KeyMapEditorOverlay() override;

    // 视频显示区在本控件坐标系中的矩形，所有归一化坐标按它换算
    void setVideoRect(const QRect &rect);
    // 工具栏再次点击或外部请求关闭（未保存时弹确认）
    void requestClose();
    bool isDirty() const;
    QString filePath() const { return m_filePath; }
    QString scriptText() const { return m_doc.toJson(); }

signals:
    void scriptSaved(const QString &filePath, const QString &scriptText);
    void closed();

protected:
    void paintEvent(QPaintEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;
    void showEvent(QShowEvent *event) override;
    void hideEvent(QHideEvent *event) override;
    void leaveEvent(QEvent *event) override;

private:
    void layoutPanel();
    void applyPanelMode(bool outside);
    void setPanelCollapsed(bool collapsed);
    void updatePanelTitle();
    void rebuildNodeList();
    void rebuildForm();
    void onNodeSelected(int nodeIndex);
    void selectNode(int nodeIndex);

    void pushUndo();
    void undo();
    void refreshAfterMutation(bool rebuildFormNeeded);

    void setHandlePos(int nodeIndex, const QString &field, int subIndex, const QPointF &pos, bool pushUndo);

    QJsonValue scalarValue(int nodeIndex, const QString &field) const;
    void setScalarValue(int nodeIndex, const QString &field, const QJsonValue &value);
    void updateNode(int nodeIndex, const std::function<void(QJsonObject &)> &fn);

    void onSave();
    void onClose();
    void updateStatus();
    void refreshParseNow();
    void scheduleParseRefresh();
    // 重叠感知命中：按优先级返回候选节点（同节点多锚点去重，保持优先级顺序）
    QVector<KeyMapEditorHandle> hitTestAnchors(const QPointF &widgetPos) const;
    void updateHoverState(const QPointF &widgetPos);
    void clearHoverState();
    // 找到当前选中节点在已解析 KeyMap 中的节点指针（用于仅 UI 层级置顶）
    const KeyMap::KeyMapNode *selectedTopNode() const;

    KeyMapDocument m_doc;
    QJsonObject m_savedRoot;
    QString m_filePath;

    QWidget *m_panel = nullptr;
    QWidget *m_body = nullptr;
    QLabel *m_titleLabel = nullptr;
    QPushButton *m_collapseBtn = nullptr;
    QListWidget *m_nodeList = nullptr;
    QComboBox *m_addType = nullptr;
    QPushButton *m_addBtn = nullptr;
    QPushButton *m_deleteBtn = nullptr;
    std::unique_ptr<KeyMapEditorForm> m_form;
    QLabel *m_statusLabel = nullptr;
    QPushButton *m_undoBtn = nullptr;
    QPushButton *m_saveBtn = nullptr;
    QPushButton *m_closeBtn = nullptr;

    QVector<QJsonObject> m_undoStack;
    QJsonObject m_parseRoot;
    KeyMap::ParseResult m_parseResult;
    KeyMap::ParseResult m_dragBaseResult;
    KeyMap::ParseResult m_dragNodeResult;
    bool m_dragPreviewPrepared = false;
    bool m_dragPreviewActive = false;
    QTimer *m_parseTimer = nullptr;
    bool m_parseDirty = false;

    QRect m_videoRect;
    int m_selected = -2; // -2 未选中, -1 全局设置, >=0 节点下标
    bool m_panelCollapsed = false;
    bool m_panelOutside = false;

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

#endif // KEYMAPEDITOR_H
