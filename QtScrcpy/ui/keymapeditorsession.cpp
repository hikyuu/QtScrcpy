#include "keymapeditorsession.h"

#include <QTimer>

#include "keymapeditorhandles.h"

namespace {
const QString kMouseMovePrefix = QStringLiteral("mouseMoveMap.");
}

KeyMapEditorSession::KeyMapEditorSession(const QString &filePath, const QString &scriptText, QObject *parent)
    : QObject(parent)
    , m_filePath(filePath)
{
    setObjectName(QStringLiteral("KeyMapEditorSession"));
    QString error;
    if (!m_doc.loadJson(scriptText, &error)) {
        // 正常由调用方保证脚本可解析；兜底生成一份最小可编辑文档
        m_doc.loadJson(QStringLiteral("{\"switchKey\":\"Key_QuoteLeft\",\"keyMapNodes\":[]}"), nullptr);
    }
    m_savedRoot = m_doc.root();

    m_parseTimer = new QTimer(this);
    m_parseTimer->setSingleShot(true);
    m_parseTimer->setInterval(100);
    connect(m_parseTimer, &QTimer::timeout, this, [this]() { refreshParseNow(); });

    refreshParseNow();
}

bool KeyMapEditorSession::isDirty() const
{
    return m_doc.root() != m_savedRoot;
}

void KeyMapEditorSession::selectNode(int nodeIndex)
{
    if (nodeIndex < -1 || nodeIndex >= m_doc.nodeCount()) {
        nodeIndex = -2;
    }
    m_selected = nodeIndex;
    emit selectionChanged(m_selected);
}

int KeyMapEditorSession::addNode(const QString &type)
{
    pushUndo();
    const int index = m_doc.addNode(type);
    emit structureChanged();
    selectNode(index);
    refreshParseNow();
    return index;
}

void KeyMapEditorSession::removeSelectedNode()
{
    if (m_selected < 0 || m_selected >= m_doc.nodeCount()) {
        return;
    }
    pushUndo();
    m_doc.removeNode(m_selected);
    if (m_doc.nodeCount() == 0) {
        m_selected = -1;
    } else if (m_selected >= m_doc.nodeCount()) {
        m_selected = m_doc.nodeCount() - 1;
    }
    emit structureChanged();
    emit selectionChanged(m_selected);
    refreshParseNow();
}

void KeyMapEditorSession::undo()
{
    if (m_undoStack.isEmpty()) {
        return;
    }
    const QJsonObject root = m_undoStack.takeLast();
    m_doc.setRoot(root);
    if (m_selected >= m_doc.nodeCount()) {
        m_selected = m_doc.nodeCount() > 0 ? m_doc.nodeCount() - 1 : -1;
    }
    emit structureChanged();
    emit selectionChanged(m_selected);
    refreshParseNow();
}

QJsonValue KeyMapEditorSession::scalarValue(int nodeIndex, const QString &field) const
{
    if (nodeIndex == -1) {
        if (field == QStringLiteral("switchKey")) {
            return m_doc.root().value(QStringLiteral("switchKey"));
        }
        if (field.startsWith(kMouseMovePrefix)) {
            const QString sub = field.mid(kMouseMovePrefix.size());
            return m_doc.mouseMoveMap().value(sub);
        }
        return QJsonValue();
    }
    return m_doc.node(nodeIndex).value(field);
}

void KeyMapEditorSession::setScalarValue(int nodeIndex, const QString &field, const QJsonValue &value)
{
    pushUndo();
    if (nodeIndex == -1) {
        if (field == QStringLiteral("switchKey")) {
            m_doc.setSwitchKey(value.toString());
        } else if (field.startsWith(kMouseMovePrefix)) {
            const QString sub = field.mid(kMouseMovePrefix.size());
            QJsonObject mm = m_doc.mouseMoveMap();
            mm.insert(sub, value);
            m_doc.setMouseMoveMap(mm);
        }
    } else if (nodeIndex >= 0 && nodeIndex < m_doc.nodeCount()) {
        QJsonObject node = m_doc.node(nodeIndex);
        node.insert(field, value);
        m_doc.setNode(nodeIndex, node);
    }
    refreshAfterMutation(false);
}

void KeyMapEditorSession::updateNode(int nodeIndex, const std::function<void(QJsonObject &)> &fn)
{
    if (nodeIndex < 0 || nodeIndex >= m_doc.nodeCount()) {
        return;
    }
    pushUndo();
    QJsonObject node = m_doc.node(nodeIndex);
    fn(node);
    m_doc.setNode(nodeIndex, node);
    refreshAfterMutation(false);
}

void KeyMapEditorSession::setHandlePos(int nodeIndex, const QString &field, int subIndex, const QPointF &pos,
                                       bool pushUndoFlag, bool deferParse)
{
    if (pushUndoFlag) {
        pushUndo();
    }
    KeyMapEditorHandles::setPosition(m_doc, nodeIndex, field, subIndex, pos);
    if (!deferParse) {
        refreshAfterMutation(false);
    }
}

bool KeyMapEditorSession::save(QString *error)
{
    if (!m_doc.saveFile(m_filePath, error)) {
        return false;
    }
    m_savedRoot = m_doc.root();
    refreshParseNow();
    return true;
}

void KeyMapEditorSession::refreshParseNow()
{
    if (m_parseTimer) {
        m_parseTimer->stop();
    }
    m_parseDirty = false;
    m_parseRoot = m_doc.root();
    m_parseResult = KeyMap::parse(m_doc.toJson());
    emit parseChanged();
}

void KeyMapEditorSession::finishDrag()
{
    emit nodeChanged(true);
    refreshParseNow();
}

void KeyMapEditorSession::pushUndo()
{
    m_undoStack.append(m_doc.root());
    if (m_undoStack.size() > 50) {
        m_undoStack.removeFirst();
    }
}

void KeyMapEditorSession::refreshAfterMutation(bool rebuildFormNeeded)
{
    m_parseDirty = true;
    scheduleParseRefresh();
    emit nodeChanged(rebuildFormNeeded);
}

void KeyMapEditorSession::scheduleParseRefresh()
{
    if (m_parseTimer && !m_parseTimer->isActive()) {
        m_parseTimer->start();
    }
}
