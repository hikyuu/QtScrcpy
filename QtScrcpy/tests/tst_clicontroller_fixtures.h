#ifndef TST_CLICONTROLLER_FIXTURES_H
#define TST_CLICONTROLLER_FIXTURES_H

#include <QJsonObject>
#include <QMap>
#include <QPair>
#include <QSet>
#include <QSize>
#include <QString>
#include <QStringList>
#include <QVector>

#include "clicommands.h"
#include "clicontroller.h"
#include "cliseams.h"
#include "cliuiadapter.h"
#include "deviceruntime.h"

namespace
{

inline bool makeRequest(const QStringList &argv, QString &cmd, QJsonObject &args)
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

inline bool sameArgs(const QStringList &actual, const QStringList &expected)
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

#endif // TST_CLICONTROLLER_FIXTURES_H
