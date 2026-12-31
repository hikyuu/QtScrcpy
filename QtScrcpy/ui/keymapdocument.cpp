#include "keymapdocument.h"

#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QMetaEnum>
#include <QSaveFile>

#include "keymap.h"

KeyMapDocument::KeyMapDocument()
{
}

bool KeyMapDocument::loadJson(const QString &json, QString *error)
{
    QJsonParseError jsonError;
    const QJsonDocument doc = QJsonDocument::fromJson(json.toUtf8(), &jsonError);
    if (jsonError.error != QJsonParseError::NoError) {
        if (error) {
            *error = QStringLiteral("JSON 解析失败: ") + jsonError.errorString();
        }
        return false;
    }
    if (!doc.isObject()) {
        if (error) {
            *error = QStringLiteral("键位脚本顶层必须是 JSON 对象");
        }
        return false;
    }
    m_root = doc.object();
    if (!m_root.value(QStringLiteral("keyMapNodes")).isArray()) {
        m_root.insert(QStringLiteral("keyMapNodes"), QJsonArray());
    }
    return true;
}

bool KeyMapDocument::loadFile(const QString &filePath, QString *error)
{
    QFile file(filePath);
    if (!file.open(QIODevice::ReadOnly)) {
        if (error) {
            *error = QStringLiteral("无法打开脚本: ") + filePath;
        }
        return false;
    }
    const QString json = QString::fromUtf8(file.readAll());
    file.close();
    return loadJson(json, error);
}

bool KeyMapDocument::saveFile(const QString &filePath, QString *error) const
{
    const QString json = toJson();
    const QString err = validate();
    if (!err.isEmpty()) {
        if (error) {
            *error = err;
        }
        return false;
    }
    QSaveFile file(filePath);
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
        if (error) {
            *error = QStringLiteral("无法写入脚本: ") + filePath;
        }
        return false;
    }
    const QByteArray data = json.toUtf8();
    if (file.write(data) != data.size() || !file.commit()) {
        if (error) {
            *error = QStringLiteral("保存脚本失败: ") + filePath;
        }
        return false;
    }
    return true;
}

QString KeyMapDocument::toJson() const
{
    return QString::fromUtf8(QJsonDocument(m_root).toJson(QJsonDocument::Indented));
}

QString KeyMapDocument::validate() const
{
    const KeyMap::ParseResult result = KeyMap::parse(toJson());
    if (!result.ok) {
        return result.error.isEmpty() ? QStringLiteral("键位脚本校验失败") : result.error;
    }
    return QString();
}

QStringList KeyMapDocument::warnings() const
{
    return KeyMap::parse(toJson()).warnings;
}

QJsonArray KeyMapDocument::nodes() const
{
    return m_root.value(QStringLiteral("keyMapNodes")).toArray();
}

void KeyMapDocument::setRoot(const QJsonObject &root)
{
    m_root = root;
    if (!m_root.value(QStringLiteral("keyMapNodes")).isArray()) {
        m_root.insert(QStringLiteral("keyMapNodes"), QJsonArray());
    }
}

int KeyMapDocument::nodeCount() const
{
    return nodes().size();
}

QJsonObject KeyMapDocument::node(int index) const
{
    const QJsonArray arr = nodes();
    if (index < 0 || index >= arr.size()) {
        return QJsonObject();
    }
    return arr.at(index).toObject();
}

void KeyMapDocument::setNode(int index, const QJsonObject &node)
{
    QJsonArray arr = nodes();
    if (index < 0 || index >= arr.size()) {
        return;
    }
    arr.replace(index, node);
    m_root.insert(QStringLiteral("keyMapNodes"), arr);
}

int KeyMapDocument::addNode(const QString &type)
{
    QJsonArray arr = nodes();
    arr.append(defaultNode(type));
    m_root.insert(QStringLiteral("keyMapNodes"), arr);
    return arr.size() - 1;
}

void KeyMapDocument::removeNode(int index)
{
    QJsonArray arr = nodes();
    if (index < 0 || index >= arr.size()) {
        return;
    }
    arr.removeAt(index);
    m_root.insert(QStringLiteral("keyMapNodes"), arr);
}

QJsonObject KeyMapDocument::mouseMoveMap() const
{
    return m_root.value(QStringLiteral("mouseMoveMap")).toObject();
}

bool KeyMapDocument::hasMouseMoveMap() const
{
    return m_root.value(QStringLiteral("mouseMoveMap")).isObject();
}

void KeyMapDocument::setMouseMoveMap(const QJsonObject &object)
{
    m_root.insert(QStringLiteral("mouseMoveMap"), object);
}

QString KeyMapDocument::switchKey() const
{
    return m_root.value(QStringLiteral("switchKey")).toString();
}

void KeyMapDocument::setSwitchKey(const QString &keyName)
{
    m_root.insert(QStringLiteral("switchKey"), keyName);
}

