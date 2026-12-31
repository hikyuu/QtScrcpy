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

class CliControllerAdbTest : public QObject
{
    Q_OBJECT

private slots:
    void init();
    void cleanup();

    void adbQueueSerializesAndCompletes();
    void adbTimeoutRepliesAndContinuesQueue();
};

void CliControllerAdbTest::init()
{
    CliDeviceRuntime::instance().clearAll();
}

void CliControllerAdbTest::cleanup()
{
    CliDeviceRuntime::instance().clearAll();
}

void CliControllerAdbTest::adbQueueSerializesAndCompletes()
{
    TestRig rig;
    rig.create();

    QVERIFY(rig.transport.deliverArgv(1, 10, QStringList() << "adb" << "--" << "shell" << "one"));
    QCOMPARE(rig.adb.calls.size(), 1);
    QVERIFY(sameArgs(rig.adb.calls.at(0).args, QStringList() << "shell" << "one"));
    QVERIFY(rig.adb.isRunning());

    QVERIFY(rig.transport.deliverArgv(1, 11, QStringList() << "adb" << "--" << "shell" << "two"));
    QCOMPARE(rig.adb.calls.size(), 1); // 第二条排队，尚未执行

    rig.adb.finish(cli::CliAdbResult::Success, QString("out1"), QString());
    QCOMPARE(rig.transport.replies.size(), 1);
    QVERIFY(rig.transport.replies.at(0).ok);
    QCOMPARE(rig.transport.replies.at(0).id, 10);
    QCOMPARE(rig.transport.replies.at(0).data.value(cli::key::StdOut).toString(), QString("out1"));
    QCOMPARE(rig.transport.replies.at(0).data.value(cli::key::Success).toBool(), true);

    QTRY_COMPARE(rig.adb.calls.size(), 2);
    QVERIFY(sameArgs(rig.adb.calls.at(1).args, QStringList() << "shell" << "two"));
    QVERIFY(rig.adb.isRunning());

    rig.adb.finish(cli::CliAdbResult::Success, QString("out2"), QString());
    QCOMPARE(rig.transport.replies.size(), 2);
    QVERIFY(rig.transport.replies.at(1).ok);
    QCOMPARE(rig.transport.replies.at(1).id, 11);
    QCOMPARE(rig.transport.replies.at(1).data.value(cli::key::StdOut).toString(), QString("out2"));

    // 非终态结果不推进队列
    QVERIFY(rig.transport.deliverArgv(1, 12, QStringList() << "adb" << "--" << "shell" << "three"));
    QCOMPARE(rig.adb.calls.size(), 3);
    rig.adb.listener->onAdbResult(cli::CliAdbResult::SuccessStart);
    QCOMPARE(rig.transport.replies.size(), 2);
    QVERIFY(rig.adb.isRunning());
    rig.adb.finish(cli::CliAdbResult::Success, QString("out3"), QString());
    QCOMPARE(rig.transport.replies.size(), 3);
    QCOMPARE(rig.transport.replies.at(2).id, 12);
}

void CliControllerAdbTest::adbTimeoutRepliesAndContinuesQueue()
{
    TestRig rig;
    rig.create(100);

    QVERIFY(rig.transport.deliverArgv(1, 20, QStringList() << "adb" << "--" << "shell" << "slow"));
    QVERIFY(rig.transport.deliverArgv(1, 21, QStringList() << "adb" << "--" << "shell" << "next"));
    QCOMPARE(rig.adb.calls.size(), 1);

    QTRY_VERIFY_WITH_TIMEOUT(rig.transport.replies.size() >= 1, 2000);
    QCOMPARE(rig.transport.replies.at(0).ok, false);
    QCOMPARE(rig.transport.replies.at(0).id, 20);
    QCOMPARE(rig.transport.replies.at(0).error, QString("adb command timeout"));
    QCOMPARE(rig.adb.killCount, 1);

    // kill 的终态结果推进队列，第二条继续执行
    QTRY_COMPARE(rig.adb.calls.size(), 2);
    QVERIFY(sameArgs(rig.adb.calls.at(1).args, QStringList() << "shell" << "next"));
    rig.adb.finish(cli::CliAdbResult::Success, QString("ok"), QString());

    QCOMPARE(rig.transport.replies.size(), 2);
    QCOMPARE(rig.transport.replies.at(0).id, 20);
    QVERIFY(rig.transport.replies.at(1).ok);
    QCOMPARE(rig.transport.replies.at(1).id, 21);
    QCOMPARE(rig.transport.replies.at(1).data.value(cli::key::StdOut).toString(), QString("ok"));
}

QTEST_GUILESS_MAIN(CliControllerAdbTest)

#include "tst_clicontroller_adb.moc"
