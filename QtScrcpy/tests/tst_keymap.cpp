#include <QtTest/QtTest>

#include <QDir>
#include <QFile>
#include <QFileInfo>

#include "keymap.h"

namespace
{

const char *kClickScript = R"json({
  "switchKey": "Key_Return",
  "customMouseClick": true,
  "cursor": "LOL",
  "keyMapNodes": [
    { "type": "KMT_CLICK", "key": "Key_A", "pos": {"x": 0.1, "y": 0.2}, "radius": 0.02 },
    { "type": "KMT_CLICK", "key": "LeftButton", "pos": {"x": 0.3, "y": 0.4} }
  ]
})json";

const char *kMouseMoveOnlyScript = R"json({
  "switchKey": "Key_Return",
  "mouseMoveMap": { "speedRatio": 1.5, "startPos": {"x": 0.4, "y": 0.3} },
  "keyMapNodes": [
    { "type": "KMT_CLICK", "key": "Key_E", "pos": {"x": 0.1, "y": 0.2} }
  ]
})json";

} // namespace

class KeyMapTest : public QObject
{
    Q_OBJECT
private slots:
    void clickNodesResolveByKeyAndMouseButton();
    void structuralErrorsRejectWholeScript();
    void invalidNodesAreSkippedWithWarnings();
    void mouseMoveWithoutSteerWheelIsSafe();
    void parseNewScriptReplacesOldNodes();
    void bindingForKeyFallsBackThroughModifiers();
    void mobaAndSteerWheelSettings();
    void mobaSkillQuickCastCombo();
    void mobaWheelCancelSkillRoutesByKey();
    void scriptMetadataMobaAndPackages();
    void repositoryScriptsParse();
};

void KeyMapTest::clickNodesResolveByKeyAndMouseButton()
{
    const KeyMap::ParseResult result = KeyMap::parse(QString::fromLatin1(kClickScript));
    QVERIFY(result.ok);
    QVERIFY(result.error.isEmpty());
    QVERIFY(result.warnings.isEmpty());

    QVERIFY(result.keyMap.switchKey().type == KeyMap::AT_KEY);
    QCOMPARE(result.keyMap.switchKey().key, static_cast<int>(Qt::Key_Return));
    QVERIFY(result.keyMap.customMouseClick());
    QCOMPARE(result.keyMap.cursorStyle(), QStringLiteral("lol"));

    const KeyMap::KeyMapNode *keyNode = result.keyMap.nodeForKey(Qt::Key_A);
    QVERIFY(keyNode);
    QVERIFY(keyNode->type == KeyMap::KMT_CLICK);
    QCOMPARE(keyNode->data.click.keyNode.pos, QPointF(0.1, 0.2));
    QCOMPARE(keyNode->data.click.keyNode.radius, 0.02);

    const KeyMap::KeyMapNode *mouseNode = result.keyMap.nodeForMouseButton(Qt::LeftButton);
    QVERIFY(mouseNode);
    QVERIFY(mouseNode->type == KeyMap::KMT_CLICK);
    QCOMPARE(mouseNode->data.click.keyNode.pos, QPointF(0.3, 0.4));

    QVERIFY(!result.keyMap.nodeForMouseButton(Qt::RightButton));
    QVERIFY(!result.keyMap.nodeForKey(Qt::Key_A + Qt::ControlModifier));
    QVERIFY(!result.keyMap.nodeForKey(Qt::Key_B));
    QCOMPARE(result.keyMap.nodesOfType(KeyMap::KMT_CLICK).size(), 2);

    QVERIFY(!result.keyMap.mouseMove());
    QVERIFY(!result.keyMap.steerWheel());
    QVERIFY(!result.keyMap.mobaWheel());
    QVERIFY(!result.keyMap.mobaAttack());
}

