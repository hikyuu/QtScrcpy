#ifndef KEYMAPEDITORPANEL_H
#define KEYMAPEDITORPANEL_H

#include <QSize>
#include <QWidget>
#include <memory>

class KeyMapEditorForm;
class KeyMapEditorSession;
class QComboBox;
class QLabel;
class QListWidget;
class QPushButton;

// 编辑器属性面板：节点列表、添加/删除/撤销/保存/关闭按钮与属性表单。
// 自身不保存文档状态，只通过 Session 读写，保存/关闭仅发信号交由 Overlay 弹窗处理。
class KeyMapEditorPanel : public QWidget
{
    Q_OBJECT
public:
    explicit KeyMapEditorPanel(KeyMapEditorSession *session, QWidget *parent = nullptr);
    ~KeyMapEditorPanel() override;

    // 面板期望尺寸（宽会按主窗口宽度约束，高为 0 表示填满窗口高度）
    QSize preferredSize(int frameWidth) const;
    bool isCollapsed() const { return m_collapsed; }
    void setPanelCollapsed(bool collapsed);
    void rebuildForm();

signals:
    void saveRequested();
    void closeRequested();
    void collapsedChanged();

private:
    void updatePanelTitle();
    void onNodeSelected(int nodeIndex);
    void rebuildNodeList();
    void updateStatus();
    void updateUndoButton();

    KeyMapEditorSession *m_session = nullptr;

    QWidget *m_body = nullptr;
    QLabel *m_titleLabel = nullptr;
    QPushButton *m_collapseBtn = nullptr;
    QLabel *m_countLabel = nullptr;
    QListWidget *m_nodeList = nullptr;
    QComboBox *m_addType = nullptr;
    QPushButton *m_addBtn = nullptr;
    QPushButton *m_deleteBtn = nullptr;
    QLabel *m_inspectorTitle = nullptr;
    std::unique_ptr<KeyMapEditorForm> m_form;
    QLabel *m_statusLabel = nullptr;
    QPushButton *m_undoBtn = nullptr;
    QPushButton *m_saveBtn = nullptr;
    QPushButton *m_closeBtn = nullptr;
    bool m_collapsed = false;
};

#endif // KEYMAPEDITORPANEL_H
