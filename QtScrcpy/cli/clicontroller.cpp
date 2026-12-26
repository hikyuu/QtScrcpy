#include "clicontroller.h"

#include <QCoreApplication>
#include <QDebug>
#include <QMap>
#include <QRegularExpression>
#include <QTimer>

#include "clicommands.h"
#include "cliuiadapter.h"
#include "deviceruntime.h"

namespace
{
    // 日志推送队列上限，防止客户端卡死时无限堆积
    const int kMaxPendingLogs = 2000;

    // Qt5.14 之前 Qt::SkipEmptyParts 不存在
    inline QStringList splitKeepNonEmpty(const QString &text, const QChar &sep)
    {
#if QT_VERSION >= QT_VERSION_CHECK(5, 14, 0)
        return text.split(sep, Qt::SkipEmptyParts);
#else
        return text.split(sep, QString::SkipEmptyParts);
#endif
    }

    inline QStringList splitKeepNonEmpty(const QString &text, const QRegularExpression &sep)
    {
#if QT_VERSION >= QT_VERSION_CHECK(5, 14, 0)
        return text.split(sep, Qt::SkipEmptyParts);
#else
        return text.split(sep, QString::SkipEmptyParts);
#endif
    }

    QStringList splitLines(const QString &text)
    {
        QString normalized = text;
        normalized.replace("\r\n", "\n");
        normalized.replace('\r', '\n');
        return splitKeepNonEmpty(normalized, '\n');
    }

} // namespace

CliController::CliController(const cli::CliControllerDeps &deps, CliUiAdapter *ui, QObject *parent)
    : QObject(parent), m_ui(ui)
{
    initWithDeps(deps);
}

CliController::~CliController()
{
    if (m_logTail) {
        m_logTail->setLogAddedEnabled(false);
        m_logTail->setListener(nullptr);
    }
    if (m_transport) {
        m_transport->setListener(nullptr);
    }
    if (m_adb) {
        m_adb->setListener(nullptr);
        if (m_adb->isRunning()) {
            m_adb->kill();
        }
    }
    if (m_devices) {
        m_devices->setListener(nullptr);
    }
    m_pendingLogs.clear();
}

void CliController::initWithDeps(const cli::CliControllerDeps &deps)
{
    m_transport = deps.transport;
    m_adb = deps.adb;
    m_devices = deps.devices;
    m_logTail = deps.logTail;
    m_config = deps.config;
    m_adbTimeoutMs = deps.adbTimeoutMs > 0 ? deps.adbTimeoutMs : cli::kRequestTimeoutMs;

    m_adbTimer.setSingleShot(true);
    connect(&m_adbTimer, &QTimer::timeout, this, &CliController::onAdbTimeout);

    if (m_transport) {
        m_transport->setListener(this);
    }
    if (m_adb) {
        m_adb->setListener(this);
    }
    if (m_devices) {
        m_devices->setListener(this);
    }
    if (m_logTail) {
        m_logTail->setListener(this);
        // 默认没有 CLI 订阅者，先关闭 logAdded 发射，避免每条日志跨线程投递
        m_logTail->setLogAddedEnabled(m_transport && m_transport->hasSubscribers());
    }
}

bool CliController::start()
{
    if (!m_transport) {
        return false;
    }
    const bool ok = m_transport->start();
    if (ok) {
        if (m_logTail) {
            m_logTail->setLogAddedEnabled(m_transport->hasSubscribers());
        }
        qInfo() << "qtscrcpy-cli is available, log file:"
                << (m_logTail ? m_logTail->logFilePath() : QString());
    }
    return ok;
}

//
// 请求分发
//