void KeyMapTest::structuralErrorsRejectWholeScript()
{
    {
        const KeyMap::ParseResult result = KeyMap::parse(QStringLiteral("{not json"));
        QVERIFY(!result.ok);
        QVERIFY(result.error.contains(QStringLiteral("json error")));
        QVERIFY(result.keyMap.nodesOfType(KeyMap::KMT_CLICK).isEmpty());
    }
    {
        const KeyMap::ParseResult result = KeyMap::parse(QStringLiteral("{}"));
        QVERIFY(!result.ok);
        QVERIFY(!result.error.isEmpty());
    }
    {
        const KeyMap::ParseResult result = KeyMap::parse(QString::fromLatin1(R"json({
          "switchKey": "Key_Return",
          "mouseMoveMap": { "startPos": {"x": 0.5, "y": 0.5} }
        })json"));
        QVERIFY(!result.ok);
        QVERIFY(!result.error.isEmpty());
    }
    {
        const KeyMap::ParseResult result = KeyMap::parse(QString::fromLatin1(R"json({
          "switchKey": "Key_Return",
          "mouseMoveMap": { "speedRatioX": 1.0, "speedRatioY": 0.0001, "startPos": {"x": 0.5, "y": 0.5} }
        })json"));
        QVERIFY(!result.ok);
    }
    {
        const KeyMap::ParseResult result = KeyMap::parse(QString::fromLatin1(R"json({
          "switchKey": "Key_Return",
          "mouseMoveMap": { "speedRatio": 1.0 }
        })json"));
        QVERIFY(!result.ok);
    }
    {
        const KeyMap::ParseResult result = KeyMap::parse(QString::fromLatin1(R"json({
          "switchKey": "Key_Return",
          "keyMapNodes": [42]
        })json"));
        QVERIFY(!result.ok);
    }
    {
        const KeyMap::ParseResult result = KeyMap::parse(QString::fromLatin1(R"json({
          "switchKey": "Key_Return",
          "keyMapNodes": [ { "key": "Key_A", "pos": {"x": 0.1, "y": 0.1} } ]
        })json"));
        QVERIFY(!result.ok);
    }
}

void KeyMapTest::invalidNodesAreSkippedWithWarnings()
{
    const KeyMap::ParseResult result = KeyMap::parse(QString::fromLatin1(R"json({
      "switchKey": "Key_Return",
      "keyMapNodes": [
        { "type": "KMT_CLICK", "key": "Key_A" },
        { "type": "KMT_NOT_A_TYPE", "key": "Key_B", "pos": {"x": 0.1, "y": 0.1} },
        { "type": "KMT_CLICK", "key": "Key_NotAKey", "pos": {"x": 0.2, "y": 0.2} },
        { "type": "KMT_CLICK", "key": "Key_C", "pos": {"x": 0.3, "y": 0.3} }
      ]
    })json"));
    QVERIFY(result.ok);
    QVERIFY(result.error.isEmpty());
    QVERIFY(result.warnings.size() >= 3);

    const QVector<const KeyMap::KeyMapNode *> clicks = result.keyMap.nodesOfType(KeyMap::KMT_CLICK);
    QCOMPARE(clicks.size(), 1);
    QVERIFY(result.keyMap.nodeForKey(Qt::Key_C));
    QVERIFY(!result.keyMap.nodeForKey(Qt::Key_A));
    QVERIFY(!result.keyMap.nodeForKey(Qt::Key_B));
}

