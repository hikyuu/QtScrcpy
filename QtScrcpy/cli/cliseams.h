#ifndef CLISEAMS_H
#define CLISEAMS_H

#include <QJsonObject>
#include <QSize>
#include <QString>
#include <QStringList>
#include <QVector>

#include "../QtScrcpyCore/include/QtScrcpyCoreDef.h"
#include "clicommands.h"

// CliController 的可注入 seam 接口集合（C++11 抽象 interface）。
// 生产实现见 cli/cliadapters.cpp（包装 CliServer / AdbProcess / IDeviceManage / LogBus / Config）；
// 测试用 fake 实现这些接口即可在 QtCore-only 单测里驱动控制器，不依赖 QtNetwork / QWidget。
namespace cli
{

// 不透明客户端连接标识：由 Transport 分配，Controller 只保存并原样传回
typedef quint64 CliClientId;
const CliClientId kInvalidClientId = 0;

// adb 执行结果（与 qsc::AdbProcess::ADB_EXEC_RESULT 对应，seam 不依赖 QtScrcpyCore 实现）
enum class CliAdbResult
{
    SuccessStart,
    ErrorStart,
    Success,
    Error,
    MissingBinary
};

struct CliLogRecord
{
    QString time;
    QString level;
    QString msg;
};

// ---------------------------------------------------------------- Transport
class CliTransportListener
{
public:
    virtual ~CliTransportListener() {}
    virtual void onTransportRequest(CliClientId client, int id, const QString &cmd,
                                    const QJsonObject &args) = 0;
    virtual void onTransportSubscribersChanged(bool hasSubscribers) = 0;
};

class CliTransport
{
public:
    virtual ~CliTransport() {}
    virtual void setListener(CliTransportListener *listener) = 0;
    virtual bool start() = 0;
    virtual bool isRunning() const = 0;

    virtual void reply(CliClientId client, int id, const QString &cmd, const QJsonObject &data) = 0;
    virtual void replyError(CliClientId client, int id, const QString &cmd, const QString &error) = 0;
    virtual void pushEvent(const QString &event, const QJsonObject &data) = 0;
    virtual void subscribeEvent(CliClientId client) = 0;
    virtual void unsubscribeEvent(CliClientId client) = 0;
    virtual bool hasSubscribers() const = 0;
};

// ---------------------------------------------------------------- AdbExecutor
class CliAdbListener
{
public:
    virtual ~CliAdbListener() {}
    virtual void onAdbResult(CliAdbResult result) = 0;
};

class CliAdbExecutor
{
public:
    virtual ~CliAdbExecutor() {}
    virtual void setListener(CliAdbListener *listener) = 0;
    virtual void execute(const QString &serial, const QStringList &args) = 0;
    virtual bool isRunning() = 0;
    virtual void kill() = 0;
    virtual QString stdOut() = 0;
    virtual QString errorOut() = 0;
};

// ---------------------------------------------------------------- DeviceGateway
class CliDeviceListener
{
public:
    virtual ~CliDeviceListener() {}
    virtual void onDeviceConnected(bool success, const QString &serial, const QString &deviceName,
                                   const QSize &size) = 0;
    virtual void onDeviceDisconnected(const QString &serial) = 0;
};

class CliDeviceGateway
{
public:
    virtual ~CliDeviceGateway() {}
    virtual void setListener(CliDeviceListener *listener) = 0;
    virtual bool isRegistered(const QString &serial) const = 0;
    virtual bool connectDevice(const qsc::DeviceParams &params) = 0;
    virtual bool disconnectDevice(const QString &serial) = 0;
    virtual QStringList connectedSerials() const = 0;
    // 采集设备阶段时延并按需执行设备侧回环探测；失败时写入 error
    virtual QJsonObject collectLatency(const QString &serial, int probes, int timeoutMs, QString *error)
    {
        Q_UNUSED(serial);
        Q_UNUSED(probes);
        Q_UNUSED(timeoutMs);
        if (error) {
            *error = QStringLiteral("latency diagnostics not supported");
        }
        return QJsonObject();
    }
};

// ---------------------------------------------------------------- LogTail
class CliLogListener
{
public:
    virtual ~CliLogListener() {}
    virtual void onLogAdded(const QString &time, const QString &level, const QString &msg) = 0;
};

class CliLogTail
{
public:
    virtual ~CliLogTail() {}
    virtual void setListener(CliLogListener *listener) = 0;
    virtual QVector<CliLogRecord> tail(int count, const QString &minLevel) const = 0;
    virtual QString logFilePath() const = 0;
    virtual void setLogAddedEnabled(bool enabled) = 0;
};

// ---------------------------------------------------------------- Config
class CliConfigSource
{
public:
    virtual ~CliConfigSource() {}
    virtual QString nickname(const QString &serial) const = 0;
};

// 注入给 CliController 的依赖集合。均为非拥有指针，调用方负责保证生命周期长于 controller；
// 生产构造 CliController(ui, parent) 内部创建并挂到 controller 下自动释放。
struct CliControllerDeps
{
    CliTransport *transport = nullptr;
    CliAdbExecutor *adb = nullptr;
    CliDeviceGateway *devices = nullptr;
    CliLogTail *logTail = nullptr;
    CliConfigSource *config = nullptr;
    int adbTimeoutMs = kRequestTimeoutMs; // 单条 adb 命令超时（毫秒），测试可调小
};

} // namespace cli

#endif // CLISEAMS_H