void CliController::onTransportRequest(cli::CliClientId client, int id, const QString &cmd,
                                       const QJsonObject &args)
{
    const cli::CommandSpec *spec = cli::findCommand(cmd);
    if (!spec || !spec->remote) {
        m_transport->replyError(client, id, cmd, QString("unknown command: %1").arg(cmd));
        return;
    }

    QString error;
    if (!cli::validateRequestArgs(*spec, args, error)) {
        m_transport->replyError(client, id, cmd, error);
        return;
    }

    switch (spec->handler) {
    case cli::Handler::Ping:
        handlePing(client, id, spec->name, args);
        return;
    case cli::Handler::Devices:
        handleDevices(client, id, spec->name, args);
        return;
    case cli::Handler::Log:
        handleLog(client, id, spec->name, args);
        return;
    case cli::Handler::Start:
        handleStart(client, id, spec->name, args);
        return;
    case cli::Handler::Stop:
        handleStop(client, id, spec->name, args);
        return;
    case cli::Handler::Latency:
        handleLatency(client, id, spec->name, args);
        return;
    case cli::Handler::Connect:
    case cli::Handler::Disconnect:
    case cli::Handler::Tcpip:
    case cli::Handler::Adb:
        handleAdb(client, id, spec->handler, spec->name, args);
        return;
    default:
        break;
    }

    m_transport->replyError(client, id, cmd, QString("unknown command: %1").arg(cmd));
}

void CliController::handlePing(cli::CliClientId client, int id, const QString &cmd, const QJsonObject &args)
{
    Q_UNUSED(args);

    QJsonObject data;
    data.insert(cli::key::ProtocolVersion, cli::kProtocolVersion);
    data.insert(cli::key::AppVersion, QCoreApplication::applicationVersion());
    data.insert(cli::key::Pid, static_cast<double>(QCoreApplication::applicationPid()));
    data.insert(cli::key::LogFile, m_logTail ? m_logTail->logFilePath() : QString());
    m_transport->reply(client, id, cmd, data);
}

void CliController::handleDevices(cli::CliClientId client, int id, const QString &cmd, const QJsonObject &args)
{
    AdbRequest request;
    request.client = client;
    request.id = id;
    request.cmd = cmd;
    request.args = args;
    request.adbArgs << "devices" << "-l";
    request.parseDevices = true;
    enqueueAdb(request);
}

void CliController::handleLog(cli::CliClientId client, int id, const QString &cmd, const QJsonObject &args)
{
    const cli::CommandSpec *spec = cli::findCommand(cmd);
    if (!spec) {
        m_transport->replyError(client, id, cmd, QString("unknown command: %1").arg(cmd));
        return;
    }
    const int count = cli::intArg(*spec, args, cli::key::Count);
    const QString level = cli::stringArg(*spec, args, cli::key::Level).trimmed();
    const bool follow = cli::boolArg(*spec, args, cli::key::Follow);

    QJsonArray entries;
    const QVector<cli::CliLogRecord> logs = m_logTail ? m_logTail->tail(count, level)
                                                      : QVector<cli::CliLogRecord>();
    for (int i = 0; i < logs.size(); ++i) {
        QJsonObject item;
        item.insert(cli::key::Time, logs.at(i).time);
        item.insert(cli::key::Level, logs.at(i).level);
        item.insert(cli::key::Msg, logs.at(i).msg);
        entries.append(item);
    }

    QJsonObject data;
    data.insert(cli::key::File, m_logTail ? m_logTail->logFilePath() : QString());
    data.insert(cli::key::Entries, entries);
    m_transport->reply(client, id, cmd, data);

    if (follow) {
        m_transport->subscribeEvent(client);
    }
}