void KeyMapTest::mouseMoveWithoutSteerWheelIsSafe()
{
    // 回归：只有 mouseMoveMap、没有 KMT_STEER_WHEEL 节点的脚本过去会越界读 m_keyMapNodes[-1]
    const KeyMap::ParseResult result = KeyMap::parse(QString::fromLatin1(kMouseMoveOnlyScript));
    QVERIFY(result.ok);
    QVERIFY(result.warnings.isEmpty());

    const KeyMap::MouseMoveSettings *mouseMove = result.keyMap.mouseMove();
    QVERIFY(mouseMove);
    QCOMPARE(mouseMove->startPos, QPointF(0.4, 0.3));
    QCOMPARE(mouseMove->speedRatio.x(), 1.5);
    QVERIFY(qAbs(mouseMove->speedRatio.y() - (1.5 / 2.25)) < 0.001);

    QVERIFY(!result.keyMap.steerWheel());
    QVERIFY(!result.keyMap.mobaWheel());
    QVERIFY(!result.keyMap.mobaAttack());

    const KeyMap::KeyMapNode *node = result.keyMap.bindingForKey(Qt::Key_E, Qt::NoModifier);
    QVERIFY(node);
    QVERIFY(node->type == KeyMap::KMT_CLICK);
}

void KeyMapTest::parseNewScriptReplacesOldNodes()
{
    KeyMap keyMap;
    {
        const KeyMap::ParseResult result = KeyMap::parse(QString::fromLatin1(R"json({
          "switchKey": "Key_Return",
          "keyMapNodes": [ { "type": "KMT_CLICK", "key": "Key_A", "pos": {"x": 0.1, "y": 0.1} } ]
        })json"));
        QVERIFY(result.ok);
        keyMap = result.keyMap;
    }
    QVERIFY(keyMap.nodeForKey(Qt::Key_A));

    for (int i = 0; i < 2; ++i) {
        const KeyMap::ParseResult result = KeyMap::parse(QString::fromLatin1(R"json({
          "switchKey": "Key_F1",
          "keyMapNodes": [ { "type": "KMT_CLICK", "key": "Key_B", "pos": {"x": 0.2, "y": 0.2} } ]
        })json"));
        QVERIFY(result.ok);
        keyMap = result.keyMap;
    }

    QVERIFY(!keyMap.nodeForKey(Qt::Key_A));
    QVERIFY(keyMap.nodeForKey(Qt::Key_B));
    QCOMPARE(keyMap.nodesOfType(KeyMap::KMT_CLICK).size(), 1);
    QCOMPARE(keyMap.switchKey().key, static_cast<int>(Qt::Key_F1));
}

void KeyMapTest::bindingForKeyFallsBackThroughModifiers()
{
    const KeyMap::ParseResult result = KeyMap::parse(QString::fromLatin1(R"json({
      "switchKey": "Key_Return",
      "keyMapNodes": [
        { "type": "KMT_CLICK", "key": "Key_Q", "pos": {"x": 0.1, "y": 0.1} },
        { "type": "KMT_CLICK", "key": "Key_Q", "modifier": "Key_Control", "pos": {"x": 0.2, "y": 0.2} },
        { "type": "KMT_CLICK", "key": "Key_E", "modifier": "Key_Shift", "pos": {"x": 0.3, "y": 0.3} },
        { "type": "KMT_CLICK", "key": "Key_E", "modifier": "Key_Alt", "pos": {"x": 0.4, "y": 0.4} },
        { "type": "KMT_CLICK", "key": "Key_Control", "pos": {"x": 0.5, "y": 0.5} }
      ]
    })json"));
    QVERIFY(result.ok);
    QVERIFY(result.warnings.isEmpty());

    const KeyMap::KeyMapNode *ctrlQ = result.keyMap.bindingForKey(Qt::Key_Q, Qt::ControlModifier);
    QVERIFY(ctrlQ);
    QCOMPARE(ctrlQ->data.click.keyNode.pos, QPointF(0.2, 0.2));

    // Ctrl 优先于 Shift；Q 没有 Shift 映射时不回落到它
    const KeyMap::KeyMapNode *ctrlShiftQ = result.keyMap.bindingForKey(Qt::Key_Q, Qt::ControlModifier | Qt::ShiftModifier);
    QVERIFY(ctrlShiftQ);
    QCOMPARE(ctrlShiftQ->data.click.keyNode.pos, QPointF(0.2, 0.2));

    // Q 无 Shift 映射，回落到普通键
    const KeyMap::KeyMapNode *shiftQ = result.keyMap.bindingForKey(Qt::Key_Q, Qt::ShiftModifier);
    QVERIFY(shiftQ);
    QCOMPARE(shiftQ->data.click.keyNode.pos, QPointF(0.1, 0.1));

    // Shift 优先于 Alt
    const KeyMap::KeyMapNode *shiftAltE = result.keyMap.bindingForKey(Qt::Key_E, Qt::ShiftModifier | Qt::AltModifier);
    QVERIFY(shiftAltE);
    QCOMPARE(shiftAltE->data.click.keyNode.pos, QPointF(0.3, 0.3));

    const KeyMap::KeyMapNode *altE = result.keyMap.bindingForKey(Qt::Key_E, Qt::AltModifier);
    QVERIFY(altE);
    QCOMPARE(altE->data.click.keyNode.pos, QPointF(0.4, 0.4));

    // 修饰键自身直接按普通键查找
    const KeyMap::KeyMapNode *controlKey = result.keyMap.bindingForKey(Qt::Key_Control, Qt::ControlModifier);
    QVERIFY(controlKey);
    QCOMPARE(controlKey->data.click.keyNode.pos, QPointF(0.5, 0.5));

    QVERIFY(!result.keyMap.bindingForKey(Qt::Key_A, Qt::NoModifier));
    QVERIFY(!result.keyMap.bindingForKey(Qt::Key_A, Qt::ControlModifier | Qt::ShiftModifier | Qt::AltModifier));
}

