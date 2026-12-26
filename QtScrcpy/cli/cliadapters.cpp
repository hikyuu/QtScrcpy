#include "clicontroller.h"

#include <QHash>
#include <QLocalSocket>
#include <QPointer>

#include "../QtScrcpyCore/include/QtScrcpyCore.h"
#include "../QtScrcpyCore/include/adbprocess.h"
#include "../util/config.h"
#include "cliserver.h"
#include "logbus.h"

// CliController 的生产 adapter：把 QtScrcpy 现有实现（CliServer / AdbProcess /
// IDeviceManage / LogBus / Config）包装成 cliseams.h 的接口，并定义带生产默认值的构造函数。
// 测试目标不编译本文件，因此 clicontroller.cpp 可保持 QtCore-only。
namespace
{

class ServerTransportAdapter : public QObject, public cli::CliTransport
{
public:
    explicit ServerTransportAdapter(QObject *parent)
        : QObject(parent), m_server(new CliServer(this)), m_nextClientId(1)
    {
        connect(m_server, &CliServer::requestReceived, this,
                [this](QLocalSocket *socket, int id, const QString &cmd, const QJsonObject &args) {
                    const cli::CliClientId client = ensureClient(socket);
                    if (m_listener) {
                        m_listener->onTransportRequest(client, id, cmd, args);
                    }
                });
        connect(m_server, &CliServer::subscribersChanged, this,
                [this](bool hasSubscribers) {
                    if (m_listener) {
                        m_listener->onTransportSubscribersChanged(hasSubscribers);
                    }
                });
        connect(m_server, &CliServer::clientDisconnected, this,
                [this](QLocalSocket *socket) { dropClient(socket); });
    }

    void setListener(cli::CliTransportListener *listener) override
    {
        m_listener = listener;
    }

    bool start() override
    {
        return m_server->start();
    }

    bool isRunning() const override
    {
        return m_server->isRunning();
    }

    void reply(cli::CliClientId client, int id, const QString &cmd, const QJsonObject &data) override
    {
        QLocalSocket *socket = socketOf(client);
        if (socket) {
            m_server->reply(socket, id, cmd, data);
        }
    }

    void replyError(cli::CliClientId client, int id, const QString &cmd, const QString &error) override
    {
        QLocalSocket *socket = socketOf(client);
        if (socket) {
            m_server->replyError(socket, id, cmd, error);
        }
    }

    void pushEvent(const QString &event, const QJsonObject &data) override
    {
        m_server->pushEvent(event, data);
    }

    void subscribeEvent(cli::CliClientId client) override
    {
        QLocalSocket *socket = socketOf(client);
        if (socket) {
            m_server->subscribeEvent(socket);
        }
    }

    void unsubscribeEvent(cli::CliClientId client) override
    {
        QLocalSocket *socket = socketOf(client);
        if (socket) {
            m_server->unsubscribeEvent(socket);
        }
    }

    bool hasSubscribers() const override
    {
        return m_server->hasSubscribers();
    }

private:
    cli::CliClientId ensureClient(QLocalSocket *socket)
    {
        if (!socket) {
            return cli::kInvalidClientId;
        }
        const cli::CliClientId existing = m_clientIds.value(socket, cli::kInvalidClientId);
        if (existing != cli::kInvalidClientId) {
            return existing;
        }
        const cli::CliClientId id = m_nextClientId++;
        m_clientIds.insert(socket, id);
        m_clients.insert(id, socket);
        connect(socket, &QObject::destroyed, this, [this, socket, id]() {
            m_clientIds.remove(socket);
            m_clients.remove(id);
        });
        return id;
    }

    void dropClient(QLocalSocket *socket)
    {
        const cli::CliClientId id = m_clientIds.take(socket);
        if (id != cli::kInvalidClientId) {
            m_clients.remove(id);
        }
    }

    QLocalSocket *socketOf(cli::CliClientId client) const
    {
        const QPointer<QLocalSocket> socket = m_clients.value(client);
        return socket.data();
    }

    CliServer *m_server;
    cli::CliTransportListener *m_listener = nullptr;
    cli::CliClientId m_nextClientId;
    QHash<QLocalSocket *, cli::CliClientId> m_clientIds;
    QHash<cli::CliClientId, QPointer<QLocalSocket>> m_clients;
};

cli::CliAdbResult mapAdbResult(qsc::AdbProcess::ADB_EXEC_RESULT result)
{
    switch (result) {
    case qsc::AdbProcess::AER_SUCCESS_START:
        return cli::CliAdbResult::SuccessStart;
    case qsc::AdbProcess::AER_ERROR_START:
        return cli::CliAdbResult::ErrorStart;
    case qsc::AdbProcess::AER_SUCCESS_EXEC:
        return cli::CliAdbResult::Success;
    case qsc::AdbProcess::AER_ERROR_EXEC:
        return cli::CliAdbResult::Error;
    case qsc::AdbProcess::AER_ERROR_MISSING_BINARY:
        return cli::CliAdbResult::MissingBinary;
    }
    return cli::CliAdbResult::Error;
}

class AdbExecutorAdapter : public QObject, public cli::CliAdbExecutor
{
public:
    explicit AdbExecutorAdapter(QObject *parent) : QObject(parent)
    {
        connect(&m_adb, &qsc::AdbProcess::adbProcessResult, this,
                [this](qsc::AdbProcess::ADB_EXEC_RESULT result) {
                    if (m_listener) {
                        m_listener->onAdbResult(mapAdbResult(result));
                    }
                });
    }