QStringList KeyMapDocument::nodeTypeNames()
{
    QStringList types;
    types << QStringLiteral("KMT_CLICK")
          << QStringLiteral("KMT_CLICK_TWICE")
          << QStringLiteral("KMT_CLICK_MULTI")
          << QStringLiteral("KMT_STEER_WHEEL")
          << QStringLiteral("KMT_DRAG")
          << QStringLiteral("KMT_ANDROID_KEY")
          << QStringLiteral("KMT_ROTARY_TABLE")
          << QStringLiteral("KMT_PRESS_RELEASE")
          << QStringLiteral("KMT_MOBA_WHEEL")
          << QStringLiteral("KMT_MOBA_SKILL")
          << QStringLiteral("KMT_BURST_CLICK")
          << QStringLiteral("KMT_MOBA_ATTACK");
    return types;
}

QString KeyMapDocument::typeText(const QString &type)
{
    if (type == QStringLiteral("KMT_CLICK")) return QStringLiteral("普通点击");
    if (type == QStringLiteral("KMT_CLICK_TWICE")) return QStringLiteral("两次点击");
    if (type == QStringLiteral("KMT_CLICK_MULTI")) return QStringLiteral("多次点击");
    if (type == QStringLiteral("KMT_STEER_WHEEL")) return QStringLiteral("方向盘");
    if (type == QStringLiteral("KMT_DRAG")) return QStringLiteral("拖拽");
    if (type == QStringLiteral("KMT_ANDROID_KEY")) return QStringLiteral("安卓按键");
    if (type == QStringLiteral("KMT_ROTARY_TABLE")) return QStringLiteral("转盘");
    if (type == QStringLiteral("KMT_DUAL_MODE")) return QStringLiteral("双模式");
    if (type == QStringLiteral("KMT_PRESS_RELEASE")) return QStringLiteral("按下/抬起");
    if (type == QStringLiteral("KMT_MOBA_WHEEL")) return QStringLiteral("MOBA 轮盘");
    if (type == QStringLiteral("KMT_MOBA_SKILL")) return QStringLiteral("MOBA 技能");
    if (type == QStringLiteral("KMT_BURST_CLICK")) return QStringLiteral("连点");
    if (type == QStringLiteral("KMT_MOBA_ATTACK")) return QStringLiteral("MOBA 普攻");
    return type;
}

QJsonObject KeyMapDocument::defaultNode(const QString &type)
{
    return buildDefaultNode(type);
}

QJsonObject KeyMapDocument::buildDefaultNode(const QString &type)
{
    QJsonObject node;
    node.insert(QStringLiteral("comment"), QStringLiteral("新按键"));
    node.insert(QStringLiteral("type"), type);

    const QJsonObject centerPos = makePos(QPointF(0.5, 0.5));

    if (type == QStringLiteral("KMT_CLICK")) {
        node.insert(QStringLiteral("key"), QStringLiteral("Key_A"));
        node.insert(QStringLiteral("pos"), centerPos);
        node.insert(QStringLiteral("switchMap"), false);
    } else if (type == QStringLiteral("KMT_CLICK_TWICE")) {
        node.insert(QStringLiteral("key"), QStringLiteral("Key_A"));
        node.insert(QStringLiteral("pos"), centerPos);
    } else if (type == QStringLiteral("KMT_CLICK_MULTI")) {
        node.insert(QStringLiteral("key"), QStringLiteral("Key_A"));
        QJsonObject clickNode;
        clickNode.insert(QStringLiteral("delay"), 0);
        clickNode.insert(QStringLiteral("pos"), centerPos);
        QJsonArray clickNodes;
        clickNodes.append(clickNode);
        node.insert(QStringLiteral("clickNodes"), clickNodes);
        node.insert(QStringLiteral("pressTime"), 0);
    } else if (type == QStringLiteral("KMT_STEER_WHEEL")) {
        node.insert(QStringLiteral("centerPos"), makePos(QPointF(0.2, 0.75)));
        node.insert(QStringLiteral("leftOffset"), 0.1);
        node.insert(QStringLiteral("rightOffset"), 0.1);
        node.insert(QStringLiteral("upOffset"), 0.1);
        node.insert(QStringLiteral("downOffset"), 0.1);
        node.insert(QStringLiteral("leftKey"), QStringLiteral("Key_A"));
        node.insert(QStringLiteral("rightKey"), QStringLiteral("Key_D"));
        node.insert(QStringLiteral("upKey"), QStringLiteral("Key_W"));
        node.insert(QStringLiteral("downKey"), QStringLiteral("Key_S"));
    } else if (type == QStringLiteral("KMT_DRAG")) {
        node.insert(QStringLiteral("key"), QStringLiteral("Key_A"));
        node.insert(QStringLiteral("startPos"), centerPos);
        node.insert(QStringLiteral("endPos"), makePos(QPointF(0.6, 0.5)));
    } else if (type == QStringLiteral("KMT_ANDROID_KEY")) {
        node.insert(QStringLiteral("key"), QStringLiteral("Key_A"));
        node.insert(QStringLiteral("androidKey"), 4);
    } else if (type == QStringLiteral("KMT_ROTARY_TABLE")) {
        node.insert(QStringLiteral("key"), QStringLiteral("Key_A"));
        node.insert(QStringLiteral("pos"), centerPos);
        node.insert(QStringLiteral("speedRatio"), 1);
        node.insert(QStringLiteral("delay"), 0);
    } else if (type == QStringLiteral("KMT_PRESS_RELEASE")) {
        node.insert(QStringLiteral("key"), QStringLiteral("Key_A"));
        node.insert(QStringLiteral("pressPos"), centerPos);
        node.insert(QStringLiteral("releasePos"), makePos(QPointF(0.5, 0.55)));
    } else if (type == QStringLiteral("KMT_MOBA_WHEEL")) {
        node.insert(QStringLiteral("key"), QStringLiteral("RightButton"));
        node.insert(QStringLiteral("characterCenterPos"), makePos(QPointF(0.5, 0.56)));
        node.insert(QStringLiteral("wheelCenterPos"), makePos(QPointF(0.15, 0.75)));
        node.insert(QStringLiteral("skillCancelKey"), QStringLiteral("BackButton"));
        node.insert(QStringLiteral("skillCancelPos"), makePos(QPointF(0.88, 0.41)));
        node.insert(QStringLiteral("speedRatio"), 5);
        node.insert(QStringLiteral("skillOffset"), 1);
        node.insert(QStringLiteral("mouseControlMode"), QStringLiteral("hold"));
    } else if (type == QStringLiteral("KMT_MOBA_SKILL")) {
        node.insert(QStringLiteral("key"), QStringLiteral("Key_Q"));
        node.insert(QStringLiteral("pos"), centerPos);
        node.insert(QStringLiteral("speedRatio"), 3.3);
    } else if (type == QStringLiteral("KMT_BURST_CLICK")) {
        node.insert(QStringLiteral("key"), QStringLiteral("Key_A"));
        node.insert(QStringLiteral("pos"), centerPos);
        node.insert(QStringLiteral("rate"), 10);
    } else if (type == QStringLiteral("KMT_MOBA_ATTACK")) {
        node.insert(QStringLiteral("attackPos"), makePos(QPointF(0.86, 0.82)));
        node.insert(QStringLiteral("minionPos"), makePos(QPointF(0.78, 0.86)));
        node.insert(QStringLiteral("towerPos"), makePos(QPointF(0.72, 0.80)));
        node.insert(QStringLiteral("rate"), 10);
        node.insert(QStringLiteral("skillRatio"), 3.3);
        node.insert(QStringLiteral("directionKey"), QStringLiteral("Key_Space"));
    } else {
        node.insert(QStringLiteral("key"), QStringLiteral("Key_A"));
        node.insert(QStringLiteral("pos"), centerPos);
    }
    return node;
}

