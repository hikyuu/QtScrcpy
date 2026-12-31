#include <QtTest/QtTest>

#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>

#include "keymap.h"
#include "keymapdocument.h"

namespace
{

const char *kSampleScript = R"json({
  "moba": true,
  "cursor": "lol",
  "packages": ["com.example.game"],
  "old-switchKey": "Key_QuoteLeft",
  "switchKey": "Key_QuoteLeft",
  "mouseMoveMap": {
    "referenceSize": {"x": 3096, "y": 2064},
    "startPos": {"x": 0.5, "y": 0.5},
    "speedRatioX": 3.25,
    "speedRatioY": 1.25
  },
  "keyMapNodes": [
    { "comment": "技能1", "type": "KMT_CLICK", "key": "Key_Q",
      "pos": {"x": 0.7, "y": 0.8}, "switchMap": false, "customField": "keep-me" },
    { "comment": "技能2", "type": "KMT_MOBA_SKILL", "key": "Key_W",
      "pos": {"x": 0.75, "y": 0.78}, "speedRatio": 3.3 }
  ]
})json";

} // namespace

class KeyMapDocumentTest : public QObject
{
    Q_OBJECT
private slots:
    void loadPreservesUnknownFields();
    void editNodeAndSwitchKey();
    void mouseMoveMapRoundTrip();
    void addAllDefaultNodeTypesValidate();
    void removeNode();
    void invalidScriptRejectedWithoutOverwriting();
    void saveWritesParseableJsonPreservingExtraFields();
    void capturedKeyNames();
};

void KeyMapDocumentTest::loadPreservesUnknownFields()
{
    KeyMapDocument doc;
    QString error;
    QVERIFY(doc.loadJson(QString::fromUtf8(kSampleScript), &error));
    QVERIFY(error.isEmpty());
    QCOMPARE(doc.nodeCount(), 2);
    QCOMPARE(doc.root().value(QStringLiteral("old-switchKey")).toString(), QStringLiteral("Key_QuoteLeft"));
    QCOMPARE(doc.mouseMoveMap().value(QStringLiteral("referenceSize")).toObject()
                 .value(QStringLiteral("x")).toInt(),
             3096);
    QCOMPARE(doc.node(0).value(QStringLiteral("customField")).toString(), QStringLiteral("keep-me"));
    QVERIFY(doc.validate().isEmpty());
}

void KeyMapDocumentTest::editNodeAndSwitchKey()
{
    KeyMapDocument doc;
    QVERIFY(doc.loadJson(QString::fromUtf8(kSampleScript)));
    QJsonObject node = doc.node(0);
    KeyMapDocument::setPos(node, QStringLiteral("pos"), QPointF(0.25, 0.75));
    KeyMapDocument::setKey(node, QStringLiteral("key"), QStringLiteral("Key_E"));
    doc.setNode(0, node);
    doc.setSwitchKey(QStringLiteral("Key_Return"));
    QVERIFY(doc.validate().isEmpty());

    const KeyMap::ParseResult result = KeyMap::parse(doc.toJson());
    QVERIFY(result.ok);
    QVERIFY(result.warnings.isEmpty());
    const KeyMap::KeyMapNode *click = result.keyMap.nodeForKey(Qt::Key_E);
    QVERIFY(click);
    QCOMPARE(click->data.click.keyNode.pos, QPointF(0.25, 0.75));
    QCOMPARE(result.keyMap.switchKey().key, static_cast<int>(Qt::Key_Return));
    QVERIFY(!result.keyMap.nodeForKey(Qt::Key_Q));
}

void KeyMapDocumentTest::mouseMoveMapRoundTrip()
{
    KeyMapDocument doc;
    QVERIFY(doc.loadJson(QString::fromUtf8(kSampleScript)));
    QJsonObject mm = doc.mouseMoveMap();
    mm.insert(QStringLiteral("startPos"), KeyMapDocument::makePos(QPointF(0.4, 0.3)));
    mm.insert(QStringLiteral("speedRatioX"), 2.5);
    doc.setMouseMoveMap(mm);
    QVERIFY(doc.validate().isEmpty());
    const KeyMap::ParseResult result = KeyMap::parse(doc.toJson());
    QVERIFY(result.ok);
    QVERIFY(result.keyMap.mouseMove());
    QCOMPARE(result.keyMap.mouseMove()->startPos, QPointF(0.4, 0.3));
    QCOMPARE(result.keyMap.mouseMove()->speedRatio, QPointF(2.5, 1.25));
}