void CliController::handleStart(cli::CliClientId client, int id, const QString &cmd, const QJsonObject &args)
{
    const cli::CommandSpec *spec = cli::findCommand(cmd);
    if (!spec) {
        m_transport->replyError(client, id, cmd, QString("unknown command: %1").arg(cmd));
        return;
    }
    const QString serial = args.value(cli::key::Serial).toString().trimmed();
    if (serial.isEmpty()) {
        m_transport->replyError(client, id, cmd, QString("missing argument: %1").arg(cli::key::Serial));
        return;
    }
    if (m_devices && m_devices->isRegistered(serial)) {
        m_transport->replyError(client, id, cmd, QString("device already registered: %1").arg(serial));
        return;
    }

    // 基准值取 UI / config.ini 的当前设置，CLI 未指定的项沿用
    qsc::DeviceParams params;
    if (m_ui) {
        params = m_ui->buildDeviceParams(serial);
    }
    params.serial = serial;
    QString applyError;
    if (!cli::applyStartArgs(*spec, args, params, &applyError)) {
        m_transport->replyError(client, id, cmd, applyError);
        return;
    }

    CliDeviceRuntime::instance().setBitRate(serial, params.bitRate);
    if (!m_devices || !m_devices->connectDevice(params)) {
        CliDeviceRuntime::instance().clear(serial);
        m_transport->replyError(client, id, cmd,
                                QString("start failed: %1 (设备已注册或刚停止但尚未完全退出，可先 stop 再重试；"
                                        "仍失败请用 log 查看主程序日志)")
                                    .arg(serial));
        return;
    }

    QJsonObject data;
    data.insert(cli::key::Serial, serial);
    data.insert(cli::key::State, cli::value::Connecting);

    if (!cli::boolArg(*spec, args, cli::key::Wait)) {
        m_transport->reply(client, id, cmd, data);
        return;
    }

    StartRequest request;
    request.client = client;
    request.id = id;
    request.cmd = cmd;
    request.serial = serial;
    m_startRequests.append(request);

    const int timeout = cli::intArg(*spec, args, cli::key::Timeout);
    if (timeout > 0) {
        QTimer::singleShot(timeout * 1000, this, [this, client, id, cmd, serial, timeout]() {
            for (int i = 0; i < m_startRequests.size(); ++i) {
                if (m_startRequests.at(i).id != id || m_startRequests.at(i).client != client) {
                    continue;
                }
                m_startRequests.removeAt(i);
                if (m_devices) {
                    m_devices->disconnectDevice(serial);
                }
                m_transport->replyError(client, id, cmd,
                                        QString("connect timeout (%1s): %2").arg(timeout).arg(serial));
                break;
            }
        });
    }
}

void CliController::handleStop(cli::CliClientId client, int id, const QString &cmd, const QJsonObject &args)
{
    const QString serial = args.value(cli::key::Serial).toString().trimmed();
    if (serial.isEmpty()) {
        m_transport->replyError(client, id, cmd, QString("missing argument: %1").arg(cli::key::Serial));
        return;
    }

    if (!m_devices || !m_devices->disconnectDevice(serial)) {
        m_transport->replyError(client, id, cmd, QString("device not connected: %1").arg(serial));
        return;
    }

    QJsonObject data;
    data.insert(cli::key::Serial, serial);
    data.insert(cli::key::Stopped, true);
    m_transport->reply(client, id, cmd, data);
}

void CliController::handleLatency(cli::CliClientId client, int id, const QString &cmd, const QJsonObject &args)
{
    const cli::CommandSpec *spec = cli::findCommand(cmd);
    if (!spec) {
        m_transport->replyError(client, id, cmd, QString("unknown command: %1").arg(cmd));
        return;
    }
    const QString serial = args.value(cli::key::Serial).toString().trimmed();
    if (serial.isEmpty()) {
        m_transport->replyError(client, id, cmd, QString("missing argument: %1").arg(cli::key::Serial));
        return;
    }
    if (!m_devices || !m_devices->isRegistered(serial)) {
        m_transport->replyError(client, id, cmd, QString("device not connected: %1").arg(serial));
        return;
    }

    const int probes = cli::intArg(*spec, args, cli::key::Probes);
    const int timeoutMs = cli::intArg(*spec, args, cli::key::TimeoutMs);
    QString error;
    QJsonObject report = m_devices->collectLatency(serial, probes, timeoutMs, &error);
    if (!error.isEmpty()) {
        m_transport->replyError(client, id, cmd, error);
        return;
    }
    report.insert(cli::key::Serial, serial);
    m_transport->reply(client, id, cmd, report);
}

