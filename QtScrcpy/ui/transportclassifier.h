#ifndef TRANSPORTCLASSIFIER_H
#define TRANSPORTCLASSIFIER_H

#include <QHash>
#include <QString>
#include <QStringList>

// 设备列表的 adb 传输类型分类（QtCore-only，可单测）。
// 排序优先级：USB > 有线以太网 > 未探测/未知 > Wi-Fi，保证默认优先有线。
enum class DeviceTransport
{
    Unknown = 0,
    Wifi,
    Wired,
    Usb,
};

// 是否为网络 adb 序列号（IPv4:port、host:port 或 Android 11+ mDNS 服务名）
bool isNetworkAdbSerial(const QString &serial);
// 提取 IPv4:port 中的 IPv4；非 IPv4:port 或 mDNS 返回空
QString extractSerialIp(const QString &serial);
// 从 `ip -o -4 addr show` 输出中找出拥有指定 IPv4 的网卡名（如 eth0 / wlan0）
QString parseInterfaceNameForIp(const QString &ipOutput, const QString &ip);
// 网卡名 -> 传输类型（eth*/usb*/en*/rndis* 为有线，wlan*/wifi*/p2p* 为无线）
DeviceTransport transportFromInterfaceName(const QString &interfaceName);
// 未探测前的初始分类：普通序列号 -> USB；mDNS 无线调试 -> Wi-Fi；IPv4/host:port -> Unknown
DeviceTransport initialTransportForSerial(const QString &serial);
int transportRank(DeviceTransport transport);
// 按优先级稳定排序；同级别保持输入顺序
QStringList sortSerialsByTransport(const QStringList &serials, const QHash<QString, DeviceTransport> &transports);
// 列表展示后缀：USB -> " [USB]"、有线 -> " [有线]"、Wi-Fi -> " [Wi-Fi]"；Unknown 返回空
QString transportTag(DeviceTransport transport, const QString &interfaceName = QString());

#endif // TRANSPORTCLASSIFIER_H