void KeyMapDocumentTest::addAllDefaultNodeTypesValidate()
{
    const QStringList types = KeyMapDocument::nodeTypeNames();
    QVERIFY(!types.isEmpty());
    for (int i = 0; i < types.size(); ++i) {
        KeyMapDocument doc;
        QVERIFY(doc.loadJson(QString::fromUtf8(kSampleScript)));
        const int before = doc.nodeCount();
        const int index = doc.addNode(types.at(i));
        QCOMPARE(index, before);
        QCOMPARE(doc.nodeCount(), before + 1);
        const QString error = doc.validate();
        if (!error.isEmpty()) {
            QFAIL(qPrintable(QStringLiteral("type %1 invalid: %2").arg(types.at(i), error)));
        }
    }
}

void KeyMapDocumentTest::removeNode()
{
    KeyMapDocument doc;
    QVERIFY(doc.loadJson(QString::fromUtf8(kSampleScript)));
    doc.removeNode(0);
    QCOMPARE(doc.nodeCount(), 1);
    QCOMPARE(doc.node(0).value(QStringLiteral("comment")).toString(), QStringLiteral("技能2"));
    QVERIFY(doc.validate().isEmpty());
    doc.removeNode(5);
    QCOMPARE(doc.nodeCount(), 1);
}

void KeyMapDocumentTest::invalidScriptRejectedWithoutOverwriting()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath(QStringLiteral("script.json"));
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write(kSampleScript);
    file.close();

    KeyMapDocument doc;
    QVERIFY(doc.loadJson(QString::fromUtf8(kSampleScript)));
    doc.setSwitchKey(QStringLiteral("NotAKey"));
    QVERIFY(!doc.validate().isEmpty());
    QString error;
    QVERIFY(!doc.saveFile(path, &error));
    QVERIFY(!error.isEmpty());

    QFile check(path);
    QVERIFY(check.open(QIODevice::ReadOnly));
    const QByteArray content = check.readAll();
    QVERIFY(content.contains("Key_QuoteLeft"));
    QVERIFY(!content.contains("NotAKey"));
}

void KeyMapDocumentTest::saveWritesParseableJsonPreservingExtraFields()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath(QStringLiteral("out.json"));

    KeyMapDocument doc;
    QVERIFY(doc.loadJson(QString::fromUtf8(kSampleScript)));
    QJsonObject node = doc.node(0);
    node.insert(QStringLiteral("comment"), QStringLiteral("改名"));
    doc.setNode(0, node);
    QString error;
    QVERIFY2(doc.saveFile(path, &error), qPrintable(error));

    KeyMapDocument reloaded;
    QVERIFY2(reloaded.loadFile(path, &error), qPrintable(error));
    QVERIFY(reloaded.validate().isEmpty());
    QCOMPARE(reloaded.node(0).value(QStringLiteral("comment")).toString(), QStringLiteral("改名"));
    QCOMPARE(reloaded.node(0).value(QStringLiteral("customField")).toString(), QStringLiteral("keep-me"));
    QCOMPARE(reloaded.root().value(QStringLiteral("old-switchKey")).toString(), QStringLiteral("Key_QuoteLeft"));
    QVERIFY(reloaded.root().value(QStringLiteral("moba")).toBool());

    const KeyMap::ParseResult result = KeyMap::parse(reloaded.toJson());
    QVERIFY(result.ok);
    QVERIFY(result.warnings.isEmpty());
}

void KeyMapDocumentTest::capturedKeyNames()
{
    QCOMPARE(KeyMapDocument::capturedKeyName(Qt::Key_A), QStringLiteral("Key_A"));
    QCOMPARE(KeyMapDocument::capturedKeyName(Qt::Key_Space), QStringLiteral("Key_Space"));
    QCOMPARE(KeyMapDocument::capturedMouseName(Qt::LeftButton), QStringLiteral("LeftButton"));
    QCOMPARE(KeyMapDocument::capturedMouseName(Qt::RightButton), QStringLiteral("RightButton"));
    QCOMPARE(KeyMapDocument::capturedKeyName(Qt::Key_unknown), QString());
}

QTEST_GUILESS_MAIN(KeyMapDocumentTest)
#include "tst_keymapdocument.moc"