void CliController::handleAdb(cli::CliClientId client, int id, cli::Handler handler, const QString &cmd,
                              const QJsonObject &args)
{
    const cli::CommandSpec *spec = cli::findCommand(cmd);
    if (!spec) {
        m_transport->replyError(client, id, cmd, QString("unknown command: %1").arg(cmd));
        return;
    }
    AdbRequest request;
    request.client = client;
    request.id = id;
    request.cmd = cmd;
    request.args = args;
    request.serial = args.value(cli::key::Serial).toString().trimmed();

    switch (handler) {
    case cli::Handler::Connect: {
        const QString address = args.value(cli::key::Address).toString().trimmed();
        if (address.isEmpty()) {
            m_transport->replyError(client, id, cmd, QString("missing argument: %1").arg(cli::key::Address));
            return;
        }
        request.adbArgs << "connect" << address;
        break;
    }
    case cli::Handler::Disconnect: {
        request.adbArgs << "disconnect";
        const QString address = args.value(cli::key::Address).toString().trimmed();
        if (!address.isEmpty()) {
            request.adbArgs << address;
        }
        break;
    }
    case cli::Handler::Tcpip:
        request.adbArgs << "tcpip" << QString::number(cli::intArg(*spec, args, cli::key::Port));
        break;
    case cli::Handler::Adb: {
        const QJsonArray list = args.value(cli::key::Args).toArray();
        if (list.isEmpty()) {
            m_transport->replyError(client, id, cmd, QString("missing argument: %1").arg(cli::key::Args));
            return;
        }
        for (int i = 0; i < list.size(); ++i) {
            request.adbArgs << list.at(i).toString();
        }
        break;
    }
    default:
        return;
    }

    enqueueAdb(request);
}

//
// adb 串行队列
//

void CliController::enqueueAdb(const AdbRequest &request)
{
    m_adbQueue.append(request);
    runNextAdb();
}

void CliController::runNextAdb()
{
    if (m_adbBusy || m_adbQueue.isEmpty() || !m_adb) {
        return;
    }

    m_currentAdb = m_adbQueue.takeFirst();
    m_adbBusy = true;
    m_adbTimer.start(m_adbTimeoutMs);
    m_adb->execute(m_currentAdb.serial, m_currentAdb.adbArgs);
}

void CliController::onAdbTimeout()
{
    if (!m_adbBusy || !m_adb) {
        return;
    }

    m_currentAdb.answered = true;
    m_transport->replyError(m_currentAdb.client, m_currentAdb.id, m_currentAdb.cmd,
                            "adb command timeout");

    if (m_adb->isRunning()) {
        // kill 之后仍会走到 onAdbResult，由它推进队列
        m_adb->kill();
        return;
    }

    m_adbBusy = false;
    m_currentAdb = AdbRequest();
    runNextAdb();
}

void CliController::onAdbResult(cli::CliAdbResult result)
{
    if (!m_adbBusy || !m_adb) {
        return;
    }
    if (cli::CliAdbResult::SuccessStart == result) {
        return; // 非终态
    }

    m_adbTimer.stop();
    const bool answered = m_currentAdb.answered;
    m_adbBusy = false;

    if (!answered) {
        const bool success = (cli::CliAdbResult::Success == result);
        const QString errOut = m_adb->errorOut().trimmed();

        if (m_currentAdb.parseDevices) {
            if (success) {
                QJsonObject data;
                const QString filter = m_currentAdb.args.value(cli::key::Serial).toString().trimmed();
                data.insert(cli::key::Devices, collectDevices(parseAdbDevices(m_adb->stdOut()), filter));
                finishCurrentAdb(data, QString());
            } else {
                finishCurrentAdb(QJsonObject(), QString("adb devices failed: %1").arg(errOut));
            }
        } else {
            QJsonObject data;
            data.insert(cli::key::StdOut, m_adb->stdOut());
            data.insert(cli::key::StdErr, errOut);
            data.insert(cli::key::Success, success);
            if (success) {
                finishCurrentAdb(data, QString());
            } else {
                finishCurrentAdb(data, QString("adb %1 failed: %2").arg(m_currentAdb.adbArgs.join(" ")).arg(errOut));
            }
        }
    }

    m_currentAdb = AdbRequest();
    // 避免在 QProcess 的 finished 信号里直接重启进程
    QTimer::singleShot(0, this, &CliController::runNextAdb);
}

