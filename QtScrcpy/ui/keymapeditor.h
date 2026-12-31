#ifndef KEYMAPEDITOR_H
#define KEYMAPEDITOR_H

#include <QJsonObject>
#include <QJsonValue>
#include <QPointF>
#include <QVector>
#include <QWidget>
#include <functional>

#include "keymap.h"
#include "keymapdocument.h"

class QComboBox;
class QFormLayout;
class QKeyEvent;
class QLabel;
class QLineEdit;
class QListWidget;
class QPushButton;
class QScrollArea;
class QTimer;
class QVBoxLayout;

// 键位脚本图形化编辑器：覆盖在投屏窗口上的透明画布 + 右侧属性面板。
// 编辑只改 JSON DOM，保存前通过 KeyMap::parse 校验并原子写入文件。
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

private:
    struct Handle
    {
        int nodeIndex = -1; // -1 表示顶层 mouseMoveMap.startPos
        QString field;
        int subIndex = -1; // clickNodes 下标
        QPointF pos;
    };

    void layoutPanel();
    void applyPanelMode(bool outside);
    void setPanelCollapsed(bool collapsed);
    void updatePanelTitle();
    void rebuildNodeList();
    void rebuildForm();
    void clearForm();
    void onNodeSelected(int nodeIndex);
    void selectNode(int nodeIndex);

    void pushUndo();
    void undo();
    void refreshAfterMutation(bool rebuildFormNeeded);

    QVector<Handle> collectHandles(int nodeIndex) const;
    QVector<Handle> collectAllHandles() const;
    // 锚点的可点击/可拖拽半径（像素）：与渲染层的大圆/方向盘的尺寸口径一致
    double handleRadiusPx(const Handle &handle, const QSize &videoSize) const;
    bool handlePos(int nodeIndex, const QString &field, int subIndex, QPointF *pos) const;
    void setHandlePos(int nodeIndex, const QString &field, int subIndex, const QPointF &pos, bool pushUndo);

    QJsonValue scalarValue(int nodeIndex, const QString &field) const;
    void setScalarValue(int nodeIndex, const QString &field, const QJsonValue &value);
    void updateNode(int nodeIndex, const std::function<void(QJsonObject &)> &fn);

    // 属性面板行构造
    QLineEdit *addTextRow(const QString &label, int nodeIndex, const QString &field);
    void addKeyRow(const QString &label, int nodeIndex, const QString &field, bool optional,
                   const QString &fallback = QString());
    void addPointRow(const QString &label, int nodeIndex, const QString &field, int subIndex = -1);
    void addDoubleRow(const QString &label, int nodeIndex, const QString &field, double defaultValue,
                      int decimals = 3);
    void addIntRow(const QString &label, int nodeIndex, const QString &field, int defaultValue);
    void addBoolRow(const QString &label, int nodeIndex, const QString &field, bool defaultValue = false);
    void addComboRow(const QString &label, int nodeIndex, const QString &field, const QStringList &values,
                     const QString &defaultValue);
    void addGlobalForm();
    void addNodeForm(int nodeIndex);

    void onSave();
    void onClose();
    void updateStatus();
    void refreshParseNow();
    void scheduleParseRefresh();
    // 拖拽期间避免整份脚本反复 parse/写日志：base 不含选中节点，选中节点单独一份并原地更新位置
    bool beginDragPreview(int nodeIndex);
    void updateDragPreview(int nodeIndex, const QString &field, int subIndex);

    static QString displayKeyName(const QString &name);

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
    QScrollArea *m_scroll = nullptr;
    QWidget *m_formWidget = nullptr;
    QFormLayout *m_formLayout = nullptr;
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

    // 画布拖拽状态
    bool m_dragging = false;
    bool m_dragUndoPushed = false;
    int m_dragNode = -1;
    int m_dragSubIndex = -1;
    QString m_dragField;
    QPointF m_dragOffset;
};

#endif // KEYMAPEDITOR_H
