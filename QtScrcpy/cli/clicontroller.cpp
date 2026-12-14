#include "clicontroller.h"

#include <QCoreApplication>
#include <QDebug>
#include <QLocalSocket>
#include <QRegularExpression>
#include <QTimer>

#include "../QtScrcpyCore/include/QtScrcpyCore.h"
#include "../ui/dialog.h"
#include "../util/config.h"
#include "clidef.h"
#include "cliserver.h"
#include "clistate.h"
#include "logbus.h"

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

CliController::CliController(Dialog *dialog, QObject *parent) : QObject(parent), m_dialog(dialog), m_server(new CliServer(this)), m_adbBusy(false), m_logFlushScheduled(false)
{
    connect(m_server, &CliServer::requestReceived, this, &CliController::onRequest);
    connect(&m_adb, &qsc::AdbProcess::adbProcessResult, this, &CliController::onAdbResult);
    connect(&LogBus::instance(), &LogBus::logAdded, this, &CliController::onLogAdded);

    qsc::IDeviceManage &manager = qsc::IDeviceManage::getInstance();
    connect(&manager, &qsc::IDeviceManage::deviceConnected, this, &CliController::onDeviceConnected);
    connect(&manager, &qsc::IDeviceManage::deviceDisconnected, this, &CliController::onDeviceDisconnected);

    m_adbTimer.setSingleShot(true);
    connect(&m_adbTimer, &QTimer::timeout, this, &CliController::onAdbTimeout);
}

CliController::~CliController()
{
    if (m_adb.isRunning()) {
        m_adb.kill();
    }
}

bool CliController::start()
{
    const bool ok = m_server->start();
    if (ok) {
        qInfo() << "qtscrcpy-cli is available, log file:" << LogBus::instance().logFilePath();
    }
    return ok;
}

//
// 请求分发
//

void CliController::onRequest(QLocalSocket *socket, int id, const QString &cmd, const QJsonObject &args)
{
    if ("ping" == cmd) {
        handlePing(socket, id, args);
        return;
    }
    if ("devices" == cmd || "status" == cmd) {
        handleDevices(socket, id, cmd, args);
        return;
    }
    if ("log" == cmd) {
        handleLog(socket, id, args);
        return;
    }
    if ("start" == cmd) {
        handleStart(socket, id, args);
        return;
    }
    if ("stop" == cmd) {
        handleStop(socket, id, args);
        return;
    }
    if ("connect" == cmd || "disconnect" == cmd || "tcpip" == cmd || "adb" == cmd) {
        handleAdb(socket, id, cmd, args);
        return;
    }

    m_server->replyError(socket, id, cmd, QString("unknown command: %1").arg(cmd));
}

void CliController::handlePing(QLocalSocket *socket, int id, const QJsonObject &args)
{
    Q_UNUSED(args);

    QJsonObject data;
    data.insert("version", cli::kProtocolVersion);
    data.insert("appVersion", QCoreApplication::applicationVersion());
    data.insert("pid", static_cast<double>(QCoreApplication::applicationPid()));
    data.insert("logFile", LogBus::instance().logFilePath());
    m_server->reply(socket, id, "ping", data);
}

void CliController::handleDevices(QLocalSocket *socket, int id, const QString &cmd, const QJsonObject &args)
{
    AdbRequest request;
    request.socket = socket;
    request.id = id;
    request.cmd = cmd;
    request.args = args;
    request.adbArgs << "devices" << "-l";
    request.parseDevices = true;
    enqueueAdb(request);
}

void CliController::handleLog(QLocalSocket *socket, int id, const QJsonObject &args)
{
    const int count = args.value("count").toInt(200);
    const QString level = args.value("level").toString().trimmed();
    const bool follow = args.value("follow").toBool(false);

    QJsonArray entries;
    const QVector<LogEntry> logs = LogBus::instance().tail(count, level);
    for (int i = 0; i < logs.size(); ++i) {
        QJsonObject item;
        item.insert("time", logs.at(i).time);
        item.insert("level", logs.at(i).level);
        item.insert("msg", logs.at(i).msg);
        entries.append(item);
    }

    QJsonObject data;
    data.insert("file", LogBus::instance().logFilePath());
    data.insert("entries", entries);
    m_server->reply(socket, id, "log", data);

    if (follow) {
        m_server->subscribeEvent(socket);
    }
}

