#ifndef KEYMAPEDITORSESSION_H
#define KEYMAPEDITORSESSION_H

#include <QJsonObject>
#include <QJsonValue>
#include <QObject>
#include <QPointF>
#include <QString>
#include <QVector>
#include <functional>

#include "keymap.h"
#include "keymapdocument.h"

class QTimer;

// 编辑器共享会话：持有 JSON 文档、选中索引、撤销栈与校验结果，
// 所有编辑入口都走这里，并通过信号通知面板与画布刷新。
class KeyMapEditorSession : public QObject
{
    Q_OBJECT
public:
    explicit KeyMapEditorSession(const QString &filePath, const QString &scriptText, QObject *parent = nullptr);

    QString filePath() const { return m_filePath; }
    QString scriptText() const { return m_doc.toJson(); }
    bool isDirty() const;

    const KeyMapDocument &doc() const { return m_doc; }
    const KeyMap::ParseResult &parseResult() const { return m_parseResult; }
    int selectedIndex() const { return m_selected; }
    bool canUndo() const { return !m_undoStack.isEmpty(); }

    void selectNode(int nodeIndex);
    int addNode(const QString &type);
    void removeSelectedNode();
    void undo();

    QJsonValue scalarValue(int nodeIndex, const QString &field) const;
    void setScalarValue(int nodeIndex, const QString &field, const QJsonValue &value);
    void updateNode(int nodeIndex, const std::function<void(QJsonObject &)> &fn);
    void setHandlePos(int nodeIndex, const QString &field, int subIndex, const QPointF &pos, bool pushUndo,
                      bool deferParse = false);

    bool save(QString *error);
    void refreshParseNow();
    // 拖拽结束：重建表单并立即刷新校验结果
    void finishDrag();

signals:
    void selectionChanged(int nodeIndex);
    void structureChanged();
    void nodeChanged(bool rebuildForm);
    void parseChanged();

private:
    void pushUndo();
    void refreshAfterMutation(bool rebuildFormNeeded);
    void scheduleParseRefresh();

    KeyMapDocument m_doc;
    QJsonObject m_savedRoot;
    QString m_filePath;

    QVector<QJsonObject> m_undoStack;
    QJsonObject m_parseRoot;
    KeyMap::ParseResult m_parseResult;
    QTimer *m_parseTimer = nullptr;
    bool m_parseDirty = false;
    int m_selected = -2; // -2 未选中, -1 全局设置, >=0 节点下标
};

#endif // KEYMAPEDITORSESSION_H