void KeyMapTest::mobaAndSteerWheelSettings()
{
    const KeyMap::ParseResult result = KeyMap::parse(QString::fromLatin1(R"json({
      "switchKey": "Key_Return",
      "keyMapNodes": [
        {
          "type": "KMT_STEER_WHEEL",
          "centerPos": {"x": 0.15, "y": 0.7},
          "scaleRatio": 0.7,
          "leftOffset": 0.04, "rightOffset": 0.04, "upOffset": 0.04, "downOffset": 0.04,
          "leftKey": "Key_Left", "rightKey": "Key_Right", "upKey": "Key_Up", "downKey": "Key_Down",
          "simulateWheel": false, "keepMove": true, "fixedStick": true
        },
        {
          "type": "KMT_MOBA_WHEEL",
          "key": "RightButton",
          "mouseControlMode": "toggle",
          "latchKey": "Key_A",
          "releaseKey": "Key_S",
          "directionCombineDelay": 120,
          "skillCancelKey": "BackButton",
          "skillCancelPos": {"x": 0.9, "y": 0.4},
          "speedRatio": 5,
          "characterCenterPos": {"x": 0.5, "y": 0.56},
          "wheelCenterPos": {"x": 0.14, "y": 0.75},
          "skillOffset": 0.75
        },
        {
          "type": "KMT_MOBA_ATTACK",
          "key": "LeftButton",
          "attackPos": {"x": 0.85, "y": 0.84},
          "minionPos": {"x": 0.78, "y": 0.91},
          "towerPos": {"x": 0.89, "y": 0.74},
          "directionKey": "Key_Space",
          "speedRatio": 3.6,
          "rate": 50
        }
      ]
    })json"));
    QVERIFY(result.ok);
    QVERIFY(result.warnings.isEmpty());

    const KeyMap::SteerWheelSettings *steerWheel = result.keyMap.steerWheel();
    QVERIFY(steerWheel);
    QCOMPARE(steerWheel->centerPos, QPointF(0.15, 0.7));
    QCOMPARE(steerWheel->scaleRatio, 0.7);
    QVERIFY(!steerWheel->simulateWheel);
    QVERIFY(steerWheel->keepMove);
    QVERIFY(steerWheel->fixedStick);

    const KeyMap::MobaWheelSettings *mobaWheel = result.keyMap.mobaWheel();
    QVERIFY(mobaWheel);
    QVERIFY(mobaWheel->mouseMode == KeyMap::MobaWheelMouseMode::Toggle);
    QCOMPARE(mobaWheel->skillOffset, 0.75);
    QCOMPARE(mobaWheel->speedRatio, 5.0);
    QCOMPARE(mobaWheel->centerPos, QPointF(0.5, 0.56));
    QCOMPARE(mobaWheel->wheelPos, QPointF(0.14, 0.75));
    QCOMPARE(mobaWheel->directionCombineDelayMs, 120);
    QVERIFY(mobaWheel->keyNode.type == KeyMap::AT_MOUSE);
    QCOMPARE(mobaWheel->keyNode.key, static_cast<int>(Qt::RightButton));
    QVERIFY(mobaWheel->cancelSkill.type == KeyMap::AT_MOUSE);
    QCOMPARE(mobaWheel->cancelSkill.key, static_cast<int>(Qt::BackButton));
    QVERIFY(mobaWheel->releaseKey.type == KeyMap::AT_KEY);
    QCOMPARE(mobaWheel->releaseKey.key, static_cast<int>(Qt::Key_S));
    QVERIFY(mobaWheel->latchKey.type == KeyMap::AT_KEY);
    QCOMPARE(mobaWheel->latchKey.key, static_cast<int>(Qt::Key_A));

    const KeyMap::MobaAttackSettings *mobaAttack = result.keyMap.mobaAttack();
    QVERIFY(mobaAttack);
    QCOMPARE(mobaAttack->attackPos, QPointF(0.85, 0.84));
    QCOMPARE(mobaAttack->rate, 50.0);
    QCOMPARE(mobaAttack->skillRatio, 3.6);
    QVERIFY(mobaAttack->directionKey.type == KeyMap::AT_KEY);
    QCOMPARE(mobaAttack->directionKey.key, static_cast<int>(Qt::Key_Space));
    QVERIFY(mobaAttack->keyNode.type == KeyMap::AT_MOUSE);
    QCOMPARE(mobaAttack->keyNode.key, static_cast<int>(Qt::LeftButton));

    const KeyMap::KeyMapNode *wheelByMouse = result.keyMap.nodeForMouseButton(Qt::RightButton);
    QVERIFY(wheelByMouse);
    QVERIFY(wheelByMouse->type == KeyMap::KMT_MOBA_WHEEL);
    const KeyMap::KeyMapNode *wheelByCancelMouse = result.keyMap.nodeForMouseButton(Qt::BackButton);
    QVERIFY(wheelByCancelMouse);
    QVERIFY(wheelByCancelMouse->type == KeyMap::KMT_MOBA_WHEEL);
    const KeyMap::KeyMapNode *wheelByReleaseKey = result.keyMap.bindingForKey(Qt::Key_S, Qt::NoModifier);
    QVERIFY(wheelByReleaseKey);
    QVERIFY(wheelByReleaseKey->type == KeyMap::KMT_MOBA_WHEEL);
    const KeyMap::KeyMapNode *wheelByLatchKey = result.keyMap.bindingForKey(Qt::Key_A, Qt::NoModifier);
    QVERIFY(wheelByLatchKey);
    QVERIFY(wheelByLatchKey->type == KeyMap::KMT_MOBA_WHEEL);

    const KeyMap::KeyMapNode *attackByMouse = result.keyMap.nodeForMouseButton(Qt::LeftButton);
    QVERIFY(attackByMouse);
    QVERIFY(attackByMouse->type == KeyMap::KMT_MOBA_ATTACK);

    const KeyMap::KeyMapNode *steerByKey = result.keyMap.bindingForKey(Qt::Key_Left, Qt::NoModifier);
    QVERIFY(steerByKey);
    QVERIFY(steerByKey->type == KeyMap::KMT_STEER_WHEEL);
}

