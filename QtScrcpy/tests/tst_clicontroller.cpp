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

namespace
{

bool makeRequest(const QStringList &argv, QString &cmd, QJsonObject &args)
{
    cli::ParsedArgs parsed;
    QString error;
    if (!cli::parseArgs(argv, parsed, error)) {
        return false;
    }
    const cli::CommandSpec *spec = cli::findCommand(parsed.command);
    if (!spec) {
        return false;
    }
    cmd = parsed.command;
    if (!cli::buildRequestArgs(*spec, parsed, args, error)) {
        return false;
    }
    return cli::validateRequestArgs(*spec, args, error);
}

bool sameArgs(const QStringList &actual, const QStringList &expected)
{
    if (actual.size() != expected.size()) {
        return false;
    }
    for (int i = 0; i < actual.size(); ++i) {
        if (actual.at(i) != expected.at(i)) {
            return false;
        }
    }
    return true;
}

struct SentReply
{
    cli::CliClientId client = cli::kInvalidClientId;
    int id = -1;
    QString cmd;
    bool ok = false;
    QJsonObject data;
    QString error;
};

class FakeTransport : public cli::CliTransport
{
public:
    cli::CliTransportListener *listener = nullptr;
    QVector<SentReply> replies;
    QVector<QPair<QString, QJsonObject>> events;
    QSet<cli::CliClientId> subscribers;
    bool startResult = true;
    bool started = false;

    void setListener(cli::CliTransportListener *l) override { listener = l; }
    bool start() override
    {
        started = true;
        return startResult;
    }
    bool isRunning() const override { return started; }

    void reply(cli::CliClientId client, int id, const QString &cmd, const QJsonObject &data) override
    {
        SentReply r;
        r.client = client;
        r.id = id;
        r.cmd = cmd;
        r.ok = true;
        r.data = data;
        replies.append(r);
    }
    void replyError(cli::CliClientId client, int id, const QString &cmd, const QString &error) override
    {
        SentReply r;
        r.client = client;
        r.id = id;
        r.cmd = cmd;
        r.ok = false;
        r.error = error;
        replies.append(r);
    }
    void pushEvent(const QString &event, const QJsonObject &data) override
    {
        events.append(qMakePair(event, data));
    }
    void subscribeEvent(cli::CliClientId client) override
    {
        const bool hadSubscribers = !subscribers.isEmpty();
        subscribers.insert(client);
        if (!hadSubscribers && listener) {
            listener->onTransportSubscribersChanged(true);
        }
    }
    void unsubscribeEvent(cli::CliClientId client) override
    {
        subscribers.remove(client);
        if (subscribers.isEmpty() && listener) {
            listener->onTransportSubscribersChanged(false);
        }
    }
    bool hasSubscribers() const override { return !subscribers.isEmpty(); }

    void deliver(cli::CliClientId client, int id, const QString &cmd, const QJsonObject &args)
    {
        if (listener) {
            listener->onTransportRequest(client, id, cmd, args);
        }
    }

    bool deliverArgv(cli::CliClientId client, int id, const QStringList &argv)
    {
        QString cmd;
        QJsonObject args;
        if (!makeRequest(argv, cmd, args)) {
            return false;
        }
        deliver(client, id, cmd, args);
        return true;
    }
};

struct AdbCall
{
    QString serial;
    QStringList args;
};

class FakeAdbExecutor : public cli::CliAdbExecutor
{
public:
    cli::CliAdbListener *listener = nullptr;
    QVector<AdbCall> calls;
    QString out;
    QString err;
    bool running = false;
    bool autoResultOnKill = true;
    int killCount = 0;

    void setListener(cli::CliAdbListener *l) override { listener = l; }
    void execute(const QString &serial, const QStringList &args) override
    {
        AdbCall call;
        call.serial = serial;
        call.args = args;
        calls.append(call);
        running = true;
    }
    bool isRunning() override { return running; }
    void kill() override
    {
        ++killCount;
        if (running) {
            running = false;
            if (autoResultOnKill && listener) {
                listener->onAdbResult(cli::CliAdbResult::Error);
            }
        }
    }
    QString stdOut() override { return out; }
    QString errorOut() override { return err; }

    void finish(cli::CliAdbResult result, const QString &stdOutText = QString(),
                const QString &errorText = QString())
    {
        out = stdOutText;
        err = errorText;
        running = false;
        if (listener) {
            listener->onAdbResult(result);
        }
    }
};

class FakeDeviceGateway : public cli::CliDeviceGateway
{
public:
    struct LatencyCall
    {
        QString serial;
        int probes = 0;
        int timeoutMs = 0;
    };

