#include "devicelistmodel.h"

#include <QDebug>

#include "config.h"

DeviceListController::DeviceListController(QObject *parent) : QObject(parent)
{
    m_probeTimer.setSingleShot(true);
    connect(&m_probeTimer, &QTimer::timeout, this, [this]() {
        if (!m_probeRunning) {
            return;
        }
        m_probeAdb.kill();
        finishTransportProbe(qsc::AdbProcess::AER_ERROR_EXEC);
    });
    connect(&m_probeAdb, &qsc::AdbProcess::adbProcessResult, this,
            [this](qsc::AdbProcess::ADB_EXEC_RESULT result) { finishTransportProbe(result); });
}

DeviceListController::~DeviceListController()
{
    m_probeTimer.stop();
    disconnect(&m_probeAdb, nullptr, this, nullptr);
    m_probeRunning = false;
    if (m_probeAdb.isRunning()) {
        m_probeAdb.kill();
    }
}

void DeviceListController::updateDeviceSerials(const QStringList &serials)
{
    m_serials = serials;
    // 清理已下线设备的缓存与探测状态，重新出现时允许再次探测
    const QStringList oldKeys = m_transportKinds.keys();
    for (const QString &serial : oldKeys) {
        if (!m_serials.contains(serial)) {
            m_transportKinds.remove(serial);
            m_transportInterfaces.remove(serial);
        }
    }
    const QStringList oldProbed = m_probed.values();
    for (const QString &serial : oldProbed) {
        if (!m_serials.contains(serial)) {
            m_probed.remove(serial);
        }
    }
    const QStringList oldQueued = m_probeQueue;
    for (const QString &serial : oldQueued) {
        if (!m_serials.contains(serial)) {
            m_probeQueue.removeAll(serial);
        }
    }

    for (const QString &serial : m_serials) {
        if (m_probed.contains(serial)) {
            continue;
        }
        const DeviceTransport initial = initialTransportForSerial(serial);
        if (initial != DeviceTransport::Unknown) {
            m_transportKinds.insert(serial, initial);
            m_probed.insert(serial);
            continue;
        }
        if (!extractSerialIp(serial).isEmpty()) {
            if (!m_probeQueue.contains(serial)) {
                m_probeQueue.append(serial);
            }
            continue;
        }
        // host:port 等无法按 IP 匹配网卡的地址：保留 Unknown，不做无谓探测
        m_transportKinds.insert(serial, DeviceTransport::Unknown);
        m_probed.insert(serial);
    }

    emit devicesChanged();
    startNextTransportProbe();
}

QStringList DeviceListController::sortedSerials() const
{
    return sortSerialsByTransport(m_serials, m_transportKinds);
}

DeviceTransport DeviceListController::transportOf(const QString &serial) const
{
    return m_transportKinds.value(serial, initialTransportForSerial(serial));
}

QString DeviceListController::displayText(const QString &serial) const
{
    QString text = Config::getInstance().getNickName(serial) + "-" + serial;
    const DeviceTransport transport = transportOf(serial);
    text += transportTag(transport, m_transportInterfaces.value(serial));
    return text;
}

QString DeviceListController::preferredSerial()
{
    QString preferred = m_userSelected ? m_selectedSerial : QString();
    if (!preferred.isEmpty() && !sortedSerials().contains(preferred)) {
        m_selectedSerial.clear();
        m_userSelected = false;
        preferred.clear();
    }
    return preferred;
}

void DeviceListController::setSelectedSerial(const QString &serial, bool userSelected)
{
    const bool changed = (m_selectedSerial != serial) || (m_userSelected != userSelected);
    m_selectedSerial = serial;
    m_userSelected = userSelected;
    if (changed) {
        emit selectionChanged(m_selectedSerial);
    }
}

void DeviceListController::clearSelection()
{
    setSelectedSerial(QString(), false);
}

int DeviceListController::findDeviceFromSerialBox(bool wifi) const
{
    const QStringList sorted = sortedSerials();
    int fallback = -1;
    for (int i = 0; i < sorted.size(); ++i) {
        const QString serial = sorted.at(i);
        const DeviceTransport transport = transportOf(serial);
        if (!wifi) {
            // USB（以及未探测成功的非网络序列号）优先
            if (DeviceTransport::Usb == transport || !isNetworkAdbSerial(serial)) {
                return i;
            }
            continue;
        }
        // 无线一键连接的目标应为 wlan0；已识别的有线地址绝不能被选中
        if (DeviceTransport::Wifi == transport) {
            return i;
        }
        if (fallback < 0 && isNetworkAdbSerial(serial) && DeviceTransport::Wired != transport) {
            fallback = i;
        }
    }
    return wifi ? fallback : -1;
}

void DeviceListController::startNextTransportProbe()
{
    if (m_probeRunning) {
        return;
    }
    if (m_probeAdb.isRunning()) {
        QTimer::singleShot(50, this, [this]() { startNextTransportProbe(); });
        return;
    }
    while (!m_probeQueue.isEmpty()) {
        const QString serial = m_probeQueue.takeFirst();
        if (!m_serials.contains(serial) || m_probed.contains(serial)) {
            continue;
        }
        m_probeSerial = serial;
        m_probeRunning = true;
        m_probed.insert(serial);
        m_probeTimer.start(2000);
        m_probeAdb.execute(serial, QStringList() << "shell" << "ip" << "-o" << "-4" << "addr" << "show");
        return;
    }
}

void DeviceListController::finishTransportProbe(qsc::AdbProcess::ADB_EXEC_RESULT processResult)
{
    if (!m_probeRunning) {
        return;
    }
    if (qsc::AdbProcess::AER_SUCCESS_START == processResult) {
        return;
    }
    m_probeTimer.stop();
    m_probeRunning = false;
    const QString serial = m_probeSerial;
    m_probeSerial.clear();

    DeviceTransport transport = DeviceTransport::Unknown;
    QString interfaceName;
    if (qsc::AdbProcess::AER_SUCCESS_EXEC == processResult) {
        interfaceName = parseInterfaceNameForIp(m_probeAdb.getStdOut(), extractSerialIp(serial));
        transport = transportFromInterfaceName(interfaceName);
    }
    if (m_serials.contains(serial)) {
        m_transportKinds.insert(serial, transport);
        if (interfaceName.isEmpty()) {
            m_transportInterfaces.remove(serial);
        } else {
            m_transportInterfaces.insert(serial, interfaceName);
        }
        qInfo() << "device transport:" << serial << "interface:" << interfaceName
                << "tag:" << transportTag(transport, interfaceName);
        emit devicesChanged();
    }
    startNextTransportProbe();
}