void KeyMapTest::mobaSkillQuickCastCombo()
{
    const KeyMap::ParseResult result = KeyMap::parse(QString::fromLatin1(R"json({
      "switchKey": "Key_Return",
      "keyMapNodes": [
        { "type": "KMT_MOBA_SKILL", "key": "Key_Q", "pos": {"x": 0.7, "y": 0.8},
          "quickCastKey": "Key_Q", "quickCastModifier": "Key_Shift" },
        { "type": "KMT_MOBA_SKILL", "key": "Key_E", "pos": {"x": 0.8, "y": 0.7},
          "quickCastKey": "Key_Z", "quickCastModifier": ["Key_Control", "Key_Alt"] }
      ]
    })json"));
    QVERIFY2(result.ok, qPrintable(result.error));
    QVERIFY2(result.warnings.isEmpty(), qPrintable(result.warnings.join('\n')));

    const KeyMap::KeyMapNode *skill = result.keyMap.nodeForKey(Qt::Key_Q);
    QVERIFY(skill);
    QCOMPARE(skill->type, KeyMap::KMT_MOBA_SKILL);
    QCOMPARE(skill->data.mobaSkill.quickCastKeyNode.type, KeyMap::AT_KEY);
    QCOMPARE(skill->data.mobaSkill.quickCastKeyNode.key, static_cast<int>(Qt::Key_Q) + static_cast<int>(Qt::ShiftModifier));
    QCOMPARE(skill->data.mobaSkill.quickCastKeyNode.modifier, static_cast<int>(Qt::ShiftModifier));

    // 快速施法组合键要求修饰掩码精确匹配，Meta 等无关修饰位被忽略
    QVERIFY(!result.keyMap.quickCastNodeForKey(Qt::Key_Q, Qt::NoModifier));
    QVERIFY(result.keyMap.quickCastNodeForKey(Qt::Key_Q, Qt::ShiftModifier) == skill);
    QVERIFY(result.keyMap.quickCastNodeForKey(Qt::Key_Q, Qt::ShiftModifier | Qt::MetaModifier) == skill);
    QVERIFY(!result.keyMap.quickCastNodeForKey(Qt::Key_Q, Qt::ControlModifier | Qt::ShiftModifier));

    // 无修饰键的快速施法键只响应无修饰按下
    const KeyMap::KeyMapNode *multiModifier = result.keyMap.quickCastNodeForKey(
        Qt::Key_Z, Qt::ControlModifier | Qt::AltModifier);
    QVERIFY(multiModifier);
    QCOMPARE(multiModifier->data.mobaSkill.keyNode.key, static_cast<int>(Qt::Key_E));
    QVERIFY(!result.keyMap.quickCastNodeForKey(Qt::Key_Z, Qt::ControlModifier));
    QVERIFY(!result.keyMap.nodeForKey(Qt::Key_Z));

    // 非法/冲突配置只告警并忽略快速施法绑定，不影响基础技能节点
    const KeyMap::ParseResult invalid = KeyMap::parse(QString::fromLatin1(R"json({
      "switchKey": "Key_Return",
      "keyMapNodes": [
        { "type": "KMT_CLICK", "key": "Key_X", "pos": {"x": 0.1, "y": 0.1} },
        { "type": "KMT_MOBA_SKILL", "key": "Key_Q", "pos": {"x": 0.7, "y": 0.8},
          "quickCastKey": "LeftButton", "quickCastModifier": "Key_Shift" },
        { "type": "KMT_MOBA_SKILL", "key": "Key_W", "pos": {"x": 0.7, "y": 0.8},
          "quickCastKey": "Key_W" },
        { "type": "KMT_MOBA_SKILL", "key": "Key_E", "pos": {"x": 0.7, "y": 0.8},
          "quickCastKey": "Key_X" },
        { "type": "KMT_MOBA_SKILL", "key": "Key_R", "pos": {"x": 0.7, "y": 0.8},
          "quickCastKey": "Key_R", "quickCastModifier": "Key_F13" },
        { "type": "KMT_MOBA_SKILL", "key": "Key_T", "pos": {"x": 0.7, "y": 0.8},
          "quickCastModifier": "Key_Shift" }
      ]
    })json"));
    QVERIFY(invalid.ok);
    QVERIFY(!invalid.warnings.isEmpty());
    QVERIFY(invalid.keyMap.nodeForKey(Qt::Key_Q));
    QVERIFY(invalid.keyMap.nodeForKey(Qt::Key_W));
    QVERIFY(invalid.keyMap.nodeForKey(Qt::Key_E));
    QVERIFY(invalid.keyMap.nodeForKey(Qt::Key_R));
    QVERIFY(invalid.keyMap.nodeForKey(Qt::Key_T));
    QVERIFY(!invalid.keyMap.quickCastNodeForKey(Qt::Key_Q, Qt::ShiftModifier));
    QVERIFY(!invalid.keyMap.quickCastNodeForKey(Qt::Key_W, Qt::NoModifier));
    QVERIFY(!invalid.keyMap.quickCastNodeForKey(Qt::Key_X, Qt::NoModifier));
    QVERIFY(!invalid.keyMap.quickCastNodeForKey(Qt::Key_R, Qt::NoModifier));
    QVERIFY(!invalid.keyMap.quickCastNodeForKey(Qt::Key_T, Qt::ShiftModifier));
}

