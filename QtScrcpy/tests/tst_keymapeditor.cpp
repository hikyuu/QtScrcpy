#include <QtTest/QtTest>

#include <QApplication>
#include <QListWidget>
#include <QMouseEvent>
#include <QPushButton>
#include <QTemporaryDir>

#include "keymap.h"
#include "keymapdocument.h"
#include "keymapeditor.h"

namespace {

QPushButton *findButton(QWidget *root, const QString &text)
{
    const QList<QPushButton *> buttons = root->findChildren<QPushButton *>();
    for (int i = 0; i < buttons.size(); ++i) {
        if (buttons.at(i)->text() == text) {
            return buttons.at(i);
        }
    }
    return nullptr;
}

QString allNodeTypesScript()
{
    KeyMapDocument doc;
    doc.loadJson(QStringLiteral("{\"switchKey\":\"Key_QuoteLeft\",\"keyMapNodes\":[]}"));
    const QStringList types = KeyMapDocument::nodeTypeNames();
    for (int i = 0; i < types.size(); ++i) {
        doc.addNode(types.at(i));
    }
    return doc.toJson();
}

} // namespace

class KeyMapEditorTest : public QObject
{
    Q_OBJECT
private slots:
    void smokeCreateSelectEveryTypeAndSave();
    void addAndSaveNode();
    void collapsePanelShrinksGeometry();
    void clickInsideLargeCircleSelectsAndDrags();
    void overlappingClickCyclesCandidatesAndAltClick();
    void smallMoveBelowThresholdDoesNotDrag();
};

void KeyMapEditorTest::smokeCreateSelectEveryTypeAndSave()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath(QStringLiteral("all.json"));
    const QString script = allNodeTypesScript();
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write(script.toUtf8());
    file.close();

    KeyMapEditorOverlay overlay(nullptr, path, script);
    overlay.resize(1000, 700);
    overlay.setVideoRect(QRect(10, 10, 600, 680));
    overlay.show();
    QCoreApplication::processEvents();

    QListWidget *list = overlay.findChild<QListWidget *>();
    QVERIFY(list);
    QCOMPARE(list->count(), KeyMapDocument::nodeTypeNames().size() + 1);

    // 逐个选中（含全局设置），确保每种类型的属性表单都能构建与绘制
    for (int row = 0; row < list->count(); ++row) {
        const QRect rect = list->visualItemRect(list->item(row));
        QTest::mouseClick(list->viewport(), Qt::LeftButton, Qt::NoModifier, rect.center());
        QCoreApplication::processEvents();
        overlay.grab();
    }

    QPushButton *saveButton = findButton(&overlay, QStringLiteral("保存"));
    QVERIFY(saveButton);
    QTest::mouseClick(saveButton, Qt::LeftButton);
    QCoreApplication::processEvents();

    KeyMapDocument saved;
    QString error;
    QVERIFY2(saved.loadFile(path, &error), qPrintable(error));
    QCOMPARE(saved.nodeCount(), KeyMapDocument::nodeTypeNames().size());
    QVERIFY2(saved.validate().isEmpty(), qPrintable(saved.validate()));
    QVERIFY(!overlay.isDirty());
}

void KeyMapEditorTest::addAndSaveNode()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath(QStringLiteral("add.json"));
    const QString script = QStringLiteral(
        "{\"switchKey\":\"Key_QuoteLeft\",\"keyMapNodes\":["
        "{\"comment\":\"旧节点\",\"type\":\"KMT_CLICK\",\"key\":\"Key_A\",\"pos\":{\"x\":0.5,\"y\":0.5}}]}");
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write(script.toUtf8());
    file.close();

    KeyMapEditorOverlay overlay(nullptr, path, script);
    overlay.resize(900, 600);
    overlay.setVideoRect(QRect(0, 0, 560, 600));
    overlay.show();
    QCoreApplication::processEvents();

    QListWidget *list = overlay.findChild<QListWidget *>();
    QVERIFY(list);
    QCOMPARE(list->count(), 2);

    QPushButton *addButton = findButton(&overlay, QStringLiteral("添加"));
    QVERIFY(addButton);
    QTest::mouseClick(addButton, Qt::LeftButton);
    QCoreApplication::processEvents();
    QCOMPARE(list->count(), 3);

    QPushButton *saveButton = findButton(&overlay, QStringLiteral("保存"));
    QVERIFY(saveButton);
    QTest::mouseClick(saveButton, Qt::LeftButton);
    QCoreApplication::processEvents();

    KeyMapDocument saved;
    QString error;
    QVERIFY2(saved.loadFile(path, &error), qPrintable(error));
    QCOMPARE(saved.nodeCount(), 2);
    QVERIFY2(saved.validate().isEmpty(), qPrintable(saved.validate()));
    QCOMPARE(saved.node(0).value(QStringLiteral("comment")).toString(), QStringLiteral("旧节点"));
}