    cli::CliDeviceListener *listener = nullptr;
    QStringList registered;
    QStringList serials;
    bool connectResult = true;
    bool disconnectResult = true;
    QVector<qsc::DeviceParams> connectCalls;
    QStringList disconnectCalls;
    QVector<LatencyCall> latencyCalls;
    QJsonObject latencyResult;
    QString latencyError;

    void setListener(cli::CliDeviceListener *l) override { listener = l; }
    bool isRegistered(const QString &serial) const override { return registered.contains(serial); }

    bool connectDevice(const qsc::DeviceParams &params) override
    {
        connectCalls.append(params);
        if (!connectResult) {
            return false;
        }
        registered.append(params.serial);
        if (!serials.contains(params.serial)) {
            serials.append(params.serial);
        }
        return true;
    }
    bool disconnectDevice(const QString &serial) override
    {
        disconnectCalls.append(serial);
        if (!disconnectResult) {
            return false;
        }
        registered.removeAll(serial);
        serials.removeAll(serial);
        return true;
    }
    QStringList connectedSerials() const override { return serials; }

    QJsonObject collectLatency(const QString &serial, int probes, int timeoutMs, QString *error) override
    {
        LatencyCall call;
        call.serial = serial;
        call.probes = probes;
        call.timeoutMs = timeoutMs;
        latencyCalls.append(call);
        if (error) {
            *error = latencyError;
        }
        return latencyResult;
    }

    void emitConnected(bool success, const QString &serial, const QSize &size = QSize())
    {
        if (!success) {
            registered.removeAll(serial);
            serials.removeAll(serial);
        }
        if (listener) {
            listener->onDeviceConnected(success, serial, QString(), size);
        }
    }
    void emitDisconnected(const QString &serial)
    {
        registered.removeAll(serial);
        serials.removeAll(serial);
        if (listener) {
            listener->onDeviceDisconnected(serial);
        }
    }
};

class FakeLogTail : public cli::CliLogTail
{
public:
    cli::CliLogListener *listener = nullptr;
    QVector<cli::CliLogRecord> records;
    QString filePath = QStringLiteral("/tmp/test.log");
    bool logAddedEnabled = false;
    mutable int lastCount = -1;
    mutable QString lastMinLevel;

    void setListener(cli::CliLogListener *l) override { listener = l; }

    QVector<cli::CliLogRecord> tail(int count, const QString &minLevel) const override
    {
        lastCount = count;
        lastMinLevel = minLevel;
        QVector<cli::CliLogRecord> result;
        if (count <= 0) {
            return result;
        }
        const int minWeight = minLevel.isEmpty() ? -1 : cli::levelWeight(minLevel);
        for (int i = records.size() - 1; i >= 0 && result.size() < count; --i) {
            if (minWeight >= 0 && cli::levelWeight(records.at(i).level) < minWeight) {
                continue;
            }
            result.prepend(records.at(i));
        }
        return result;
    }

    QString logFilePath() const override { return filePath; }
    void setLogAddedEnabled(bool enabled) override { logAddedEnabled = enabled; }

    void emitLog(const QString &time, const QString &level, const QString &msg)
    {
        if (listener) {
            listener->onLogAdded(time, level, msg);
        }
    }
};

class FakeConfigSource : public cli::CliConfigSource
{
public:
    QMap<QString, QString> nicknames;
    QString nickname(const QString &serial) const override { return nicknames.value(serial); }
};

class FakeUiAdapter : public CliUiAdapter
{
public:
    qsc::DeviceParams base;
    QString lastSerial;

    qsc::DeviceParams buildDeviceParams(const QString &serial) override
    {
        lastSerial = serial;
        qsc::DeviceParams params = base;
        params.serial = serial;
        return params;
    }
};

struct TestRig
{
    FakeTransport transport;
    FakeAdbExecutor adb;
    FakeDeviceGateway devices;
    FakeLogTail logTail;
    FakeConfigSource config;
    FakeUiAdapter ui;
    cli::CliControllerDeps deps;
    CliController *controller = nullptr;

    TestRig()
    {
        deps.transport = &transport;
        deps.adb = &adb;
        deps.devices = &devices;
        deps.logTail = &logTail;
        deps.config = &config;
    }

    ~TestRig()
    {
        delete controller;
        controller = nullptr;
    }

    void create(int adbTimeoutMs = cli::kRequestTimeoutMs)
    {
        deps.adbTimeoutMs = adbTimeoutMs;
        controller = new CliController(deps, &ui);
    }
};

} // namespace

class CliControllerTest : public QObject
{
    Q_OBJECT

private slots:
    void init();
    void cleanup();

