#ifndef KEYMAPDOCUMENT_H
#define KEYMAPDOCUMENT_H

#include <QJsonArray>
#include <QJsonObject>
#include <QPointF>
#include <QString>
#include <QStringList>

// 键位脚本的 JSON DOM 文档：编辑时只改动目标字段，保留 comment/未知字段。
// 保存前必须通过 validate()（内部调用 KeyMap::parse 做与运行时一致的校验）。
class KeyMapDocument
{
public:
    KeyMapDocument();

    bool loadJson(const QString &json, QString *error = nullptr);
    bool loadFile(const QString &filePath, QString *error = nullptr);
    // QSaveFile 原子写入，失败不改动原文件
    bool saveFile(const QString &filePath, QString *error = nullptr) const;
    QString toJson() const;

    // 返回空串表示 KeyMap::parse 通过；否则为错误原因
    QString validate() const;
    QStringList warnings() const;

    const QJsonObject &root() const { return m_root; }
    void setRoot(const QJsonObject &root);
    QJsonArray nodes() const;
    int nodeCount() const;
    QJsonObject node(int index) const;
    void setNode(int index, const QJsonObject &node);
    int addNode(const QString &type);
    void removeNode(int index);

    // 顶层全局配置
    QJsonObject mouseMoveMap() const;
    bool hasMouseMoveMap() const;
    void setMouseMoveMap(const QJsonObject &object);
    QString switchKey() const;
    void setSwitchKey(const QString &keyName);

    static QStringList nodeTypeNames();
    static QString typeText(const QString &type);
    static QJsonObject defaultNode(const QString &type);

    static bool hasPos(const QJsonObject &node, const QString &field);
    static QPointF pos(const QJsonObject &node, const QString &field, const QPointF &fallback = QPointF(0.0, 0.0));
    static void setPos(QJsonObject &node, const QString &field, const QPointF &pos);
    static QJsonObject makePos(const QPointF &pos);
    static QString keyOf(const QJsonObject &node, const QString &field, const QString &fallback = QString());
    static void setKey(QJsonObject &node, const QString &field, const QString &keyName);
    static void removeField(QJsonObject &node, const QString &field);
    static QPointF clampPos(const QPointF &pos);

    static QString capturedKeyName(int qtKey);
    static QString capturedMouseName(int button);

private:
    static QJsonObject buildDefaultNode(const QString &type);

    QJsonObject m_root;
};

#endif // KEYMAPDOCUMENT_H