void CliController::handleStart(QLocalSocket *socket, int id, const QJsonObject &args)
{
    const QString serial = args.value("serial").toString().trimmed();
    if (serial.isEmpty()) {
        m_server->replyError(socket, id, "start", "missing argument: serial");
        return;
    }
    if (qsc::IDeviceManage::getInstance().getDevice(serial)) {
        m_server->replyError(socket, id, "start", QString("device already registered: %1").arg(serial));
        return;
    }

    // 基准值取 UI / config.ini 的当前设置，CLI 未指定的项沿用
    qsc::DeviceParams params = m_dialog->buildDeviceParams(serial);
    if (args.contains("maxSize")) {
        const int maxSize = args.value("maxSize").toInt(static_cast<int>(params.maxSize));
        params.maxSize = static_cast<quint16>(maxSize < 0 ? 0 : maxSize);
    }
    if (args.contains("bitRate")) {
        params.bitRate = static_cast<quint32>(args.value("bitRate").toInt(static_cast<int>(params.bitRate)));
    }
    if (args.contains("maxFps")) {
        params.maxFps = static_cast<quint32>(args.value("maxFps").toInt(static_cast<int>(params.maxFps)));
    }
    if (args.contains("useReverse")) {
        params.useReverse = args.value("useReverse").toBool(params.useReverse);
    }
    if (args.contains("closeScreen")) {
        params.closeScreen = args.value("closeScreen").toBool(params.closeScreen);
    }
    if (args.contains("stayAwake")) {
        params.stayAwake = args.value("stayAwake").toBool(params.stayAwake);
    }
    if (args.contains("display")) {
        params.display = args.value("display").toBool(params.display);
    }
    if (args.contains("recordFile")) {
        params.recordFile = args.value("recordFile").toBool(params.recordFile);
    }
    if (args.contains("recordPath")) {
        params.recordPath = args.value("recordPath").toString();
    }
    if (args.contains("gameScript")) {
        params.gameScript = args.value("gameScript").toString();
    }
    if (args.contains("lockVideoOrientation")) {
        params.lockVideoOrientation = args.value("lockVideoOrientation").toInt(params.lockVideoOrientation);
    }
    if (args.contains("recordFileFormat")) {
        params.recordFileFormat = args.value("recordFileFormat").toString();
    }
    if (args.contains("renderExpiredFrames")) {
        params.renderExpiredFrames = args.value("renderExpiredFrames").toBool(params.renderExpiredFrames);
    }
    if (args.contains("codecOptions")) {
        params.codecOptions = args.value("codecOptions").toString();
    }
    if (args.contains("codecName")) {
        params.codecName = args.value("codecName").toString();
    }
    if (args.contains("pushFilePath")) {
        params.pushFilePath = args.value("pushFilePath").toString();
    }
    if (args.contains("serverRemotePath")) {
        params.serverRemotePath = args.value("serverRemotePath").toString();
    }
    if (args.contains("logLevel")) {
        params.logLevel = args.value("logLevel").toString();
    }

    m_streamBitRates.insert(serial, params.bitRate);
    if (!qsc::IDeviceManage::getInstance().connectDevice(params)) {
        m_streamBitRates.remove(serial);
        m_server->replyError(socket, id, "start",
                             QString("start failed: %1 (设备已注册或刚停止但尚未完全退出，可先 stop 再重试；"
                                     "仍失败请用 log 查看主程序日志)")
                                 .arg(serial));
        return;
    }

    QJsonObject data;
    data.insert("serial", serial);
    data.insert("state", "connecting");

    if (!args.value("wait").toBool(true)) {
        m_server->reply(socket, id, "start", data);
        return;
    }

    StartRequest request;
    request.socket = socket;
    request.id = id;
    request.serial = serial;
    m_startRequests.append(request);

    const int timeout = args.value("timeout").toInt(20);
    if (timeout > 0) {
        const QPointer<QLocalSocket> guard(socket);
        QTimer::singleShot(timeout * 1000, this, [this, guard, id, serial, timeout]() {
            for (int i = 0; i < m_startRequests.size(); ++i) {
                if (m_startRequests.at(i).id != id || m_startRequests.at(i).socket != guard) {
                    continue;
                }
                m_startRequests.removeAt(i);
                qsc::IDeviceManage::getInstance().disconnectDevice(serial);
                m_server->replyError(guard, id, "start", QString("connect timeout (%1s): %2").arg(timeout).arg(serial));
                break;
            }
        });
    }
}