bool KeyMapDocument::hasPos(const QJsonObject &node, const QString &field)
{
    if (!node.value(field).isObject()) {
        return false;
    }
    const QJsonObject obj = node.value(field).toObject();
    return obj.value(QStringLiteral("x")).isDouble() && obj.value(QStringLiteral("y")).isDouble();
}

QPointF KeyMapDocument::pos(const QJsonObject &node, const QString &field, const QPointF &fallback)
{
    if (!hasPos(node, field)) {
        return fallback;
    }
    const QJsonObject obj = node.value(field).toObject();
    return QPointF(obj.value(QStringLiteral("x")).toDouble(), obj.value(QStringLiteral("y")).toDouble());
}

void KeyMapDocument::setPos(QJsonObject &node, const QString &field, const QPointF &pos)
{
    node.insert(field, makePos(clampPos(pos)));
}

QJsonObject KeyMapDocument::makePos(const QPointF &pos)
{
    QJsonObject obj;
    obj.insert(QStringLiteral("x"), pos.x());
    obj.insert(QStringLiteral("y"), pos.y());
    return obj;
}

QPointF KeyMapDocument::clampPos(const QPointF &pos)
{
    return QPointF(qBound(0.0, pos.x(), 1.0), qBound(0.0, pos.y(), 1.0));
}

QString KeyMapDocument::keyOf(const QJsonObject &node, const QString &field, const QString &fallback)
{
    const QJsonValue value = node.value(field);
    if (value.isString()) {
        return value.toString();
    }
    return fallback;
}

void KeyMapDocument::setKey(QJsonObject &node, const QString &field, const QString &keyName)
{
    node.insert(field, keyName);
}

void KeyMapDocument::removeField(QJsonObject &node, const QString &field)
{
    node.remove(field);
}

QString KeyMapDocument::capturedKeyName(int qtKey)
{
    if (qtKey == 0 || qtKey == Qt::Key_unknown) {
        return QString();
    }
    const QMetaEnum metaEnum = QMetaEnum::fromType<Qt::Key>();
    const char *name = metaEnum.valueToKey(qtKey);
    if (!name || QString::fromLatin1(name) == QStringLiteral("Key_unknown")) {
        return QString();
    }
    return QString::fromLatin1(name);
}

QString KeyMapDocument::capturedMouseName(int button)
{
    if (button == 0) {
        return QString();
    }
    const QMetaEnum metaEnum = QMetaEnum::fromType<Qt::MouseButtons>();
    const char *name = metaEnum.valueToKey(button);
    if (!name) {
        return QString();
    }
    return QString::fromLatin1(name);
}