    void deviceRuntimeAggregatesAndClears();
    void parseAdbDevicesAndCollectDevicesMerge();
    void streamStateInference();
    void pingReportsProtocolAndLogFile();
    void logCommandUsesTableDefaultsAndSubscribes();
    void logPushQueueMergesAndTruncates();
    void unknownAndCrossCommandRequestRejected();
    void adbQueueSerializesAndCompletes();
    void adbTimeoutRepliesAndContinuesQueue();
    void adbDevicesMergeAndFailureResponses();
    void startWaitRepliesOnDeviceConnected();
    void startFailureAndDisconnectResponses();
    void startNoWaitRepliesImmediately();
    void startTimeoutCancelsAndReplies();
    void startRejectsRegisteredDevice();
    void stopRepliesAndReportsNotConnected();
    void latencyCommandRoutesToGateway();
    void controllerStartTogglesLogStream();
};

void CliControllerTest::init()
{
    CliDeviceRuntime::instance().clearAll();
}

void CliControllerTest::cleanup()
{
    CliDeviceRuntime::instance().clearAll();
}

void CliControllerTest::deviceRuntimeAggregatesAndClears()
{
    CliDeviceRuntime &runtime = CliDeviceRuntime::instance();
    runtime.setStreamState("a", cli::value::Streaming);
    runtime.setStreamSize("a", QSize(1080, 1920));
    runtime.setBitRate("a", static_cast<quint32>(8000000));
    runtime.setFps("a", static_cast<quint32>(60));
    runtime.setStreamState("b", cli::value::Connecting);
    runtime.setFps("b", static_cast<quint32>(30));

    const CliDeviceRuntimeState stateA = runtime.state("a");
    QCOMPARE(stateA.streamState, QString(cli::value::Streaming));
    QVERIFY(stateA.size == QSize(1080, 1920));
    QCOMPARE(stateA.bitRate, static_cast<quint32>(8000000));
    QCOMPARE(stateA.fps, static_cast<quint32>(60));
    QCOMPARE(runtime.streamState("a"), QString(cli::value::Streaming));
    QVERIFY(runtime.streamSize("a") == QSize(1080, 1920));
    QCOMPARE(runtime.bitRate("a"), static_cast<quint32>(8000000));
    QCOMPARE(runtime.fps("a"), static_cast<quint32>(60));

    // 单入口清理：一个 serial 的全部运行态一起清掉，不影响其它设备
    runtime.clear("a");
    const CliDeviceRuntimeState cleared = runtime.state("a");
    QVERIFY(cleared.streamState.isEmpty());
    QVERIFY(!cleared.size.isValid());
    QCOMPARE(cleared.bitRate, static_cast<quint32>(0));
    QCOMPARE(cleared.fps, static_cast<quint32>(0));
    QCOMPARE(runtime.streamState("b"), QString(cli::value::Connecting));
    QCOMPARE(runtime.fps("b"), static_cast<quint32>(30));

    runtime.clearAll();
    QVERIFY(runtime.state("b").streamState.isEmpty());
}

