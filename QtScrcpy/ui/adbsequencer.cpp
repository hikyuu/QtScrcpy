#include "adbsequencer.h"

#include <QDebug>
#include <QTimer>

#include "../QtScrcpyCore/include/QtScrcpyCore.h"

namespace {
const int kMaxConnectAttempts = 5;
const int kConnectRetryDelayMs = 1000;
const int kAutoUpdateIntervalMs = 5000;
}

AdbSequencer::AdbSequencer(QObject *parent) : QObject(parent)
{
    connect(&m_adb, &qsc::AdbProcess::adbProcessResult, this, &AdbSequencer::handleAdbResult);
    connect(&m_autoUpdateTimer, &QTimer::timeout, this, &AdbSequencer::refreshDevices);
}

AdbSequencer::~AdbSequencer()
{
    m_autoUpdateTimer.stop();
    disconnect(&m_adb, nullptr, this, nullptr);
    if (m_adb.isRunning()) {
        m_adb.kill();
    }
}

QString AdbSequencer::currentSerial() const
{
    return m_host.currentSerial ? m_host.currentSerial() : QString();
}

QString AdbSequencer::currentIp() const
{
    return m_host.currentIp ? m_host.currentIp() : QString();
}

bool AdbSequencer::isRunning()
{
    return m_adb.isRunning() || m_sequenceKind != AdbSequenceKind::None;
}

void AdbSequencer::setAutoUpdateEnabled(bool enabled)
{
    m_autoUpdateEnabled = enabled;
    if (enabled && m_sequenceKind == AdbSequenceKind::None) {
        m_autoUpdateTimer.start(kAutoUpdateIntervalMs);
    } else {
        m_autoUpdateTimer.stop();
    }
}

void AdbSequencer::refreshDevices()
{
    if (checkAdbRun()) {
        return;
    }
    emit logMessage("update devices...", false);
    m_adb.execute("", QStringList() << "devices");
}

void AdbSequencer::execAdbCommand(const QString &cmd)
{
    if (checkAdbRun()) {
        return;
    }
    emit logMessage("adb " + cmd, false);
#if QT_VERSION >= QT_VERSION_CHECK(5, 15, 0)
    m_adb.execute(currentSerial(), cmd.split(" ", Qt::SkipEmptyParts));
#else
    m_adb.execute(currentSerial(), cmd.split(" ", QString::SkipEmptyParts));
#endif
}

void AdbSequencer::killAdb()
{
    m_adb.kill();
}

void AdbSequencer::startAdbd()
{
    if (checkAdbRun()) {
        return;
    }
    emit logMessage("start devices adbd...", false);
    // adb tcpip 5555
    QStringList adbArgs;
    adbArgs << "tcpip";
    adbArgs << "5555";
    m_adb.execute(currentSerial(), adbArgs);
}

void AdbSequencer::getDeviceIp()
{
    if (checkAdbRun()) {
        return;
    }
    emit logMessage("get ip...", false);
    beginManagedSequence(AdbSequenceKind::ManualGetIp, currentSerial());
    m_sequenceStage = AdbSequenceStage::GetIpIfconfig;
    scheduleSequenceStep();
}

void AdbSequencer::connectWireless()
{
    if (checkAdbRun()) {
        return;
    }
    const QString ip = currentIp();
    if (ip.isEmpty()) {
        emit logMessage("error: device ip is null", false);
        return;
    }
    const QString addr = buildWirelessAddress(ip);
    if (addr.isEmpty()) {
        emit logMessage("error: device port is null", false);
        return;
    }
    startWirelessConnectSequence(addr, false);
}

void AdbSequencer::disconnectWireless()
{
    if (checkAdbRun()) {
        return;
    }
    QString addr = currentIp();
    emit logMessage("wireless disconnect...", false);
    QStringList adbArgs;
    adbArgs << "disconnect";
    adbArgs << addr;
    m_adb.execute("", adbArgs);
}

void AdbSequencer::startOneClickConnect(bool wifi)
{
    if (checkAdbRun()) {
        return;
    }
    qsc::IDeviceManage::getInstance().disconnectAllDevice();
    beginManagedSequence(wifi ? AdbSequenceKind::OneClickWifi : AdbSequenceKind::OneClickUsb);
    m_sequenceStage = AdbSequenceStage::RefreshForUsb;
    emit logMessage("update devices...", false);
    scheduleSequenceStep();
}

QString AdbSequencer::buildWirelessAddress(const QString &ip) const
{
    QString addr = ip.trimmed();
    const QString port = m_host.wirelessPort ? m_host.wirelessPort() : QString();
    if (!port.isEmpty()) {
        addr += ":";
        addr += port;
    } else {
        return QString();
    }
    return addr;
}