    void setListener(cli::CliAdbListener *listener) override
    {
        m_listener = listener;
    }

    void execute(const QString &serial, const QStringList &args) override
    {
        m_adb.execute(serial, args);
    }

    bool isRunning() override
    {
        return m_adb.isRunning();
    }

    void kill() override
    {
        m_adb.kill();
    }

    QString stdOut() override
    {
        return m_adb.getStdOut();
    }

    QString errorOut() override
    {
        return m_adb.getErrorOut();
    }

private:
    qsc::AdbProcess m_adb;
    cli::CliAdbListener *m_listener = nullptr;
};

class DeviceGatewayAdapter : public QObject, public cli::CliDeviceGateway
{
public:
    explicit DeviceGatewayAdapter(QObject *parent) : QObject(parent)
    {
        qsc::IDeviceManage &manager = qsc::IDeviceManage::getInstance();
        connect(&manager, &qsc::IDeviceManage::deviceConnected, this,
                [this](bool success, const QString &serial, const QString &deviceName, const QSize &size) {
                    if (m_listener) {
                        m_listener->onDeviceConnected(success, serial, deviceName, size);
                    }
                });
        connect(&manager, &qsc::IDeviceManage::deviceDisconnected, this,
                [this](QString serial) {
                    if (m_listener) {
                        m_listener->onDeviceDisconnected(serial);
                    }
                });
    }

    void setListener(cli::CliDeviceListener *listener) override
    {
        m_listener = listener;
    }

    bool isRegistered(const QString &serial) const override
    {
        return !qsc::IDeviceManage::getInstance().getDevice(serial).isNull();
    }

    bool connectDevice(const qsc::DeviceParams &params) override
    {
        return qsc::IDeviceManage::getInstance().connectDevice(params);
    }

    bool disconnectDevice(const QString &serial) override
    {
        return qsc::IDeviceManage::getInstance().disconnectDevice(serial);
    }

    QStringList connectedSerials() const override
    {
        return qsc::IDeviceManage::getInstance().getConnectedSerials();
    }

    QJsonObject collectLatency(const QString &serial, int probes, int timeoutMs, QString *error) override
    {
        QPointer<qsc::IDevice> device = qsc::IDeviceManage::getInstance().getDevice(serial);
        if (!device) {
            if (error) {
                *error = QString("device not connected: %1").arg(serial);
            }
            return QJsonObject();
        }
        return device->runLatencyDiagnostics(probes, timeoutMs, error);
    }

private:
    cli::CliDeviceListener *m_listener = nullptr;
};

class LogTailAdapter : public QObject, public cli::CliLogTail
{
public:
    explicit LogTailAdapter(QObject *parent) : QObject(parent)
    {
        connect(&LogBus::instance(), &LogBus::logAdded, this,
                [this](const QString &time, const QString &level, const QString &msg) {
                    if (m_listener) {
                        m_listener->onLogAdded(time, level, msg);
                    }
                });
    }

    void setListener(cli::CliLogListener *listener) override
    {
        m_listener = listener;
    }

    QVector<cli::CliLogRecord> tail(int count, const QString &minLevel) const override
    {
        const QVector<LogEntry> logs = LogBus::instance().tail(count, minLevel);
        QVector<cli::CliLogRecord> result;
        result.reserve(logs.size());
        for (int i = 0; i < logs.size(); ++i) {
            cli::CliLogRecord record;
            record.time = logs.at(i).time;
            record.level = logs.at(i).level;
            record.msg = logs.at(i).msg;
            result.append(record);
        }
        return result;
    }

    QString logFilePath() const override
    {
        return LogBus::instance().logFilePath();
    }

    void setLogAddedEnabled(bool enabled) override
    {
        LogBus::instance().setLogAddedEnabled(enabled);
    }

private:
    cli::CliLogListener *m_listener = nullptr;
};

class ConfigSourceAdapter : public QObject, public cli::CliConfigSource
{
public:
    explicit ConfigSourceAdapter(QObject *parent) : QObject(parent) {}

    QString nickname(const QString &serial) const override
    {
        return Config::getInstance().getNickName(serial);
    }
};

} // namespace

// 生产构造：内部创建生产 adapter 并挂到 controller 下，保持 ui/dialog.cpp 的调用方式不变
CliController::CliController(CliUiAdapter *ui, QObject *parent)
    : QObject(parent), m_ui(ui)
{
    cli::CliControllerDeps deps;
    deps.transport = new ServerTransportAdapter(this);
    deps.adb = new AdbExecutorAdapter(this);
    deps.devices = new DeviceGatewayAdapter(this);
    deps.logTail = new LogTailAdapter(this);
    deps.config = new ConfigSourceAdapter(this);
    deps.adbTimeoutMs = cli::kRequestTimeoutMs;
    initWithDeps(deps);
}