void CliControllerTest::parseAdbDevicesAndCollectDevicesMerge()
{
    const QString stdOut = QStringLiteral(
        "List of devices attached\r\n"
        "SER1\tdevice model:Pixel_7 transport_id:1\r\n"
        "SER2\toffline\r\n"
        "\r\n"
        "badline\r\n");
    const QJsonArray parsed = CliController::parseAdbDevices(stdOut);
    QCOMPARE(parsed.size(), 2);
    const QJsonObject first = parsed.at(0).toObject();
    QCOMPARE(first.value(cli::key::Serial).toString(), QString("SER1"));
    QCOMPARE(first.value(cli::key::State).toString(), QString("device"));
    QCOMPARE(first.value("model").toString(), QString("Pixel_7"));
    // -l 的附加信息按旧 wire 契约保持字符串原样
    QCOMPARE(first.value("transport_id").toString(), QString("1"));
    const QJsonObject second = parsed.at(1).toObject();
    QCOMPARE(second.value(cli::key::Serial).toString(), QString("SER2"));
    QCOMPARE(second.value(cli::key::State).toString(), QString("offline"));

    TestRig rig;
    rig.devices.registered << "WIFI1";
    rig.devices.serials << "WIFI1";
    rig.config.nicknames.insert("SER1", QString("MyPhone"));
    rig.create();

    CliDeviceRuntime &runtime = CliDeviceRuntime::instance();
    runtime.setStreamState("WIFI1", cli::value::Streaming);
    runtime.setStreamSize("WIFI1", QSize(720, 1280));
    runtime.setBitRate("WIFI1", static_cast<quint32>(4000000));
    runtime.setFps("WIFI1", static_cast<quint32>(45));

    // adb 列表保留 offline 设备（legacy 行为）；这里只用在线设备 SER1 验证与连接中设备的合并
    QCOMPARE(rig.controller->collectDevices(parsed).size(), 3);
    const QJsonArray merged = rig.controller->collectDevices(QJsonArray() << parsed.at(0));
    QCOMPARE(merged.size(), 2);

    const QJsonObject usb = merged.at(0).toObject();
    QCOMPARE(usb.value(cli::key::Serial).toString(), QString("SER1"));
    QCOMPARE(usb.value(cli::key::AdbState).toString(), QString("device"));
    QCOMPARE(usb.value(cli::key::Nickname).toString(), QString("MyPhone"));
    const QJsonObject usbStream = usb.value(cli::key::Stream).toObject();
    QCOMPARE(usbStream.value(cli::key::State).toString(), QString(cli::value::Idle));
    QVERIFY(!usbStream.value(cli::key::Streaming).toBool());

    const QJsonObject wifi = merged.at(1).toObject();
    QCOMPARE(wifi.value(cli::key::Serial).toString(), QString("WIFI1"));
    QCOMPARE(wifi.value(cli::key::AdbState).toString(), QString(cli::value::Unknown));
    const QJsonObject wifiStream = wifi.value(cli::key::Stream).toObject();
    QCOMPARE(wifiStream.value(cli::key::State).toString(), QString(cli::value::Streaming));
    QVERIFY(wifiStream.value(cli::key::Streaming).toBool());
    QCOMPARE(wifiStream.value(cli::key::Size).toString(), QString("720x1280"));
    QCOMPARE(wifiStream.value(cli::key::Fps).toInt(), 45);
    QCOMPARE(wifiStream.value(cli::key::BitRate).toDouble(), 4000000.0);

    // filter 只保留指定 serial
    const QJsonArray filtered = rig.controller->collectDevices(parsed, QString("WIFI1"));
    QCOMPARE(filtered.size(), 1);
    QCOMPARE(filtered.at(0).toObject().value(cli::key::Serial).toString(), QString("WIFI1"));
}

void CliControllerTest::streamStateInference()
{
    TestRig rig;
    rig.create();

    // 未注册且运行态为空：idle
    QJsonObject stream = rig.controller->buildStreamObject("dev");
    QCOMPARE(stream.value(cli::key::State).toString(), QString(cli::value::Idle));
    QVERIFY(!stream.value(cli::key::Streaming).toBool());

    // 已发起连接但还没收到结果：connecting
    rig.devices.registered << "dev";
    stream = rig.controller->buildStreamObject("dev");
    QCOMPARE(stream.value(cli::key::State).toString(), QString(cli::value::Connecting));
    QVERIFY(!stream.value(cli::key::Streaming).toBool());
    QVERIFY(!stream.contains(cli::key::Size));
    QVERIFY(!stream.contains(cli::key::Fps));
    QVERIFY(!stream.contains(cli::key::BitRate));

    // 运行态明确为 streaming：输出尺寸 / fps / 码率
    CliDeviceRuntime &runtime = CliDeviceRuntime::instance();
    runtime.setStreamState("dev", cli::value::Streaming);
    runtime.setStreamSize("dev", QSize(1080, 1920));
    runtime.setFps("dev", static_cast<quint32>(60));
    runtime.setBitRate("dev", static_cast<quint32>(8000000));
    stream = rig.controller->buildStreamObject("dev");
    QCOMPARE(stream.value(cli::key::State).toString(), QString(cli::value::Streaming));
    QVERIFY(stream.value(cli::key::Streaming).toBool());
    QCOMPARE(stream.value(cli::key::Size).toString(), QString("1080x1920"));
    QCOMPARE(stream.value(cli::key::Fps).toInt(), 60);
    QCOMPARE(stream.value(cli::key::BitRate).toDouble(), 8000000.0);
}

void CliControllerTest::pingReportsProtocolAndLogFile()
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

void CliControllerTest::logCommandUsesTableDefaultsAndSubscribes()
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

void CliControllerTest::logPushQueueMergesAndTruncates()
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

void CliControllerTest::unknownAndCrossCommandRequestRejected()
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

void CliControllerTest::adbQueueSerializesAndCompletes()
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

void CliControllerTest::adbTimeoutRepliesAndContinuesQueue()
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