void AdbSequencer::startWirelessConnectSequence(const QString &addr, bool forOneClickWifi)
{
    if (!forOneClickWifi) {
        beginManagedSequence(AdbSequenceKind::ManualConnect);
    }
    m_sequenceAddress = addr;
    m_connectAttempts = 0;
    emit logMessage("wireless connect...", false);
    m_sequenceStage = AdbSequenceStage::ConnectProbe;
    scheduleSequenceStep();
}

bool AdbSequencer::checkAdbRun()
{
    if (m_adb.isRunning() || m_sequenceKind != AdbSequenceKind::None) {
        emit logMessage("wait for the end of the current command to run", true);
        return true;
    }
    return false;
}

bool AdbSequencer::isAdbConnectSuccess(qsc::AdbProcess::ADB_EXEC_RESULT processResult, const QString &stdOut)
{
    if (qsc::AdbProcess::AER_SUCCESS_EXEC != processResult) {
        return false;
    }
    const QString out = stdOut.trimmed();
    if (out.contains(QStringLiteral("failed"), Qt::CaseInsensitive)
        || out.contains(QStringLiteral("cannot"), Qt::CaseInsensitive)
        || out.contains(QStringLiteral("unable"), Qt::CaseInsensitive)
        || out.contains(QStringLiteral("error"), Qt::CaseInsensitive)) {
        return false;
    }
    return out.contains(QStringLiteral("connected to"), Qt::CaseInsensitive);
}

void AdbSequencer::beginManagedSequence(AdbSequenceKind kind, const QString &serial)
{
    ++m_sequenceId;
    m_sequenceKind = kind;
    m_sequenceStage = AdbSequenceStage::Idle;
    m_sequenceSerial = serial;
    m_sequenceAddress.clear();
    m_connectAttempts = 0;
    if (m_autoUpdateTimer.isActive()) {
        m_autoUpdateTimer.stop();
    }
    emit busyChanged(true);
}

void AdbSequencer::finishManagedSequence()
{
    const bool wasActive = m_sequenceKind != AdbSequenceKind::None;
    m_sequenceKind = AdbSequenceKind::None;
    m_sequenceStage = AdbSequenceStage::Idle;
    m_sequenceSerial.clear();
    m_sequenceAddress.clear();
    m_connectAttempts = 0;
    ++m_sequenceId;
    if (wasActive && m_autoUpdateEnabled && !m_autoUpdateTimer.isActive()) {
        m_autoUpdateTimer.start(kAutoUpdateIntervalMs);
    }
    if (wasActive) {
        emit busyChanged(false);
    }
}

void AdbSequencer::handleAdbResult(qsc::AdbProcess::ADB_EXEC_RESULT processResult)
{
    const QStringList args = m_adb.arguments();

    switch (processResult) {
    case qsc::AdbProcess::AER_ERROR_START:
        break;
    case qsc::AdbProcess::AER_SUCCESS_START:
        emit logMessage("adb run", false);
        break;
    case qsc::AdbProcess::AER_ERROR_MISSING_BINARY:
        emit logMessage("adb not found", true);
        break;
    case qsc::AdbProcess::AER_ERROR_EXEC:
        break;
    case qsc::AdbProcess::AER_SUCCESS_EXEC:
        if (args.contains("devices")) {
            emit devicesUpdated(m_adb.getDevicesSerialFromStdOut());
        }
        break;
    }

    if (qsc::AdbProcess::AER_SUCCESS_START == processResult) {
        // 进程刚启动，不是命令执行完成，不能推进状态机
        return;
    }

    if (m_sequenceKind != AdbSequenceKind::None) {
        advanceManagedSequence(processResult);
        return;
    }

    // 非状态机命令（刷新按钮、adb 命令透传等）的兼容处理
    const bool success = (qsc::AdbProcess::AER_SUCCESS_EXEC == processResult);
    if (success && args.contains("ip") && args.contains("-4") && args.contains("addr")) {
        const QString ip = m_adb.getDeviceIPByIpFromStdOut();
        if (ip.isEmpty()) {
            emit logMessage("ip not find, connect to wifi?", true);
        } else {
            emit ipResolved(ip);
        }
    } else if (success && args.contains("ifconfig") && args.contains("wlan0")) {
        const QString ip = m_adb.getDeviceIPFromStdOut();
        if (ip.isEmpty()) {
            emit logMessage("ip not find, connect to wifi?", true);
        } else {
            emit ipResolved(ip);
        }
    } else if (success && args.contains("show") && args.contains("wlan0")) {
        const QString ip = m_adb.getDeviceIPFromStdOut();
        if (ip.isEmpty()) {
            emit logMessage("ip not find, connect to wifi?", true);
        } else {
            emit ipResolved(ip);
        }
    } else if (success && (args.contains("connect") || args.contains("disconnect"))) {
        // 连接/断开成功后自动刷新设备列表
        if (!args.contains("connect")
            || isAdbConnectSuccess(processResult, m_adb.getStdOut() + m_adb.getErrorOut())) {
            QTimer::singleShot(0, this, [this]() {
                if (m_sequenceKind == AdbSequenceKind::None && !m_adb.isRunning()) {
                    refreshDevices();
                }
            });
        }
    } else if (qsc::AdbProcess::AER_ERROR_EXEC == processResult
               && args.contains("ifconfig") && args.contains("wlan0")) {
        // 旧设备/系统 ifconfig 不可用时尝试 ip -4 addr show wlan0
        const QString serial = currentSerial();
        QTimer::singleShot(0, this, [this, serial]() {
            if (m_sequenceKind == AdbSequenceKind::None && !m_adb.isRunning()) {
                m_adb.execute(serial, QStringList() << "shell" << "ip" << "-4" << "addr" << "show" << "wlan0");
            }
        });
    }
}

