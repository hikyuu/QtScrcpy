#include "keymapeditorhandles.h"

#include <QJsonArray>
#include <QJsonObject>
#include <QMetaEnum>

#include "keymap.h"
#include "keymapdocument.h"
#include "keymaprenderer.h"

namespace {

KeyMap::KeyMapType keyMapTypeFromName(const QString &name)
{
    const QMetaEnum typeEnum = QMetaEnum::fromType<KeyMap::KeyMapType>();
    return static_cast<KeyMap::KeyMapType>(typeEnum.keyToValue(name.toLatin1().constData()));
}

} // namespace

namespace KeyMapEditorHandles {

bool position(const KeyMapDocument &doc, int nodeIndex, const QString &field, int subIndex, QPointF *pos)
{
    if (!pos) {
        return false;
    }
    if (nodeIndex == -1) {
        if (field == QStringLiteral("mouseMoveMap.startPos") && doc.hasMouseMoveMap()) {
            const QJsonObject mm = doc.mouseMoveMap();
            if (!KeyMapDocument::hasPos(mm, QStringLiteral("startPos"))) {
                return false;
            }
            *pos = KeyMapDocument::pos(mm, QStringLiteral("startPos"));
            return true;
        }
        return false;
    }
    if (nodeIndex < 0 || nodeIndex >= doc.nodeCount()) {
        return false;
    }
    const QJsonObject node = doc.node(nodeIndex);
    if (field == QStringLiteral("clickNodes")) {
        const QJsonArray arr = node.value(QStringLiteral("clickNodes")).toArray();
        if (subIndex < 0 || subIndex >= arr.size()) {
            return false;
        }
        const QJsonObject clickNode = arr.at(subIndex).toObject();
        if (!KeyMapDocument::hasPos(clickNode, QStringLiteral("pos"))) {
            return false;
        }
        *pos = KeyMapDocument::pos(clickNode, QStringLiteral("pos"));
        return true;
    }
    if (!KeyMapDocument::hasPos(node, field)) {
        return false;
    }
    *pos = KeyMapDocument::pos(node, field);
    return true;
}

QVector<KeyMapEditorHandle> collect(const KeyMapDocument &doc, int nodeIndex)
{
    QVector<KeyMapEditorHandle> handles;
    if (nodeIndex == -1) {
        if (doc.hasMouseMoveMap()) {
            const QJsonObject mm = doc.mouseMoveMap();
            if (KeyMapDocument::hasPos(mm, QStringLiteral("startPos"))) {
                KeyMapEditorHandle h;
                h.nodeIndex = -1;
                h.field = QStringLiteral("mouseMoveMap.startPos");
                h.pos = KeyMapDocument::pos(mm, QStringLiteral("startPos"));
                handles.append(h);
            }
        }
        return handles;
    }
    if (nodeIndex < 0 || nodeIndex >= doc.nodeCount()) {
        return handles;
    }
    const QJsonObject node = doc.node(nodeIndex);
    const QString type = node.value(QStringLiteral("type")).toString();

    auto add = [&](const QString &field, int subIndex = -1) {
        QPointF p;
        if (position(doc, nodeIndex, field, subIndex, &p)) {
            KeyMapEditorHandle h;
            h.nodeIndex = nodeIndex;
            h.field = field;
            h.subIndex = subIndex;
            h.pos = p;
            handles.append(h);
        }
    };

    if (type == QStringLiteral("KMT_CLICK") || type == QStringLiteral("KMT_CLICK_TWICE")
        || type == QStringLiteral("KMT_ROTARY_TABLE") || type == QStringLiteral("KMT_BURST_CLICK")
        || type == QStringLiteral("KMT_MOBA_SKILL")) {
        add(QStringLiteral("pos"));
    } else if (type == QStringLiteral("KMT_CLICK_MULTI")) {
        const QJsonArray arr = node.value(QStringLiteral("clickNodes")).toArray();
        for (int i = 0; i < arr.size(); ++i) {
            add(QStringLiteral("clickNodes"), i);
        }
    } else if (type == QStringLiteral("KMT_STEER_WHEEL")) {
        add(QStringLiteral("centerPos"));
    } else if (type == QStringLiteral("KMT_DRAG")) {
        add(QStringLiteral("startPos"));
        add(QStringLiteral("endPos"));
    } else if (type == QStringLiteral("KMT_PRESS_RELEASE")) {
        add(QStringLiteral("pressPos"));
        add(QStringLiteral("releasePos"));
    } else if (type == QStringLiteral("KMT_MOBA_WHEEL")) {
        add(QStringLiteral("wheelCenterPos"));
        add(QStringLiteral("characterCenterPos"));
        add(QStringLiteral("skillCancelPos"));
    } else if (type == QStringLiteral("KMT_MOBA_ATTACK")) {
        add(KeyMapDocument::hasPos(node, QStringLiteral("attackPos")) || !KeyMapDocument::hasPos(node, QStringLiteral("pos"))
                ? QStringLiteral("attackPos")
                : QStringLiteral("pos"));
        add(QStringLiteral("minionPos"));
        add(QStringLiteral("towerPos"));
    }
    return handles;
}

QVector<KeyMapEditorHandle> collectAll(const KeyMapDocument &doc)
{
    QVector<KeyMapEditorHandle> handles = collect(doc, -1);
    for (int i = 0; i < doc.nodeCount(); ++i) {
        handles += collect(doc, i);
    }
    return handles;
}

double radiusPx(const KeyMapDocument &doc, const KeyMapEditorHandle &handle, const QSize &videoSize)
{
    const double maxSide = qMax(videoSize.width(), videoSize.height());
    const double minSide = qMin(videoSize.width(), videoSize.height());
    double radius = 0.015 * maxSide;
    if (handle.nodeIndex == -1) {
        radius = 0.018 * minSide;
        return qMax<double>(14.0, qRound(radius));
    }
    if (handle.nodeIndex < 0 || handle.nodeIndex >= doc.nodeCount()) {
        return 14.0;
    }
    const QJsonObject node = doc.node(handle.nodeIndex);
    const QString type = node.value(QStringLiteral("type")).toString();
    if (type == QStringLiteral("KMT_CLICK")) {
        const double normRadius = node.value(QStringLiteral("radius")).toDouble(0.015);
        radius = (normRadius > 0.0 ? normRadius : 0.015) * maxSide;
    } else if (type == QStringLiteral("KMT_CLICK_TWICE") || type == QStringLiteral("KMT_MOBA_SKILL")
               || type == QStringLiteral("KMT_BURST_CLICK")) {
        radius = 0.015 * maxSide;
    } else if (type == QStringLiteral("KMT_CLICK_MULTI")) {
        radius = 0.015 * maxSide;
    } else if (type == QStringLiteral("KMT_STEER_WHEEL")) {
        const double maxOffset = qMax(qMax(node.value(QStringLiteral("leftOffset")).toDouble(0.0),
                                           node.value(QStringLiteral("rightOffset")).toDouble(0.0)),
                                      qMax(node.value(QStringLiteral("upOffset")).toDouble(0.0),
                                           node.value(QStringLiteral("downOffset")).toDouble(0.0)));
        radius = qBound(0.03, maxOffset, 0.2) * maxSide;
    } else if (type == QStringLiteral("KMT_DRAG") || type == QStringLiteral("KMT_PRESS_RELEASE")) {
        radius = 0.018 * maxSide;
    } else if (type == QStringLiteral("KMT_MOBA_WHEEL")) {
        if (handle.field == QStringLiteral("wheelCenterPos")) {
            radius = 0.07 * minSide;
        } else if (handle.field == QStringLiteral("characterCenterPos")) {
            radius = 0.018 * minSide;
        } else if (handle.field == QStringLiteral("skillCancelPos")) {
            radius = 0.028 * minSide;
        } else {
            radius = 0.07 * minSide;
        }
    } else if (type == QStringLiteral("KMT_MOBA_ATTACK")) {
        radius = 0.015 * maxSide;
    } else if (type == QStringLiteral("KMT_ROTARY_TABLE")) {
        radius = KeyMapRenderer::rotaryTableRadiusPx(node.value(QStringLiteral("radius")).toDouble(0.005),
                                                     videoSize);
    }
    return qMax<double>(14.0, qRound(radius));
}

void setPosition(KeyMapDocument &doc, int nodeIndex, const QString &field, int subIndex, const QPointF &pos)
{
    const QPointF clamped = KeyMapDocument::clampPos(pos);
    if (nodeIndex == -1) {
        if (field == QStringLiteral("mouseMoveMap.startPos")) {
            QJsonObject mm = doc.mouseMoveMap();
            mm.insert(QStringLiteral("startPos"), KeyMapDocument::makePos(clamped));
            doc.setMouseMoveMap(mm);
        }
    } else if (nodeIndex >= 0 && nodeIndex < doc.nodeCount()) {
        QJsonObject node = doc.node(nodeIndex);
        if (field == QStringLiteral("clickNodes")) {
            QJsonArray arr = node.value(QStringLiteral("clickNodes")).toArray();
            if (subIndex >= 0 && subIndex < arr.size()) {
                QJsonObject clickNode = arr.at(subIndex).toObject();
                clickNode.insert(QStringLiteral("pos"), KeyMapDocument::makePos(clamped));
                arr.replace(subIndex, clickNode);
                node.insert(QStringLiteral("clickNodes"), arr);
            }
        } else {
            KeyMapDocument::setPos(node, field, clamped);
        }
        doc.setNode(nodeIndex, node);
    }
}

bool beginDragPreview(const KeyMapDocument &doc, int nodeIndex, KeyMap::ParseResult *baseResult,
                      KeyMap::ParseResult *nodeResult)
{
    if (!baseResult || !nodeResult) {
        return false;
    }
    *baseResult = KeyMap::ParseResult();
    *nodeResult = KeyMap::ParseResult();
    if (nodeIndex == -1) {
        QJsonObject root = doc.root();
        if (!root.contains(QStringLiteral("switchKey"))) {
            return false;
        }
        root.remove(QStringLiteral("mouseMoveMap"));
        KeyMapDocument baseDoc;
        baseDoc.setRoot(root);
        *baseResult = KeyMap::parse(baseDoc.toJson());
        return baseResult->ok;
    }
    if (nodeIndex < 0 || nodeIndex >= doc.nodeCount()) {
        return false;
    }

    KeyMapDocument baseDoc;
    baseDoc.setRoot(doc.root());
    baseDoc.removeNode(nodeIndex);
    *baseResult = KeyMap::parse(baseDoc.toJson());

    QJsonObject root = doc.root();
    QJsonObject singleRoot;
    if (root.contains(QStringLiteral("switchKey"))) {
        singleRoot.insert(QStringLiteral("switchKey"), root.value(QStringLiteral("switchKey")));
    }
    QJsonArray singleNodes;
    singleNodes.append(doc.node(nodeIndex));
    singleRoot.insert(QStringLiteral("keyMapNodes"), singleNodes);
    KeyMapDocument nodeDoc;
    nodeDoc.setRoot(singleRoot);
    *nodeResult = KeyMap::parse(nodeDoc.toJson());
    return baseResult->ok && nodeResult->ok;
}

void updateDragPreview(const KeyMapDocument &doc, int nodeIndex, const QString &field, int subIndex,
                       KeyMap::ParseResult &nodeResult)
{
    if (nodeIndex < 0 || nodeIndex >= doc.nodeCount() || !nodeResult.ok) {
        return;
    }
    QPointF pos;
    if (!position(doc, nodeIndex, field, subIndex, &pos)) {
        return;
    }
    const QJsonObject node = doc.node(nodeIndex);
    const KeyMap::KeyMapType type = keyMapTypeFromName(node.value(QStringLiteral("type")).toString());
    const QVector<const KeyMap::KeyMapNode *> nodes = nodeResult.keyMap.nodesOfType(type);
    if (nodes.isEmpty()) {
        return;
    }
    // nodeResult 是编辑器自己持有的解析结果副本，仅用于拖拽期实时预览；
    // 位置改动不影响 KeyMap 的反查表，拖拽结束后仍以重新 parse 的结果为准。
    KeyMap::KeyMapNode *parsed = const_cast<KeyMap::KeyMapNode *>(nodes.first());
    switch (parsed->type) {
    case KeyMap::KMT_CLICK:
        parsed->data.click.keyNode.pos = pos;
        break;
    case KeyMap::KMT_CLICK_TWICE:
        parsed->data.clickTwice.keyNode.pos = pos;
        break;
    case KeyMap::KMT_CLICK_MULTI:
        if (field == QStringLiteral("clickNodes") && subIndex >= 0
            && subIndex < parsed->data.clickMulti.keyNode.delayClickNodesCount) {
            parsed->data.clickMulti.keyNode.delayClickNodes[subIndex].pos = pos;
        }
        break;
    case KeyMap::KMT_STEER_WHEEL:
        parsed->data.steerWheel.centerPos = pos;
        break;
    case KeyMap::KMT_DRAG:
        if (field == QStringLiteral("startPos")) {
            parsed->data.drag.keyNode.pos = pos;
        } else if (field == QStringLiteral("endPos")) {
            parsed->data.drag.keyNode.extendPos = pos;
        }
        break;
    case KeyMap::KMT_ROTARY_TABLE:
        parsed->data.rotaryTable.keyNode.pos = pos;
        break;
    case KeyMap::KMT_PRESS_RELEASE:
        if (field == QStringLiteral("pressPos")) {
            parsed->data.pressRelease.pressPos = pos;
        } else if (field == QStringLiteral("releasePos")) {
            parsed->data.pressRelease.releasePos = pos;
        }
        break;
    case KeyMap::KMT_MOBA_WHEEL:
        if (field == QStringLiteral("wheelCenterPos")) {
            parsed->data.mobaWheel.wheelPos = pos;
        } else if (field == QStringLiteral("characterCenterPos")) {
            parsed->data.mobaWheel.centerPos = pos;
        } else if (field == QStringLiteral("skillCancelPos")) {
            parsed->data.mobaWheel.cancelSkill.pos = pos;
        }
        break;
    case KeyMap::KMT_MOBA_SKILL:
        parsed->data.mobaSkill.keyNode.pos = pos;
        break;
    case KeyMap::KMT_BURST_CLICK:
        parsed->data.burstClick.keyNode.pos = pos;
        break;
    case KeyMap::KMT_MOBA_ATTACK:
        if (field == QStringLiteral("attackPos") || field == QStringLiteral("pos")) {
            parsed->data.mobaAttack.attackPos = pos;
        } else if (field == QStringLiteral("minionPos")) {
            parsed->data.mobaAttack.minionPos = pos;
        } else if (field == QStringLiteral("towerPos")) {
            parsed->data.mobaAttack.towerPos = pos;
        }
        break;
    default:
        break;
    }
}

} // namespace KeyMapEditorHandles
