#include "transportclassifier.h"

#include <QRegularExpression>

#include <algorithm>

namespace
{

bool isMdnsSerial(const QString &serial)
{
    return serial.contains(QStringLiteral("_adb-tls-connect._tcp"), Qt::CaseInsensitive)
            || serial.contains(QStringLiteral("_adb-tls-pairing._tcp"), Qt::CaseInsensitive);
}

} // namespace

bool isNetworkAdbSerial(const QString &serial)
{
    if (serial.contains(QLatin1Char(':'))) {
        return true;
    }
    return isMdnsSerial(serial);
}

QString extractSerialIp(const QString &serial)
{
    static const QRegularExpression re(
        QStringLiteral("^((?:25[0-5]|2[0-4][0-9]|[01]?[0-9][0-9]?)(?:\\.(?:25[0-5]|2[0-4][0-9]|[01]?[0-9][0-9]?)){3}):[0-9]{1,5}$"));
    const QRegularExpressionMatch match = re.match(serial);
    if (!match.hasMatch()) {
        return QString();
    }
    return match.captured(1);
}

QString parseInterfaceNameForIp(const QString &ipOutput, const QString &ip)
{
    if (ipOutput.isEmpty() || ip.isEmpty()) {
        return QString();
    }
    static const QRegularExpression lineRe(
        QStringLiteral("^\\s*[0-9]+:\\s+([^\\s:@]+)(?:@[^\\s:]+)?\\s+inet\\s+([0-9.]+)/"));
    const QStringList lines = ipOutput.split(QLatin1Char('\n'));
    for (const QString &line : lines) {
        const QRegularExpressionMatch match = lineRe.match(line);
        if (match.hasMatch() && match.captured(2) == ip) {
            return match.captured(1);
        }
    }
    return QString();
}

DeviceTransport transportFromInterfaceName(const QString &interfaceName)
{
    const QString name = interfaceName.trimmed().toLower();
    if (name.isEmpty()) {
        return DeviceTransport::Unknown;
    }
    if (name.startsWith(QStringLiteral("wlan")) || name.startsWith(QStringLiteral("wifi"))
        || name.startsWith(QStringLiteral("swlan")) || name.startsWith(QStringLiteral("p2p"))) {
        return DeviceTransport::Wifi;
    }
    if (name.startsWith(QStringLiteral("eth")) || name.startsWith(QStringLiteral("usb"))
        || name.startsWith(QStringLiteral("en")) || name.startsWith(QStringLiteral("rndis"))) {
        return DeviceTransport::Wired;
    }
    return DeviceTransport::Unknown;
}

DeviceTransport initialTransportForSerial(const QString &serial)
{
    const QString trimmed = serial.trimmed();
    if (trimmed.isEmpty()) {
        return DeviceTransport::Unknown;
    }
    if (isMdnsSerial(trimmed)) {
        return DeviceTransport::Wifi;
    }
    if (isNetworkAdbSerial(trimmed)) {
        return DeviceTransport::Unknown;
    }
    return DeviceTransport::Usb;
}

int transportRank(DeviceTransport transport)
{
    switch (transport) {
    case DeviceTransport::Usb:
        return 0;
    case DeviceTransport::Wired:
        return 1;
    case DeviceTransport::Unknown:
        return 2;
    case DeviceTransport::Wifi:
        return 3;
    }
    return 2;
}

QStringList sortSerialsByTransport(const QStringList &serials, const QHash<QString, DeviceTransport> &transports)
{
    QStringList sorted = serials;
    std::stable_sort(sorted.begin(), sorted.end(), [&transports](const QString &left, const QString &right) {
        const int leftRank = transportRank(transports.value(left, DeviceTransport::Unknown));
        const int rightRank = transportRank(transports.value(right, DeviceTransport::Unknown));
        return leftRank < rightRank;
    });
    return sorted;
}

QString transportTag(DeviceTransport transport, const QString &interfaceName)
{
    Q_UNUSED(interfaceName);
    switch (transport) {
    case DeviceTransport::Usb:
        return QStringLiteral(" [USB]");
    case DeviceTransport::Wired:
        return QStringLiteral(" [有线]");
    case DeviceTransport::Wifi:
        return QStringLiteral(" [Wi-Fi]");
    case DeviceTransport::Unknown:
        break;
    }
    return QString();
}