void AdbSequencer::advanceManagedSequence(qsc::AdbProcess::ADB_EXEC_RESULT processResult)
{
    if (qsc::AdbProcess::AER_ERROR_MISSING_BINARY == processResult) {
        finishManagedSequence();
        return;
    }
    const bool ok = (qsc::AdbProcess::AER_SUCCESS_EXEC == processResult);

    switch (m_sequenceStage) {
    case AdbSequenceStage::RefreshForUsb: {
        if (!ok) {
            qWarning() << "update devices failed";
            finishManagedSequence();
            return;
        }
        const int firstUsbDevice = m_host.findDeviceIndex ? m_host.findDeviceIndex(false) : -1;
        if (-1 == firstUsbDevice) {
            qWarning() << "No use device is found!";
            finishManagedSequence();
            return;
        }
        const QString serial = m_host.serialAt ? m_host.serialAt(firstUsbDevice) : QString();
        emit deviceSelected(serial);
        m_sequenceSerial = serial;
        if (m_sequenceKind == AdbSequenceKind::OneClickUsb) {
            finishManagedSequence();
            emit startServerRequested();
            return;
        }
        m_sequenceStage = AdbSequenceStage::GetIpIfconfig;
        emit logMessage("get ip...", false);
        scheduleSequenceStep();
        return;
    }
    case AdbSequenceStage::GetIpIfconfig: {
        const QString ip = ok ? m_adb.getDeviceIPFromStdOut() : QString();
        if (ip.isEmpty()) {
            // 兼容新版 Android：ifconfig 输出格式不匹配或命令不可用时改用 ip -4 addr show wlan0
            m_sequenceStage = AdbSequenceStage::GetIpIpCommand;
            scheduleSequenceStep();
            return;
        }
        emit ipResolved(ip);
        if (m_sequenceKind == AdbSequenceKind::ManualGetIp) {
            finishManagedSequence();
            return;
        }
        if (m_sequenceKind == AdbSequenceKind::OneClickWifi) {
            m_sequenceStage = AdbSequenceStage::EnableTcpip;
            emit logMessage("start devices adbd...", false);
            scheduleSequenceStep();
        } else {
            finishManagedSequence();
        }
        return;
    }
    case AdbSequenceStage::GetIpIpCommand: {
        const QString ip = ok ? m_adb.getDeviceIPByIpFromStdOut() : QString();
        if (ip.isEmpty()) {
            emit logMessage("ip not find, connect to wifi?", true);
            finishManagedSequence();
            return;
        }
        emit ipResolved(ip);
        if (m_sequenceKind == AdbSequenceKind::ManualGetIp) {
            finishManagedSequence();
            return;
        }
        if (m_sequenceKind == AdbSequenceKind::OneClickWifi) {
            m_sequenceStage = AdbSequenceStage::EnableTcpip;
            emit logMessage("start devices adbd...", false);
            scheduleSequenceStep();
        } else {
            finishManagedSequence();
        }
        return;
    }
    case AdbSequenceStage::EnableTcpip: {
        if (!ok) {
            emit logMessage("start adbd failed", true);
            finishManagedSequence();
            return;
        }
        const QString ip = currentIp();
        const QString addr = buildWirelessAddress(ip);
        if (ip.isEmpty() || addr.isEmpty()) {
            emit logMessage("ip not find, connect to wifi?", true);
            finishManagedSequence();
            return;
        }
        startWirelessConnectSequence(addr, true);
        return;
    }
    case AdbSequenceStage::ConnectProbe: {
        const QString state = ok ? m_adb.getDeviceStateFromStdOut(m_sequenceAddress) : QString();
        if (0 == state.compare(QStringLiteral("offline"), Qt::CaseInsensitive)) {
            emit logMessage("wireless disconnect...", false);
            m_sequenceStage = AdbSequenceStage::DisconnectOffline;
            scheduleSequenceStep();
            return;
        }
        m_sequenceStage = AdbSequenceStage::ConnectAdb;
        scheduleSequenceStep();
        return;
    }
    case AdbSequenceStage::DisconnectOffline: {
        m_sequenceStage = AdbSequenceStage::ConnectAdb;
        scheduleSequenceStep();
        return;
    }
    case AdbSequenceStage::ConnectAdb: {
        if (isAdbConnectSuccess(processResult, m_adb.getStdOut() + m_adb.getErrorOut())) {
            m_connectAttempts = 0;
            if (m_sequenceKind == AdbSequenceKind::OneClickWifi) {
                m_sequenceStage = AdbSequenceStage::RefreshForWifi;
                scheduleSequenceStep();
            } else if (m_sequenceKind == AdbSequenceKind::ManualConnect) {
                m_sequenceStage = AdbSequenceStage::RefreshAfterConnect;
                scheduleSequenceStep();
            } else {
                finishManagedSequence();
            }
            return;
        }
        ++m_connectAttempts;
        if (m_connectAttempts < kMaxConnectAttempts) {
            // adbd 重启/网络尚未就绪：等待后重新探测状态并重连
            m_sequenceStage = AdbSequenceStage::ConnectProbe;
            scheduleSequenceStep(kConnectRetryDelayMs);
            return;
        }
        const QString detail = (m_adb.getStdOut() + " " + m_adb.getErrorOut()).trimmed();
        emit logMessage(QStringLiteral("wireless connect failed") + (detail.isEmpty() ? QString() : QStringLiteral(": ") + detail), true);
        finishManagedSequence();
        return;
    }
    case AdbSequenceStage::RefreshForWifi: {
        if (!ok) {
            qWarning() << "No wifi device is found!";
            finishManagedSequence();
            return;
        }
        int firstWifiDevice = m_sequenceAddress.isEmpty() || !m_host.findSerialIndex
                                  ? -1
                                  : m_host.findSerialIndex(m_sequenceAddress);
        if (-1 == firstWifiDevice && m_host.findDeviceIndex) {
            firstWifiDevice = m_host.findDeviceIndex(true);
        }
        if (-1 == firstWifiDevice) {
            qWarning() << "No wifi device is found!";
            finishManagedSequence();
            return;
        }
        const QString serial = m_host.serialAt ? m_host.serialAt(firstWifiDevice) : QString();
        emit deviceSelected(serial);
        finishManagedSequence();
        emit startServerRequested();
        return;
    }
    case AdbSequenceStage::RefreshAfterConnect: {
        if (m_sequenceKind == AdbSequenceKind::ManualConnect) {
            const int index = m_host.findSerialIndex ? m_host.findSerialIndex(m_sequenceAddress) : -1;
            if (index >= 0) {
                emit deviceSelected(m_sequenceAddress);
            }
        }
        finishManagedSequence();
        return;
    }
    default:
        return;
    }
}