void CliController::finishCurrentAdb(const QJsonObject &data, const QString &error)
{
    if (error.isEmpty()) {
        m_transport->reply(m_currentAdb.client, m_currentAdb.id, m_currentAdb.cmd, data);
    } else {
        m_transport->replyError(m_currentAdb.client, m_currentAdb.id, m_currentAdb.cmd, error);
    }
}

//
// 数据组装
//

QJsonArray CliController::parseAdbDevices(const QString &stdOut)
{
    QJsonArray result;
    const QStringList lines = splitLines(stdOut);
    for (int i = 0; i < lines.size(); ++i) {
        const QString line = lines.at(i).trimmed();
        if (line.isEmpty() || line.startsWith("List of devices")) {
            continue;
        }

        const QStringList parts = splitKeepNonEmpty(line.simplified(), QRegularExpression("\\s+"));
        if (parts.size() < 2) {
            continue;
        }

        QJsonObject item;
        item.insert(cli::key::Serial, parts.at(0));
        item.insert(cli::key::State, parts.at(1));
        // -l 的附加信息形如 model:SM_G973F transport_id:2
        for (int j = 2; j < parts.size(); ++j) {
            const int colon = parts.at(j).indexOf(':');
            if (colon > 0) {
                item.insert(parts.at(j).left(colon), parts.at(j).mid(colon + 1));
            }
        }
        result.append(item);
    }
    return result;
}

QString CliController::adbStateOf(const QJsonObject &adbInfo)
{
    const QString state = adbInfo.value(cli::key::State).toString();
    return state.isEmpty() ? QString(cli::value::Unknown) : state;
}

QJsonObject CliController::buildStreamObject(const QString &serial) const
{
    const CliDeviceRuntimeState runtime = CliDeviceRuntime::instance().state(serial);
    QString state = runtime.streamState;
    if (state.isEmpty() && m_devices && m_devices->isRegistered(serial)) {
        // 已发起连接但还没收到成功/失败结果（start --no-wait 之后的窗口期）
        state = cli::value::Connecting;
    }

    QJsonObject obj;
    obj.insert(cli::key::State, state.isEmpty() ? QString(cli::value::Idle) : state);
    obj.insert(cli::key::Streaming, cli::value::Streaming == state);
    if (cli::value::Streaming != state) {
        return obj;
    }

    if (runtime.size.isValid()) {
        obj.insert(cli::key::Size,
                   QString("%1x%2").arg(runtime.size.width()).arg(runtime.size.height()));
    }
    obj.insert(cli::key::Fps, static_cast<int>(runtime.fps));
    obj.insert(cli::key::BitRate, static_cast<double>(runtime.bitRate));
    return obj;
}

QJsonObject CliController::buildDeviceObject(const QString &serial, const QJsonObject &adbInfo) const
{
    QJsonObject item = adbInfo;
    item.insert(cli::key::Serial, serial);
    item.insert(cli::key::AdbState, adbStateOf(adbInfo));
    item.insert(cli::key::Nickname, m_config ? m_config->nickname(serial) : QString());
    item.insert(cli::key::Stream, buildStreamObject(serial));
    return item;
}

