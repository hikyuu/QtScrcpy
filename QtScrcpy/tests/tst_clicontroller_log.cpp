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

class CliControllerLogTest : public QObject
{
    Q_OBJECT

private slots:
    void init();
    void cleanup();

    void logCommandUsesTableDefaultsAndSubscribes();
    void logPushQueueMergesAndTruncates();
};

void CliControllerLogTest::init()
{
    CliDeviceRuntime::instance().clearAll();
}

void CliControllerLogTest::cleanup()
{
    CliDeviceRuntime::instance().clearAll();
}

void CliControllerLogTest::logCommandUsesTableDefaultsAndSubscribes()
{
    TestRig rig;
    rig.logTail.records << cli::CliLogRecord{ QStringLiteral("10:00:00.000"), QStringLiteral("info"),
                                             QStringLiteral("hello") }
                        << cli::CliLogRecord{ QStringLiteral("10:00:01.000"), QStringLiteral("warn"),
                                             QStringLiteral("careful") }
                        << cli::CliLogRecord{ QStringLiteral("10:00:02.000"), QStringLiteral("debug"),
                                             QStringLiteral("trace") };
    rig.create();

    // 默认 count 来自命令表（200），level 为空
    QVERIFY(rig.transport.deliverArgv(7, 1, QStringList() << "log"));
    QCOMPARE(rig.logTail.lastCount, 200);
    QVERIFY(rig.logTail.lastMinLevel.isEmpty());
    QCOMPARE(rig.transport.replies.size(), 1);
    const SentReply &first = rig.transport.replies.at(0);
    QVERIFY(first.ok);
    QCOMPARE(first.data.value(cli::key::File).toString(), rig.logTail.filePath);
    const QJsonArray entries = first.data.value(cli::key::Entries).toArray();
    QCOMPARE(entries.size(), 3);
    QCOMPARE(entries.at(0).toObject().value(cli::key::Msg).toString(), QString("hello"));
    QVERIFY(!rig.logTail.logAddedEnabled);
    QVERIFY(!rig.transport.hasSubscribers());

    // -n / --level / -f 走表解析并由 handleLog 透传，follow 触发订阅
    QVERIFY(rig.transport.deliverArgv(7, 2, QStringList() << "log" << "-n" << "2"
                                                          << "--level" << "warn" << "-f"));
    QCOMPARE(rig.logTail.lastCount, 2);
    QCOMPARE(rig.logTail.lastMinLevel, QString("warn"));
    QCOMPARE(rig.transport.replies.size(), 2);
    const SentReply &second = rig.transport.replies.at(1);
    QVERIFY(second.ok);
    const QJsonArray filtered = second.data.value(cli::key::Entries).toArray();
    QCOMPARE(filtered.size(), 1);
    QCOMPARE(filtered.at(0).toObject().value(cli::key::Msg).toString(), QString("careful"));
    QVERIFY(rig.transport.hasSubscribers());
    QVERIFY(rig.logTail.logAddedEnabled);

    // log --file 强制 count=0
    QVERIFY(rig.transport.deliverArgv(7, 3, QStringList() << "log" << "--file"));
    QCOMPARE(rig.logTail.lastCount, 0);
    QCOMPARE(rig.transport.replies.size(), 3);
    const SentReply &third = rig.transport.replies.at(2);
    QVERIFY(third.ok);
    QCOMPARE(third.data.value(cli::key::Entries).toArray().size(), 0);
}

void CliControllerLogTest::logPushQueueMergesAndTruncates()
{
    TestRig rig;
    rig.create();

    // log -f 建立订阅，logTail 打开 logAdded
    QVERIFY(rig.transport.deliverArgv(42, 1, QStringList() << "log" << "-f"));
    QVERIFY(rig.transport.hasSubscribers());
    QVERIFY(rig.logTail.logAddedEnabled);
    rig.transport.replies.clear();

    // 连续写入 2005 条，队列只保留最近 2000 条（丢弃最旧的 5 条）
    for (int i = 0; i < 2005; ++i) {
        rig.logTail.emitLog(QStringLiteral("t"), QStringLiteral("info"), QString("m%1").arg(i));
    }
    QTRY_COMPARE_WITH_TIMEOUT(rig.transport.events.size(), 2000, 2000);
    QCOMPARE(rig.transport.events.first().first, QString(cli::kEventLog));
    QCOMPARE(rig.transport.events.first().second.value(cli::key::Msg).toString(), QString("m5"));
    QCOMPARE(rig.transport.events.last().second.value(cli::key::Msg).toString(), QString("m2004"));
    QCOMPARE(rig.transport.events.first().second.value(cli::key::Time).toString(), QString("t"));
    QCOMPARE(rig.transport.events.first().second.value(cli::key::Level).toString(), QString("info"));

    // 订阅者全部离开：清理待发队列并关闭 logAdded
    rig.transport.events.clear();
    rig.logTail.emitLog(QStringLiteral("t"), QStringLiteral("info"), QStringLiteral("pending-1"));
    rig.logTail.emitLog(QStringLiteral("t"), QStringLiteral("info"), QStringLiteral("pending-2"));
    rig.transport.unsubscribeEvent(42);
    QVERIFY(!rig.logTail.logAddedEnabled);
    QTest::qWait(20);
    QCOMPARE(rig.transport.events.size(), 0);

    // 无订阅者时新日志不再入队
    rig.logTail.emitLog(QStringLiteral("t"), QStringLiteral("info"), QStringLiteral("ignored"));
    QTest::qWait(20);
    QCOMPARE(rig.transport.events.size(), 0);
}

QTEST_GUILESS_MAIN(CliControllerLogTest)

#include "tst_clicontroller_log.moc"