void AdbSequencer::scheduleSequenceStep(int delayMs)
{
    const quint64 token = m_sequenceId;
    QTimer::singleShot(delayMs, this, [this, token]() {
        if (token != m_sequenceId || m_sequenceKind == AdbSequenceKind::None) {
            return;
        }
        executeSequenceStage();
    });
}

void AdbSequencer::executeSequenceStage()
{
    if (m_sequenceKind == AdbSequenceKind::None) {
        return;
    }
    if (m_adb.isRunning()) {
        scheduleSequenceStep(100);
        return;
    }
    switch (m_sequenceStage) {
    case AdbSequenceStage::RefreshForUsb:
    case AdbSequenceStage::ConnectProbe:
    case AdbSequenceStage::RefreshForWifi:
    case AdbSequenceStage::RefreshAfterConnect:
        m_adb.execute("", QStringList() << "devices");
        break;
    case AdbSequenceStage::GetIpIfconfig:
        m_adb.execute(m_sequenceSerial, QStringList() << "shell" << "ifconfig" << "wlan0");
        break;
    case AdbSequenceStage::GetIpIpCommand:
        m_adb.execute(m_sequenceSerial, QStringList() << "shell" << "ip" << "-4" << "addr" << "show" << "wlan0");
        break;
    case AdbSequenceStage::EnableTcpip:
        m_adb.execute(m_sequenceSerial, QStringList() << "tcpip" << "5555");
        break;
    case AdbSequenceStage::DisconnectOffline:
        m_adb.execute("", QStringList() << "disconnect" << m_sequenceAddress);
        break;
    case AdbSequenceStage::ConnectAdb:
        m_adb.execute("", QStringList() << "connect" << m_sequenceAddress);
        break;
    default:
        break;
    }
}
