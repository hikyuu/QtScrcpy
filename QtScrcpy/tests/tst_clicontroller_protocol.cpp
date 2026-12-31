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

class CliControllerProtocolTest : public QObject
{
    Q_OBJECT

private slots:
    void init();
    void cleanup();

    void pingReportsProtocolAndLogFile();
    void unknownAndCrossCommandRequestRejected();
    void latencyCommandRoutesToGateway();
    void controllerStartTogglesLogStream();
};

void CliControllerProtocolTest::init()
{
    CliDeviceRuntime::instance().clearAll();
}

void CliControllerProtocolTest::cleanup()
{
    CliDeviceRuntime::instance().clearAll();
}

void CliControllerProtocolTest::pingReportsProtocolAndLogFile()
{
    TestRig rig;
    rig.create();
    QVERIFY(rig.transport.deliverArgv(3, 11, QStringList() << "ping"));
    QCOMPARE(rig.transport.replies.size(), 1);
    const SentReply &reply = rig.transport.replies.at(0);
    QVERIFY(reply.ok);
    QCOMPARE(reply.client, static_cast<cli::CliClientId>(3));
    QCOMPARE(reply.id, 11);
    QCOMPARE(reply.cmd, QString("ping"));
    QCOMPARE(reply.data.value(cli::key::ProtocolVersion).toInt(), cli::kProtocolVersion);
    QCOMPARE(reply.data.value(cli::key::LogFile).toString(), rig.logTail.filePath);
}

void CliControllerProtocolTest::unknownAndCrossCommandRequestRejected()
{
    TestRig rig;
    rig.create();

    rig.transport.deliver(1, 1, QString("bogus"), QJsonObject());
    QCOMPARE(rig.transport.replies.size(), 1);
    QVERIFY(!rig.transport.replies.at(0).ok);
    QCOMPARE(rig.transport.replies.at(0).error, QString("unknown command: bogus"));

    QJsonObject crossArgs;
    crossArgs.insert(cli::key::Follow, true);
    rig.transport.deliver(1, 2, QString("ping"), crossArgs);
    QCOMPARE(rig.transport.replies.size(), 2);
    QVERIFY(!rig.transport.replies.at(1).ok);
    QCOMPARE(rig.transport.replies.at(1).error, QString("unknown argument: follow"));

    QJsonObject badType;
    badType.insert(cli::key::Count, QString("200"));
    rig.transport.deliver(1, 3, QString("log"), badType);
    QCOMPARE(rig.transport.replies.size(), 3);
    QVERIFY(!rig.transport.replies.at(2).ok);
    QCOMPARE(rig.transport.replies.at(2).error, QString("invalid argument type: count"));

    // 本地命令不能远程调用
    rig.transport.deliver(1, 4, QString("help"), QJsonObject());
    QCOMPARE(rig.transport.replies.size(), 4);
    QVERIFY(!rig.transport.replies.at(3).ok);
    QCOMPARE(rig.transport.replies.at(3).error, QString("unknown command: help"));
}

void CliControllerProtocolTest::latencyCommandRoutesToGateway()
{
    TestRig rig;
    rig.devices.registered << "s1";
    rig.devices.serials << "s1";
    rig.devices.latencyResult.insert(QStringLiteral("ok"), true);
    rig.create();

    QVERIFY(rig.transport.deliverArgv(1, 95, QStringList() << "latency" << "s1" << "--probes" << "3" << "--timeout-ms" << "500"));
    QCOMPARE(rig.transport.replies.size(), 1);
    QVERIFY(rig.transport.replies.at(0).ok);
    QCOMPARE(rig.devices.latencyCalls.size(), 1);
    QCOMPARE(rig.devices.latencyCalls.at(0).serial, QString("s1"));
    QCOMPARE(rig.devices.latencyCalls.at(0).probes, 3);
    QCOMPARE(rig.devices.latencyCalls.at(0).timeoutMs, 500);
    QCOMPARE(rig.transport.replies.at(0).data.value(cli::key::Serial).toString(), QString("s1"));
    QCOMPARE(rig.transport.replies.at(0).data.value(QStringLiteral("ok")).toBool(), true);

    rig.devices.latencyError = QStringLiteral("device loopback timeout");
    QVERIFY(rig.transport.deliverArgv(1, 96, QStringList() << "latency" << "s1"));
    QCOMPARE(rig.transport.replies.size(), 2);
    QVERIFY(!rig.transport.replies.at(1).ok);
    QCOMPARE(rig.transport.replies.at(1).error, QString("device loopback timeout"));
    QCOMPARE(rig.devices.latencyCalls.at(1).probes, 10);
    QCOMPARE(rig.devices.latencyCalls.at(1).timeoutMs, 2000);

    QVERIFY(rig.transport.deliverArgv(1, 97, QStringList() << "latency" << "missing"));
    QCOMPARE(rig.transport.replies.size(), 3);
    QVERIFY(!rig.transport.replies.at(2).ok);
    QCOMPARE(rig.transport.replies.at(2).error, QString("device not connected: missing"));
}

void CliControllerProtocolTest::controllerStartTogglesLogStream()
{
    TestRig rig;
    rig.transport.startResult = false;
    rig.create();
    QVERIFY(!rig.controller->start());
    QVERIFY(rig.transport.started);
    QVERIFY(!rig.logTail.logAddedEnabled);

    rig.transport.startResult = true;
    QVERIFY(rig.controller->start());
    QVERIFY(!rig.logTail.logAddedEnabled); // 尚无订阅者
}

QTEST_GUILESS_MAIN(CliControllerProtocolTest)

#include "tst_clicontroller_protocol.moc"
