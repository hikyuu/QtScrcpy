#ifndef KEYMAPEDITORFORM_H
#define KEYMAPEDITORFORM_H

#include <QJsonObject>
#include <QJsonValue>
#include <QObject>
#include <QPointF>
#include <QString>
#include <QStringList>
#include <functional>

class QFormLayout;
class QWidget;
class KeyMapDocument;

// 属性表单构建器：只负责按节点类型生成控件，读写数据与刷新界面通过回调交还给编辑器
class KeyMapEditorForm : public QObject
{
public:
    struct Callbacks
    {
        std::function<QJsonValue(int nodeIndex, const QString &field)> readValue;
        std::function<void(int nodeIndex, const QString &field, const QJsonValue &value)> writeValue;
        std::function<void(int nodeIndex, const std::function<void(QJsonObject &)> &fn)> updateNode;
        std::function<bool(int nodeIndex, const QString &field, int subIndex, QPointF *pos)> readPoint;
        std::function<void(int nodeIndex, const QString &field, int subIndex, const QPointF &pos, bool pushUndo)> writePoint;
        std::function<void()> refreshParse;
        std::function<void()> rebuildForm;
    };

    KeyMapEditorForm(QFormLayout *layout, QWidget *widgetParent, Callbacks callbacks, QObject *parent = nullptr);

    void clear();
    void addPlaceholder(const QString &text);
    void buildGlobal(const KeyMapDocument &doc);
    void buildNode(const KeyMapDocument &doc, int nodeIndex);

private:
    QJsonValue scalarValue(int nodeIndex, const QString &field) const;
    void setScalarValue(int nodeIndex, const QString &field, const QJsonValue &value);
    void updateNode(int nodeIndex, const std::function<void(QJsonObject &)> &fn);
    bool handlePos(int nodeIndex, const QString &field, int subIndex, QPointF *pos) const;
    void setHandlePos(int nodeIndex, const QString &field, int subIndex, const QPointF &pos, bool pushUndo);
    void refreshParseNow();
    void rebuildForm();

    void addTextRow(const QString &label, int nodeIndex, const QString &field);
    void addKeyRow(const QString &label, int nodeIndex, const QString &field, bool optional,
                   const QString &fallback = QString());
    void addPointRow(const QString &label, int nodeIndex, const QString &field, int subIndex = -1);
    void addDoubleRow(const QString &label, int nodeIndex, const QString &field, double defaultValue,
                      int decimals = 3);
    void addIntRow(const QString &label, int nodeIndex, const QString &field, int defaultValue);
    void addBoolRow(const QString &label, int nodeIndex, const QString &field, bool defaultValue = false);
    void addComboRow(const QString &label, int nodeIndex, const QString &field, const QStringList &values,
                     const QString &defaultValue);
    void addModifierRow(const QString &label, int nodeIndex, const QString &field);
    void addGlobalForm(const KeyMapDocument &doc);
    void addNodeForm(const KeyMapDocument &doc, int nodeIndex);

    QFormLayout *m_layout = nullptr;
    QWidget *m_widgetParent = nullptr;
    Callbacks m_callbacks;
};

#endif // KEYMAPEDITORFORM_H
