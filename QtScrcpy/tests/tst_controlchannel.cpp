#include <QtTest/QtTest>

#include <QElapsedTimer>
#include <QTcpServer>
#include <QTcpSocket>
#include <memory>

#include "controlmsg.h"
#include "controller.h"

namespace
{

ControlMsg *makeTouch(quint64 id,
                      AndroidMotioneventAction action,
                      int x,
                      int y,
                      AndroidMotioneventButtons buttons = static_cast<AndroidMotioneventButtons>(0))
{
    auto *msg = new ControlMsg(ControlMsg::CMT_INJECT_TOUCH);
    msg->setInjectTouchMsgData(id, action, static_cast<AndroidMotioneventButtons>(0), buttons,
                               QRect(x, y, 100, 200), action == AMOTION_EVENT_ACTION_DOWN ? 1.0f : 0.0f);
    return msg;
}

ControlMsg *makeKey(AndroidKeyeventAction action, AndroidKeycode keycode)
{
    auto *msg = new ControlMsg(ControlMsg::CMT_INJECT_KEYCODE);
    msg->setInjectKeycodeMsgData(action, keycode, 0, AMETA_NONE);
    return msg;
}

} // namespace

class ControlChannelTest : public QObject
{
    Q_OBJECT
private slots:
    void init();
    void cleanup();
    void coalescesTrailingTouchMovesForSamePointer();
    void keepsDifferentPointersAndActions();
    void batchesQueuedMessagesInOrder();

private:
    QByteArray postAndRead(const QVector<ControlMsg *> &messages);
    QByteArray readExpected(int expectedSize);

    QTcpServer m_server;
    QTcpSocket m_client;
    std::unique_ptr<ControlChannel> m_channel;
};

void ControlChannelTest::init()
{
    QVERIFY2(m_server.listen(QHostAddress::LocalHost, 0), qPrintable(m_server.errorString()));
    m_client.connectToHost(QHostAddress::LocalHost, m_server.serverPort());
    QVERIFY(m_client.waitForConnected(1000));
    QVERIFY(m_server.waitForNewConnection(1000));
    QTcpSocket *peer = m_server.nextPendingConnection();
    QVERIFY(peer != nullptr);
    m_channel.reset(new ControlChannel(nullptr));
    m_channel->adoptSocket(peer);
}

void ControlChannelTest::cleanup()
{
    m_channel.reset();
    if (m_client.state() != QAbstractSocket::UnconnectedState) {
        m_client.disconnectFromHost();
    }
    m_server.close();
}

QByteArray ControlChannelTest::readExpected(int expectedSize)
{
    QByteArray data;
    QElapsedTimer timer;
    timer.start();
    while (data.size() < expectedSize && timer.elapsed() < 2000) {
        if (m_client.bytesAvailable() == 0) {
            m_client.waitForReadyRead(50);
        }
        data.append(m_client.readAll());
    }
    return data;
}

QByteArray ControlChannelTest::postAndRead(const QVector<ControlMsg *> &messages)
{
    QByteArray expected;
    for (ControlMsg *msg : messages) {
        if (!msg) {
            continue;
        }
        expected.append(msg->serializeData());
        m_channel->post(msg);
    }
    m_channel->drainQueue();
    QByteArray received = readExpected(expected.size());
    QTest::qWait(20);
    received.append(m_client.readAll());
    return received;
}

void ControlChannelTest::coalescesTrailingTouchMovesForSamePointer()
{
    ControlMsg *key = makeKey(AKEY_EVENT_ACTION_DOWN, AKEYCODE_A);
    ControlMsg *older = makeTouch(0, AMOTION_EVENT_ACTION_MOVE, 10, 20);
    ControlMsg *newer = makeTouch(0, AMOTION_EVENT_ACTION_MOVE, 30, 40);

    const QByteArray expected = key->serializeData() + newer->serializeData();
    const QByteArray received = postAndRead(QVector<ControlMsg *>{ key, older, newer });
    QCOMPARE(received, expected);
}

void ControlChannelTest::keepsDifferentPointersAndActions()
{
    ControlMsg *move0 = makeTouch(0, AMOTION_EVENT_ACTION_MOVE, 10, 20);
    ControlMsg *move1 = makeTouch(1, AMOTION_EVENT_ACTION_MOVE, 30, 40);
    ControlMsg *up0 = makeTouch(0, AMOTION_EVENT_ACTION_UP, 30, 40);

    const QByteArray expected = move0->serializeData() + move1->serializeData() + up0->serializeData();
    const QByteArray received = postAndRead(QVector<ControlMsg *>{ move0, move1, up0 });
    QCOMPARE(received, expected);

    // 不同按键状态不合并
    ControlMsg *movePlain = makeTouch(2, AMOTION_EVENT_ACTION_MOVE, 11, 22);
    ControlMsg *moveWithButton = makeTouch(2, AMOTION_EVENT_ACTION_MOVE, 33, 44,
                                           static_cast<AndroidMotioneventButtons>(1));
    const QByteArray expectedButtons = movePlain->serializeData() + moveWithButton->serializeData();
    const QByteArray receivedButtons = postAndRead(QVector<ControlMsg *>{ movePlain, moveWithButton });
    QCOMPARE(receivedButtons, expectedButtons);
}

void ControlChannelTest::batchesQueuedMessagesInOrder()
{
    ControlMsg *keyDown = makeKey(AKEY_EVENT_ACTION_DOWN, AKEYCODE_W);
    ControlMsg *keyUp = makeKey(AKEY_EVENT_ACTION_UP, AKEYCODE_W);
    ControlMsg *down = makeTouch(0, AMOTION_EVENT_ACTION_DOWN, 20, 30);
    ControlMsg *move = makeTouch(0, AMOTION_EVENT_ACTION_MOVE, 25, 35);
    ControlMsg *up = makeTouch(0, AMOTION_EVENT_ACTION_UP, 25, 35);

    const QByteArray expected = keyDown->serializeData() + keyUp->serializeData() + down->serializeData()
                                + move->serializeData() + up->serializeData();
    const QByteArray received = postAndRead(QVector<ControlMsg *>{ keyDown, keyUp, down, move, up });
    QCOMPARE(received, expected);
}

QTEST_MAIN(ControlChannelTest)
#include "tst_controlchannel.moc"