void KeyMapEditorTest::collapsePanelShrinksGeometry()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath(QStringLiteral("collapse.json"));
    const QString script = QStringLiteral(
        "{\"switchKey\":\"Key_QuoteLeft\",\"keyMapNodes\":["
        "{\"comment\":\"节点\",\"type\":\"KMT_CLICK\",\"key\":\"Key_A\",\"pos\":{\"x\":0.5,\"y\":0.5}}]}");
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write(script.toUtf8());
    file.close();

    KeyMapEditorOverlay overlay(nullptr, path, script);
    overlay.resize(900, 600);
    overlay.setVideoRect(QRect(0, 0, 560, 600));
    overlay.show();
    QCoreApplication::processEvents();

    QWidget *panel = overlay.findChild<QWidget *>(QStringLiteral("KeyMapEditorPanel"));
    QVERIFY(panel);
    QVERIFY(panel->height() > 48);

    QPushButton *collapseButton = findButton(&overlay, QStringLiteral("收起"));
    QVERIFY(collapseButton);
    QTest::mouseClick(collapseButton, Qt::LeftButton);
    QCoreApplication::processEvents();
    QCOMPARE(panel->height(), 48);

    QPushButton *expandButton = findButton(&overlay, QStringLiteral("展开"));
    QVERIFY(expandButton);
    QTest::mouseClick(expandButton, Qt::LeftButton);
    QCoreApplication::processEvents();
    QVERIFY(panel->height() > 48);
}

void KeyMapEditorTest::clickInsideLargeCircleSelectsAndDrags()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath(QStringLiteral("hit.json"));
    const QString script = QStringLiteral(
        "{\"switchKey\":\"Key_QuoteLeft\",\"keyMapNodes\":["
        "{\"comment\":\"节点0\",\"type\":\"KMT_CLICK\",\"key\":\"Key_A\",\"pos\":{\"x\":0.2,\"y\":0.2}},"
        "{\"comment\":\"节点1\",\"type\":\"KMT_CLICK\",\"key\":\"Key_B\",\"pos\":{\"x\":0.5,\"y\":0.5},\"radius\":0.05}]}");
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write(script.toUtf8());
    file.close();

    KeyMapEditorOverlay overlay(nullptr, path, script);
    overlay.resize(900, 600);
    overlay.setVideoRect(QRect(0, 0, 600, 600));
    overlay.show();
    QCoreApplication::processEvents();

    QListWidget *list = overlay.findChild<QListWidget *>();
    QVERIFY(list);
    QCOMPARE(list->currentRow(), 1);

    // 半径 0.05 * 600 = 30px，在距圆心 24px 处点击（旧逻辑 14px 命中半径选不中）
    QTest::mousePress(&overlay, Qt::LeftButton, Qt::NoModifier, QPoint(324, 300));
    QCoreApplication::processEvents();
    QCOMPARE(list->currentRow(), 2);

    // 按住大圆内任意位置拖动，节点跟随移动
    QMouseEvent moveEvent(QEvent::MouseMove, QPointF(384, 300), Qt::NoButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(&overlay, &moveEvent);
    QCoreApplication::processEvents();
    overlay.grab(); // 拖拽预览渲染路径
    QTest::mouseRelease(&overlay, Qt::LeftButton, Qt::NoModifier, QPoint(384, 300));
    QCoreApplication::processEvents();
    overlay.grab();

    QPushButton *saveButton = findButton(&overlay, QStringLiteral("保存"));
    QVERIFY(saveButton);
    QTest::mouseClick(saveButton, Qt::LeftButton);
    QCoreApplication::processEvents();

    KeyMapDocument saved;
    QString error;
    QVERIFY2(saved.loadFile(path, &error), qPrintable(error));
    const QJsonObject moved = saved.node(1);
    QVERIFY2(KeyMapDocument::hasPos(moved, QStringLiteral("pos")), "pos missing");
    const QPointF pos = KeyMapDocument::pos(moved, QStringLiteral("pos"));
    QVERIFY2(qAbs(pos.x() - 0.6) < 0.001, qPrintable(QString::number(pos.x())));
    QVERIFY2(qAbs(pos.y() - 0.5) < 0.001, qPrintable(QString::number(pos.y())));
    QCOMPARE(saved.node(0).value(QStringLiteral("comment")).toString(), QStringLiteral("节点0"));
}