void CliController::handleStop(QLocalSocket *socket, int id, const QJsonObject &args)
{
    const QString serial = args.value("serial").toString().trimmed();
    if (serial.isEmpty()) {
        m_server->replyError(socket, id, "stop", "missing argument: serial");
        return;
    }

    if (!qsc::IDeviceManage::getInstance().disconnectDevice(serial)) {
        m_server->replyError(socket, id, "stop", QString("device not connected: %1").arg(serial));
        return;
    }

    QJsonObject data;
    data.insert("serial", serial);
    data.insert("stopped", true);
    m_server->reply(socket, id, "stop", data);
}

void CliController::handleAdb(QLocalSocket *socket, int id, const QString &cmd, const QJsonObject &args)
{
    AdbRequest request;
    request.socket = socket;
    request.id = id;
    request.cmd = cmd;
    request.args = args;
    request.serial = args.value("serial").toString().trimmed();

    if ("connect" == cmd) {
        const QString address = args.value("address").toString().trimmed();
        if (address.isEmpty()) {
            m_server->replyError(socket, id, cmd, "missing argument: address");
            return;
        }
        request.adbArgs << "connect" << address;
    } else if ("disconnect" == cmd) {
        request.adbArgs << "disconnect";
        const QString address = args.value("address").toString().trimmed();
        if (!address.isEmpty()) {
            request.adbArgs << address;
        }
    } else if ("tcpip" == cmd) {
        request.adbArgs << "tcpip" << QString::number(args.value("port").toInt(5555));
    } else {
        const QJsonArray list = args.value("args").toArray();
        if (list.isEmpty()) {
            m_server->replyError(socket, id, cmd, "missing argument: args");
            return;
        }
        for (int i = 0; i < list.size(); ++i) {
            request.adbArgs << list.at(i).toString();
        }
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
    if (m_adbBusy || m_adbQueue.isEmpty()) {
        return;
    }

    m_currentAdb = m_adbQueue.takeFirst();
    m_adbBusy = true;
    m_adbTimer.start(cli::kRequestTimeoutMs);
    m_adb.execute(m_currentAdb.serial, m_currentAdb.adbArgs);
}

void CliController::onAdbTimeout()
{
    if (!m_adbBusy) {
        return;
    }

    m_currentAdb.answered = true;
    m_server->replyError(m_currentAdb.socket, m_currentAdb.id, m_currentAdb.cmd, "adb command timeout");

    if (m_adb.isRunning()) {
        // kill 之后仍会走到 onAdbResult，由它推进队列
        m_adb.kill();
        return;
    }

    m_adbBusy = false;
    m_currentAdb = AdbRequest();
    runNextAdb();
}

void CliController::onAdbResult(qsc::AdbProcess::ADB_EXEC_RESULT result)
{
    if (!m_adbBusy) {
        return;
    }
    if (qsc::AdbProcess::AER_SUCCESS_START == result) {
        return; // 非终态
    }

    m_adbTimer.stop();
    const bool answered = m_currentAdb.answered;
    m_adbBusy = false;

    if (!answered) {
        const bool success = (qsc::AdbProcess::AER_SUCCESS_EXEC == result);
        const QString errOut = m_adb.getErrorOut().trimmed();

        if (m_currentAdb.parseDevices) {
            if (success) {
                QJsonObject data;
                const QString filter = m_currentAdb.args.value("serial").toString().trimmed();
                data.insert("devices", collectDevices(parseAdbDevices(m_adb.getStdOut()), filter));
                finishCurrentAdb(data, QString());
            } else {
                finishCurrentAdb(QJsonObject(), QString("adb devices failed: %1").arg(errOut));
            }
        } else {
            QJsonObject data;
            data.insert("stdout", m_adb.getStdOut());
            data.insert("stderr", errOut);
            data.insert("success", success);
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
        m_server->reply(m_currentAdb.socket, m_currentAdb.id, m_currentAdb.cmd, data);
    } else {
        m_server->replyError(m_currentAdb.socket, m_currentAdb.id, m_currentAdb.cmd, error);
    }
}

//
// 数据组装
//

QJsonArray CliController::parseAdbDevices(const QString &stdOut) const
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
        item.insert("serial", parts.at(0));
        item.insert("state", parts.at(1));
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
    const QString state = adbInfo.value("state").toString();
    return state.isEmpty() ? QString("unknown") : state;
}

QJsonObject CliController::buildStreamObject(const QString &serial) const
{
    QString state = m_streamStates.value(serial, QString());
    if (state.isEmpty() && qsc::IDeviceManage::getInstance().getDevice(serial)) {
        // 已发起连接但还没收到成功/失败结果（start --no-wait 之后的窗口期）
        state = "connecting";
    }

    QJsonObject obj;
    obj.insert("state", state.isEmpty() ? QString("idle") : state);
    obj.insert("streaming", "streaming" == state);
    if ("streaming" != state) {
        return obj;
    }

    const QSize size = m_streamSizes.value(serial);
    if (size.isValid()) {
        obj.insert("size", QString("%1x%2").arg(size.width()).arg(size.height()));
    }
    obj.insert("fps", static_cast<int>(CliStateCache::instance().fps(serial)));
    obj.insert("bitRate", static_cast<double>(m_streamBitRates.value(serial, 0)));
    return obj;
}

QJsonObject CliController::buildDeviceObject(const QString &serial, const QJsonObject &adbInfo) const
{
    QJsonObject item = adbInfo;
    item.insert("serial", serial);
    item.insert("adbState", adbStateOf(adbInfo));
    item.insert("nickname", Config::getInstance().getNickName(serial));
    item.insert("stream", buildStreamObject(serial));
    return item;
}

QJsonArray CliController::collectDevices(const QJsonArray &adbDevices, const QString &filter) const
{
    QMap<QString, QJsonObject> devices;
    for (int i = 0; i < adbDevices.size(); ++i) {
        const QJsonObject item = adbDevices.at(i).toObject();
        devices.insert(item.value("serial").toString(), item);
    }

    // 补上正在投屏但已不在 adb 列表里的设备（例如无线设备掉线）
    const QStringList serials = qsc::IDeviceManage::getInstance().getConnectedSerials();
    for (int i = 0; i < serials.size(); ++i) {
        if (devices.contains(serials.at(i))) {
            continue;
        }
        QJsonObject item;
        item.insert("serial", serials.at(i));
        item.insert("state", "unknown");
        devices.insert(serials.at(i), item);
    }

    QJsonArray result;
    for (QMap<QString, QJsonObject>::const_iterator it = devices.constBegin(); it != devices.constEnd(); ++it) {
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

void CliController::onDeviceConnected(bool success, const QString &serial, const QString &deviceName, const QSize &size)
{
    Q_UNUSED(deviceName);

    if (success) {
        m_streamStates.insert(serial, "streaming");
        m_streamSizes.insert(serial, size);
    } else {
        m_streamStates.remove(serial);
        m_streamSizes.remove(serial);
        m_streamBitRates.remove(serial);
        CliStateCache::instance().removeDevice(serial);
    }

    for (int i = m_startRequests.size() - 1; i >= 0; --i) {
        if (m_startRequests.at(i).serial != serial) {
            continue;
        }
        const StartRequest request = m_startRequests.takeAt(i);

        if (success) {
            QJsonObject data;
            data.insert("serial", serial);
            data.insert("state", "streaming");
            data.insert("size", QString("%1x%2").arg(size.width()).arg(size.height()));
            m_server->reply(request.socket, request.id, "start", data);
        } else {
            m_server->replyError(request.socket, request.id, "start", QString("device connect failed: %1").arg(serial));
        }
    }
}

void CliController::onDeviceDisconnected(QString serial)
{
    m_streamStates.remove(serial);
    m_streamSizes.remove(serial);
    m_streamBitRates.remove(serial);
    CliStateCache::instance().removeDevice(serial);

    for (int i = m_startRequests.size() - 1; i >= 0; --i) {
        if (m_startRequests.at(i).serial != serial) {
            continue;
        }
        const StartRequest request = m_startRequests.takeAt(i);
        m_server->replyError(request.socket, request.id, "start", QString("device disconnected before streaming: %1").arg(serial));
    }
}

void CliController::onLogAdded(const QString &time, const QString &level, const QString &msg)
{
    if (!m_server) {
        return;
    }

    // 不能在这里直接写 socket：append() 可能正处于日志回调栈中，
    // 同步写 socket 会触发 Qt 的 disconnected/error 回调造成重入
    QJsonObject data;
    data.insert("time", time);
    data.insert("level", level);
    data.insert("msg", msg);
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
    if (!m_server) {
        m_pendingLogs.clear();
        return;
    }

    const QVector<QJsonObject> pending = m_pendingLogs;
    m_pendingLogs.clear();
    for (int i = 0; i < pending.size(); ++i) {
        m_server->pushEvent(cli::kEventLog, pending.at(i));
    }
}