void KeyMapTest::mobaWheelCancelSkillRoutesByKey()
{
    // 回归：轮盘键为鼠标时，键盘取消施法键也必须进键盘反向索引
    const KeyMap::ParseResult result = KeyMap::parse(QString::fromLatin1(R"json({
      "switchKey": "Key_Return",
      "keyMapNodes": [
        {
          "type": "KMT_MOBA_WHEEL",
          "key": "RightButton",
          "speedRatio": 5,
          "characterCenterPos": {"x": 0.5, "y": 0.5},
          "wheelCenterPos": {"x": 0.2, "y": 0.75},
          "skillOffset": 1,
          "skillCancelKey": "Key_Space",
          "skillCancelPos": {"x": 0.9, "y": 0.4}
        }
      ]
    })json"));
    QVERIFY(result.ok);
    QVERIFY(result.warnings.isEmpty());

    const KeyMap::KeyMapNode *wheelByCancelKey = result.keyMap.bindingForKey(Qt::Key_Space, Qt::NoModifier);
    QVERIFY(wheelByCancelKey);
    QVERIFY(wheelByCancelKey->type == KeyMap::KMT_MOBA_WHEEL);

    // Hold 模式（缺省）不注册 releaseKey / latchKey
    QVERIFY(!result.keyMap.bindingForKey(Qt::Key_A, Qt::NoModifier));
}