void CliControllerTest::adbDevicesMergeAndFailureResponses()
{
    TestRig rig;
    rig.devices.registered << "SER2";
    rig.devices.serials << "SER2";
    rig.config.nicknames.insert("SER2", QString("Nick2"));
    rig.create();

    const QString devicesOut = QStringLiteral(
        "List of devices attached\n"
        "SER1\tdevice model:Pixel\n"
        "SER2\toffline\n");

    QVERIFY(rig.transport.deliverArgv(2, 30, QStringList() << "devices"));
    QCOMPARE(rig.adb.calls.size(), 1);
    QVERIFY(sameArgs(rig.adb.calls.at(0).args, QStringList() << "devices" << "-l"));
    rig.adb.finish(cli::CliAdbResult::Success, devicesOut, QString());

    QCOMPARE(rig.transport.replies.size(), 1);
    QVERIFY(rig.transport.replies.at(0).ok);
    const QJsonArray devices = rig.transport.replies.at(0).data.value(cli::key::Devices).toArray();
    QCOMPARE(devices.size(), 2);
    QCOMPARE(devices.at(0).toObject().value(cli::key::Serial).toString(), QString("SER1"));
    QCOMPARE(devices.at(0).toObject().value(cli::key::Stream).toObject()
                 .value(cli::key::State).toString(),
             QString(cli::value::Idle));
    QCOMPARE(devices.at(1).toObject().value(cli::key::Serial).toString(), QString("SER2"));
    QCOMPARE(devices.at(1).toObject().value(cli::key::Nickname).toString(), QString("Nick2"));
    QCOMPARE(devices.at(1).toObject().value(cli::key::AdbState).toString(), QString("offline"));
    QCOMPARE(devices.at(1).toObject().value(cli::key::Stream).toObject()
                 .value(cli::key::State).toString(),
             QString(cli::value::Connecting));

    // status <serial>：过滤单台
    QVERIFY(rig.transport.deliverArgv(2, 31, QStringList() << "status" << "SER1"));
    QCOMPARE(rig.adb.calls.size(), 2);
    rig.adb.finish(cli::CliAdbResult::Success, devicesOut, QString());
    QCOMPARE(rig.transport.replies.size(), 2);
    QVERIFY(rig.transport.replies.at(1).ok);
    const QJsonArray single = rig.transport.replies.at(1).data.value(cli::key::Devices).toArray();
    QCOMPARE(single.size(), 1);
    QCOMPARE(single.at(0).toObject().value(cli::key::Serial).toString(), QString("SER1"));

    // adb devices 失败
    QVERIFY(rig.transport.deliverArgv(2, 32, QStringList() << "devices"));
    rig.adb.finish(cli::CliAdbResult::Error, QString(), QString("device list broken"));
    QCOMPARE(rig.transport.replies.size(), 3);
    QVERIFY(!rig.transport.replies.at(2).ok);
    QCOMPARE(rig.transport.replies.at(2).error, QString("adb devices failed: device list broken"));

    // adb 透传失败
    QVERIFY(rig.transport.deliverArgv(2, 33, QStringList() << "adb" << "--" << "shell" << "false"));
    rig.adb.finish(cli::CliAdbResult::Error, QString("partial"), QString("boom"));
    QCOMPARE(rig.transport.replies.size(), 4);
    QVERIFY(!rig.transport.replies.at(3).ok);
    QCOMPARE(rig.transport.replies.at(3).error, QString("adb shell false failed: boom"));

    // tcpip 默认端口来自命令表（5555）
    QVERIFY(rig.transport.deliverArgv(2, 34, QStringList() << "tcpip" << "SER1"));
    QCOMPARE(rig.adb.calls.size(), 5);
    QCOMPARE(rig.adb.calls.at(4).serial, QString("SER1"));
    QVERIFY(sameArgs(rig.adb.calls.at(4).args, QStringList() << "tcpip" << "5555"));
    rig.adb.finish(cli::CliAdbResult::Success, QString("restarting"), QString());
    QCOMPARE(rig.transport.replies.size(), 5);
    QVERIFY(rig.transport.replies.at(4).ok);
}

void CliControllerTest::startWaitRepliesOnDeviceConnected()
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

void CliControllerTest::startFailureAndDisconnectResponses()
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

void CliControllerTest::startNoWaitRepliesImmediately()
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

void CliControllerTest::startTimeoutCancelsAndReplies()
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

void CliControllerTest::startRejectsRegisteredDevice()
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

void CliControllerTest::stopRepliesAndReportsNotConnected()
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

void CliControllerTest::latencyCommandRoutesToGateway()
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

void CliControllerTest::controllerStartTogglesLogStream()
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

QTEST_GUILESS_MAIN(CliControllerTest)

#include "tst_clicontroller.moc"
