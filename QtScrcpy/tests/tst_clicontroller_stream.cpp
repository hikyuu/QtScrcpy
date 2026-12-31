#include <QtTest/QtTest>

#include <QJsonArray>
#include <QJsonObject>
#include <QMap>
#include <QPair>
#include <QSet>
#include <QSize>
#include <QStringList>
#include <QVector>

#include "clicommands.h"
#include "clicontroller.h"
#include "cliseams.h"
#include "cliuiadapter.h"
#include "deviceruntime.h"
#include "tst_clicontroller_fixtures.h"

class CliControllerStreamTest : public QObject
{
    Q_OBJECT

private slots:
    void init();
    void cleanup();

    void startWaitRepliesOnDeviceConnected();
    void startFailureAndDisconnectResponses();
    void startNoWaitRepliesImmediately();
    void startTimeoutCancelsAndReplies();
    void startRejectsRegisteredDevice();
    void stopRepliesAndReportsNotConnected();
};

void CliControllerStreamTest::init()
{
    CliDeviceRuntime::instance().clearAll();
}

void CliControllerStreamTest::cleanup()
{
    CliDeviceRuntime::instance().clearAll();
}

void CliControllerStreamTest::startWaitRepliesOnDeviceConnected()
{
    TestRig rig;
    rig.ui.base.maxSize = 1080;
    rig.ui.base.bitRate = 8000000;
    rig.ui.base.maxFps = 30;
    rig.ui.base.codecName = "base-codec";
    rig.create();

    QVERIFY(rig.transport.deliverArgv(5, 40,
                                      QStringList() << "start" << "dev1" << "--max-size" << "720"
                                                    << "--codec-name" << "cli-codec"));
    QCOMPARE(rig.devices.connectCalls.size(), 1);
    const qsc::DeviceParams params = rig.devices.connectCalls.at(0);
    QCOMPARE(params.serial, QString("dev1"));
    QCOMPARE(static_cast<int>(params.maxSize), 720);
    QCOMPARE(params.codecName, QString("cli-codec"));
    QCOMPARE(params.bitRate, static_cast<quint32>(8000000)); // 未指定项沿用 UI 基准值
    QCOMPARE(params.maxFps, static_cast<quint32>(30));
    QCOMPARE(rig.transport.replies.size(), 0); // 等待连接结果

    CliDeviceRuntime &runtime = CliDeviceRuntime::instance();
    QCOMPARE(runtime.bitRate("dev1"), static_cast<quint32>(8000000));
    QCOMPARE(rig.controller->buildStreamObject("dev1").value(cli::key::State).toString(),
             QString(cli::value::Connecting));

    rig.devices.emitConnected(true, "dev1", QSize(720, 1280));
    QCOMPARE(rig.transport.replies.size(), 1);
    const SentReply &reply = rig.transport.replies.at(0);
    QVERIFY(reply.ok);
    QCOMPARE(reply.id, 40);
    QCOMPARE(reply.data.value(cli::key::Serial).toString(), QString("dev1"));
    QCOMPARE(reply.data.value(cli::key::State).toString(), QString(cli::value::Streaming));
    QCOMPARE(reply.data.value(cli::key::Size).toString(), QString("720x1280"));

    runtime.setFps("dev1", static_cast<quint32>(60));
    const QJsonObject stream = rig.controller->buildStreamObject("dev1");
    QCOMPARE(stream.value(cli::key::State).toString(), QString(cli::value::Streaming));
    QVERIFY(stream.value(cli::key::Streaming).toBool());
    QCOMPARE(stream.value(cli::key::Size).toString(), QString("720x1280"));
    QCOMPARE(stream.value(cli::key::Fps).toInt(), 60);
    QCOMPARE(stream.value(cli::key::BitRate).toDouble(), 8000000.0);

    // 挂起请求已应答，不会重复回复
    rig.devices.emitConnected(true, "dev1", QSize(720, 1280));
    QCOMPARE(rig.transport.replies.size(), 1);
}

void CliControllerStreamTest::startFailureAndDisconnectResponses()
{
    TestRig rig;
    rig.ui.base.bitRate = 8000000;
    rig.create();

    // 连接失败事件
    QVERIFY(rig.transport.deliverArgv(5, 50, QStringList() << "start" << "dev2"));
    QCOMPARE(rig.devices.connectCalls.size(), 1);
    QCOMPARE(CliDeviceRuntime::instance().bitRate("dev2"), static_cast<quint32>(8000000));
    rig.devices.emitConnected(false, "dev2");
    QCOMPARE(rig.transport.replies.size(), 1);
    QVERIFY(!rig.transport.replies.at(0).ok);
    QCOMPARE(rig.transport.replies.at(0).id, 50);
    QCOMPARE(rig.transport.replies.at(0).error, QString("device connect failed: dev2"));
    QVERIFY(CliDeviceRuntime::instance().state("dev2").streamState.isEmpty());
    QCOMPARE(CliDeviceRuntime::instance().bitRate("dev2"), static_cast<quint32>(0));

    // 连接成功前设备断开
    QVERIFY(rig.transport.deliverArgv(5, 51, QStringList() << "start" << "dev3"));
    rig.devices.emitDisconnected("dev3");
    QCOMPARE(rig.transport.replies.size(), 2);
    QVERIFY(!rig.transport.replies.at(1).ok);
    QCOMPARE(rig.transport.replies.at(1).id, 51);
    QCOMPARE(rig.transport.replies.at(1).error,
             QString("device disconnected before streaming: dev3"));
    QVERIFY(CliDeviceRuntime::instance().state("dev3").streamState.isEmpty());
    // 挂起请求已移除，之后迟到的事件不再回复
    rig.devices.emitConnected(true, "dev3", QSize(100, 200));
    QCOMPARE(rig.transport.replies.size(), 2);

    // connectDevice 返回 false
    rig.devices.connectResult = false;
    QVERIFY(rig.transport.deliverArgv(5, 52, QStringList() << "start" << "dev4"));
    QCOMPARE(rig.transport.replies.size(), 3);
    QVERIFY(!rig.transport.replies.at(2).ok);
    QVERIFY(rig.transport.replies.at(2).error.startsWith(QString("start failed:")));
    QCOMPARE(CliDeviceRuntime::instance().bitRate("dev4"), static_cast<quint32>(0));
}