void KeyMapTest::scriptMetadataMobaAndPackages()
{
    // 完整脚本：顶层 moba 与 packages 数组（packages 只读元数据，不影响键位解析）
    {
        const KeyMap::ParseResult result = KeyMap::parse(QString::fromLatin1(R"json({
          "moba": true,
          "packages": ["com.tencent.lolm", "com.riotgames.league.wildrift"],
          "switchKey": "Key_Return",
          "keyMapNodes": [
            { "type": "KMT_CLICK", "key": "Key_A", "pos": {"x": 0.1, "y": 0.2} }
          ]
        })json"));
        QVERIFY(result.ok);
        QVERIFY(result.keyMap.moba());
        QCOMPARE(result.keyMap.packages(), QStringList({ QStringLiteral("com.tencent.lolm"), QStringLiteral("com.riotgames.league.wildrift") }));
    }

    // packages 兼容单个字符串
    {
        const KeyMap::ParseResult result = KeyMap::parse(QString::fromLatin1(R"json({
          "packages": "com.single.game",
          "switchKey": "Key_Return",
          "keyMapNodes": [
            { "type": "KMT_CLICK", "key": "Key_A", "pos": {"x": 0.1, "y": 0.2} }
          ]
        })json"));
        QVERIFY(result.ok);
        QCOMPARE(result.keyMap.packages(), QStringList({ QStringLiteral("com.single.game") }));
        QVERIFY(!result.keyMap.moba());
    }

    // 没有 moba 标记但含 MOBA 节点：统一判定仍为 MOBA
    {
        const KeyMap::ParseResult result = KeyMap::parse(QString::fromLatin1(R"json({
          "switchKey": "Key_Return",
          "keyMapNodes": [
            {
              "type": "KMT_MOBA_WHEEL",
              "key": "RightButton",
              "speedRatio": 5,
              "characterCenterPos": {"x": 0.5, "y": 0.5},
              "wheelCenterPos": {"x": 0.2, "y": 0.75},
              "skillOffset": 1,
              "skillCancelKey": "Key_Space",
              "skillCancelPos": {"x": 0.9, "y": 0.4}
            }
          ]
        })json"));
        QVERIFY(result.ok);
        QVERIFY(result.keyMap.moba());
        QVERIFY(result.keyMap.packages().isEmpty());
    }

    // 普通脚本：非 MOBA、无 packages
    {
        const KeyMap::ParseResult result = KeyMap::parse(QString::fromLatin1(kClickScript));
        QVERIFY(result.ok);
        QVERIFY(!result.keyMap.moba());
        QVERIFY(result.keyMap.packages().isEmpty());
    }

    // 轻量元数据入口：不要求完整键位结构、不解析节点
    {
        const KeyMap::ScriptMetadata metadata = KeyMap::parseMetadata(QString::fromLatin1(R"json({
          "moba": true,
          "packages": ["com.a", 42, "com.b"]
        })json"));
        QVERIFY(metadata.moba);
        QCOMPARE(metadata.packages, QStringList({ QStringLiteral("com.a"), QStringLiteral("com.b") }));
    }
    {
        const KeyMap::ScriptMetadata metadata = KeyMap::parseMetadata(QStringLiteral("{not json"));
        QVERIFY(!metadata.moba);
        QVERIFY(metadata.packages.isEmpty());
    }
    {
        const KeyMap::ScriptMetadata metadata = KeyMap::parseMetadata(QStringLiteral("[]"));
        QVERIFY(!metadata.moba);
        QVERIFY(metadata.packages.isEmpty());
    }
}