QJsonArray CliController::collectDevices(const QJsonArray &adbDevices, const QString &filter) const
{
    QMap<QString, QJsonObject> devices;
    for (int i = 0; i < adbDevices.size(); ++i) {
        const QJsonObject item = adbDevices.at(i).toObject();
        devices.insert(item.value(cli::key::Serial).toString(), item);
    }

    // 补上正在投屏但已不在 adb 列表里的设备（例如无线设备掉线）
    const QStringList serials = m_devices ? m_devices->connectedSerials() : QStringList();
    for (int i = 0; i < serials.size(); ++i) {
        if (devices.contains(serials.at(i))) {
            continue;
        }
        QJsonObject item;
        item.insert(cli::key::Serial, serials.at(i));
        item.insert(cli::key::State, cli::value::Unknown);
        devices.insert(serials.at(i), item);
    }

    QJsonArray result;
    for (QMap<QString, QJsonObject>::const_iterator it = devices.constBegin();
         it != devices.constEnd(); ++it) {
        if (!filter.isEmpty() && it.key() != filter) {
            continue;
        }
        result.append(buildDeviceObject(it.key(), it.value()));
    }
    return result;
}

//
// 设备事件
//

void CliController::onDeviceConnected(bool success, const QString &serial, const QString &deviceName,
                                      const QSize &size)
{
    Q_UNUSED(deviceName);

    if (success) {
        CliDeviceRuntime::instance().setStreamState(serial, cli::value::Streaming);
        CliDeviceRuntime::instance().setStreamSize(serial, size);
    } else {
        CliDeviceRuntime::instance().clear(serial);
    }

    for (int i = m_startRequests.size() - 1; i >= 0; --i) {
        if (m_startRequests.at(i).serial != serial) {
            continue;
        }
        const StartRequest request = m_startRequests.takeAt(i);

        if (success) {
            QJsonObject data;
            data.insert(cli::key::Serial, serial);
            data.insert(cli::key::State, cli::value::Streaming);
            data.insert(cli::key::Size, QString("%1x%2").arg(size.width()).arg(size.height()));
            m_transport->reply(request.client, request.id, request.cmd, data);
        } else {
            m_transport->replyError(request.client, request.id, request.cmd,
                                    QString("device connect failed: %1").arg(serial));
        }
    }
}

void CliController::onDeviceDisconnected(const QString &serial)
{
    CliDeviceRuntime::instance().clear(serial);

    for (int i = m_startRequests.size() - 1; i >= 0; --i) {
        if (m_startRequests.at(i).serial != serial) {
            continue;
        }
        const StartRequest request = m_startRequests.takeAt(i);
        m_transport->replyError(request.client, request.id, request.cmd,
                                QString("device disconnected before streaming: %1").arg(serial));
    }
}

void CliController::onLogAdded(const QString &time, const QString &level, const QString &msg)
{
    if (!m_transport || !m_transport->hasSubscribers()) {
        return;
    }

    // 不能在这里直接写 socket：append() 可能正处于日志回调栈中，
    // 同步写 socket 会触发 Qt 的 disconnected/error 回调造成重入
    QJsonObject data;
    data.insert(cli::key::Time, time);
    data.insert(cli::key::Level, level);
    data.insert(cli::key::Msg, msg);
    m_pendingLogs.append(data);
    if (m_pendingLogs.size() > kMaxPendingLogs) {
        m_pendingLogs.remove(0, m_pendingLogs.size() - kMaxPendingLogs);
    }

    if (m_logFlushScheduled) {
        return;
    }
    m_logFlushScheduled = true;
    QTimer::singleShot(0, this, &CliController::flushPendingLogs);
}

void CliController::flushPendingLogs()
{
    m_logFlushScheduled = false;
    if (!m_transport || !m_transport->hasSubscribers()) {
        m_pendingLogs.clear();
        return;
    }

    const QVector<QJsonObject> pending = m_pendingLogs;
    m_pendingLogs.clear();
    for (int i = 0; i < pending.size(); ++i) {
        m_transport->pushEvent(cli::kEventLog, pending.at(i));
    }
}

void CliController::onTransportSubscribersChanged(bool hasSubscribers)
{
    if (m_logTail) {
        m_logTail->setLogAddedEnabled(hasSubscribers);
    }
    if (!hasSubscribers) {
        m_pendingLogs.clear();
    }
}