void CliControllerStreamTest::startNoWaitRepliesImmediately()
{
    TestRig rig;
    rig.ui.base.bitRate = 2000000;
    rig.create();

    QVERIFY(rig.transport.deliverArgv(6, 60, QStringList() << "start" << "fast" << "--no-wait"));
    QCOMPARE(rig.transport.replies.size(), 1);
    const SentReply &reply = rig.transport.replies.at(0);
    QVERIFY(reply.ok);
    QCOMPARE(reply.id, 60);
    QCOMPARE(reply.data.value(cli::key::Serial).toString(), QString("fast"));
    QCOMPARE(reply.data.value(cli::key::State).toString(), QString(cli::value::Connecting));

    QCOMPARE(rig.devices.connectCalls.size(), 1);
    QCOMPARE(rig.controller->buildStreamObject("fast").value(cli::key::State).toString(),
             QString(cli::value::Connecting));

    // 之后连接成功只更新运行态，不重复应答
    rig.devices.emitConnected(true, "fast", QSize(640, 480));
    QCOMPARE(rig.transport.replies.size(), 1);
    const QJsonObject stream = rig.controller->buildStreamObject("fast");
    QCOMPARE(stream.value(cli::key::State).toString(), QString(cli::value::Streaming));
    QCOMPARE(stream.value(cli::key::Size).toString(), QString("640x480"));
    QCOMPARE(stream.value(cli::key::BitRate).toDouble(), 2000000.0);
}

void CliControllerStreamTest::startTimeoutCancelsAndReplies()
{
    TestRig rig;
    rig.create();

    QVERIFY(rig.transport.deliverArgv(7, 70, QStringList() << "start" << "slowdev" << "--timeout" << "1"));
    QCOMPARE(rig.transport.replies.size(), 0);

    QTRY_COMPARE_WITH_TIMEOUT(rig.transport.replies.size(), 1, 3000);
    const SentReply &reply = rig.transport.replies.at(0);
    QVERIFY(!reply.ok);
    QCOMPARE(reply.id, 70);
    QCOMPARE(reply.error, QString("connect timeout (1s): slowdev"));
    QVERIFY(rig.devices.disconnectCalls.contains(QString("slowdev")));

    // 超时已取消挂起请求：迟到的 connected 事件不再回复
    rig.devices.emitConnected(true, "slowdev", QSize(100, 200));
    QCOMPARE(rig.transport.replies.size(), 1);
}

void CliControllerStreamTest::startRejectsRegisteredDevice()
{
    TestRig rig;
    rig.devices.registered << "busy";
    rig.create();

    QVERIFY(rig.transport.deliverArgv(8, 80, QStringList() << "start" << "busy"));
    QCOMPARE(rig.transport.replies.size(), 1);
    QVERIFY(!rig.transport.replies.at(0).ok);
    QCOMPARE(rig.transport.replies.at(0).error, QString("device already registered: busy"));
    QCOMPARE(rig.devices.connectCalls.size(), 0);
}

void CliControllerStreamTest::stopRepliesAndReportsNotConnected()
{
    TestRig rig;
    rig.devices.registered << "s1";
    rig.devices.serials << "s1";
    rig.create();

    QVERIFY(rig.transport.deliverArgv(1, 90, QStringList() << "stop" << "s1"));
    QCOMPARE(rig.transport.replies.size(), 1);
    QVERIFY(rig.transport.replies.at(0).ok);
    QCOMPARE(rig.transport.replies.at(0).data.value(cli::key::Serial).toString(), QString("s1"));
    QCOMPARE(rig.transport.replies.at(0).data.value(cli::key::Stopped).toBool(), true);
    QVERIFY(rig.devices.disconnectCalls.contains(QString("s1")));

    rig.devices.disconnectResult = false;
    QVERIFY(rig.transport.deliverArgv(1, 91, QStringList() << "stop" << "nope"));
    QCOMPARE(rig.transport.replies.size(), 2);
    QVERIFY(!rig.transport.replies.at(1).ok);
    QCOMPARE(rig.transport.replies.at(1).error, QString("device not connected: nope"));
}

QTEST_GUILESS_MAIN(CliControllerStreamTest)

#include "tst_clicontroller_stream.moc"