void KeyMapEditorTest::overlappingClickCyclesCandidatesAndAltClick()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath(QStringLiteral("overlap.json"));
    const QString script = QStringLiteral(
        "{\"switchKey\":\"Key_QuoteLeft\",\"keyMapNodes\":["
        "{\"comment\":\"大圆\",\"type\":\"KMT_CLICK\",\"key\":\"Key_A\",\"pos\":{\"x\":0.5,\"y\":0.5},\"radius\":0.08},"
        "{\"comment\":\"小圆\",\"type\":\"KMT_CLICK\",\"key\":\"Key_B\",\"pos\":{\"x\":0.5,\"y\":0.5},\"radius\":0.03}]}");
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write(script.toUtf8());
    file.close();

    KeyMapEditorOverlay overlay(nullptr, path, script);
    overlay.resize(900, 600);
    overlay.setVideoRect(QRect(0, 0, 600, 600));
    overlay.show();
    QCoreApplication::processEvents();

    QListWidget *list = overlay.findChild<QListWidget *>();
    QVERIFY(list);
    QCOMPARE(list->currentRow(), 1);

    // 首次点击选中已选节点（大圆）
    QTest::mouseClick(&overlay, Qt::LeftButton, Qt::NoModifier, QPoint(300, 300));
    QCoreApplication::processEvents();
    QCOMPARE(list->currentRow(), 1);
    // 同位置再次点击：切到小圆
    QTest::mouseClick(&overlay, Qt::LeftButton, Qt::NoModifier, QPoint(300, 300));
    QCoreApplication::processEvents();
    QCOMPARE(list->currentRow(), 2);
    // 第三次点击：循环回大圆
    QTest::mouseClick(&overlay, Qt::LeftButton, Qt::NoModifier, QPoint(300, 300));
    QCoreApplication::processEvents();
    QCOMPARE(list->currentRow(), 1);

    // 点击空白消除循环状态，再点击列表选中大圆；Alt+点击应切到下一个候选
    QTest::mouseClick(&overlay, Qt::LeftButton, Qt::NoModifier, QPoint(50, 50));
    QCoreApplication::processEvents();
    const QRect itemRect = list->visualItemRect(list->item(1));
    QTest::mouseClick(list->viewport(), Qt::LeftButton, Qt::NoModifier, itemRect.center());
    QCoreApplication::processEvents();
    QCOMPARE(list->currentRow(), 1);
    QTest::mouseClick(&overlay, Qt::LeftButton, Qt::AltModifier, QPoint(300, 300));
    QCoreApplication::processEvents();
    QCOMPARE(list->currentRow(), 2);
}

void KeyMapEditorTest::smallMoveBelowThresholdDoesNotDrag()
{
    QTemporaryDir dir;
    QVERIFY(dir.isValid());
    const QString path = dir.filePath(QStringLiteral("threshold.json"));
    const QString script = QStringLiteral(
        "{\"switchKey\":\"Key_QuoteLeft\",\"keyMapNodes\":["
        "{\"comment\":\"节点\",\"type\":\"KMT_CLICK\",\"key\":\"Key_A\",\"pos\":{\"x\":0.5,\"y\":0.5},\"radius\":0.05}]}");
    QFile file(path);
    QVERIFY(file.open(QIODevice::WriteOnly));
    file.write(script.toUtf8());
    file.close();

    KeyMapEditorOverlay overlay(nullptr, path, script);
    overlay.resize(900, 600);
    overlay.setVideoRect(QRect(0, 0, 600, 600));
    overlay.show();
    QCoreApplication::processEvents();

    QTest::mousePress(&overlay, Qt::LeftButton, Qt::NoModifier, QPoint(300, 300));
    QMouseEvent moveEvent(QEvent::MouseMove, QPointF(302, 300), Qt::NoButton, Qt::LeftButton, Qt::NoModifier);
    QApplication::sendEvent(&overlay, &moveEvent);
    QTest::mouseRelease(&overlay, Qt::LeftButton, Qt::NoModifier, QPoint(302, 300));
    QCoreApplication::processEvents();

    QPushButton *saveButton = findButton(&overlay, QStringLiteral("保存"));
    QVERIFY(saveButton);
    QTest::mouseClick(saveButton, Qt::LeftButton);
    QCoreApplication::processEvents();

    KeyMapDocument saved;
    QString error;
    QVERIFY2(saved.loadFile(path, &error), qPrintable(error));
    const QPointF pos = KeyMapDocument::pos(saved.node(0), QStringLiteral("pos"));
    QVERIFY2(qAbs(pos.x() - 0.5) < 0.001, qPrintable(QString::number(pos.x())));
}

QTEST_MAIN(KeyMapEditorTest)
#include "tst_keymapeditor.moc"