void KeyMapTest::repositoryScriptsParse()
{
    QDir keymapDir(QStringLiteral(QSCRCPY_KEYMAP_DIR));
    QVERIFY2(keymapDir.exists(), qPrintable(keymapDir.absolutePath()));

    const QFileInfoList files = keymapDir.entryInfoList(QStringList() << QStringLiteral("*.json"), QDir::Files, QDir::Name);
    QVERIFY(!files.isEmpty());

    for (const QFileInfo &info : files) {
        QFile file(info.absoluteFilePath());
        QVERIFY2(file.open(QIODevice::ReadOnly), qPrintable(info.absoluteFilePath()));
        const QString json = QString::fromUtf8(file.readAll());
        const KeyMap::ParseResult result = KeyMap::parse(json);
        QVERIFY2(result.ok, qPrintable(info.fileName() + QStringLiteral(": ") + result.error));
        QVERIFY2(result.keyMap.switchKey().key != static_cast<int>(Qt::Key_unknown), qPrintable(info.fileName()));

        int nodeCount = 0;
        for (int type = 0; type <= static_cast<int>(KeyMap::KMT_MOBA_ATTACK); ++type) {
            nodeCount += result.keyMap.nodesOfType(static_cast<KeyMap::KeyMapType>(type)).size();
        }
        QVERIFY2(nodeCount > 0, qPrintable(info.fileName()));
    }
}

QTEST_GUILESS_MAIN(KeyMapTest)

#include "tst_keymap.moc"
