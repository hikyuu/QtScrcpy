#ifndef DEVICELISTMODEL_H
#define DEVICELISTMODEL_H

#include <QHash>
#include <QObject>
#include <QSet>
#include <QStringList>
#include <QTimer>

#include "adbprocess.h"
#include "transportclassifier.h"

// 设备列表控制器：维护 adb devices 序列号、传输类型缓存/探测与用户选择状态。
// 不直接读写 UI：列表变化发 devicesChanged，Dialog 据此重建下拉框与设备列表。
class DeviceListController : public QObject
{
    Q_OBJECT
public:
    explicit DeviceListController(QObject *parent = nullptr);
    ~DeviceListController();

    // 用最新一次 `adb devices` 解析出的序列号刷新（清理离线缓存、排队探测未知网卡）
    void updateDeviceSerials(const QStringList &serials);

    // 当前设备列表（按传输类型优先级排序：USB > 有线 > 未知 > Wi-Fi）
    QStringList sortedSerials() const;
    const QStringList &rawSerials() const { return m_serials; }
    QString displayText(const QString &serial) const;
    DeviceTransport transportOf(const QString &serial) const;

    // 用户显式选择（下拉框激活 / 双击连接）
    QString selectedSerial() const { return m_selectedSerial; }
    bool isUserSelected() const { return m_userSelected; }
    // 当前应默认选中的序列号：用户选择优先（不存在时清除），否则返回空
    QString preferredSerial();
    void setSelectedSerial(const QString &serial, bool userSelected = true);
    void clearSelection();

    // 在排序后的设备列表中找第一个 USB / Wi-Fi 设备下标（-1 未找到）
    int findDeviceFromSerialBox(bool wifi) const;

signals:
    void devicesChanged();
    void selectionChanged(const QString &serial);

private:
    void startNextTransportProbe();
    void finishTransportProbe(qsc::AdbProcess::ADB_EXEC_RESULT processResult);

    // 设备网卡类型探测使用独立 adb 进程，避免与连接/刷新状态机抢 adb 进程
    qsc::AdbProcess m_probeAdb;
    QTimer m_probeTimer;
    QStringList m_serials;
    QHash<QString, DeviceTransport> m_transportKinds;
    QHash<QString, QString> m_transportInterfaces;
    QSet<QString> m_probed;
    QStringList m_probeQueue;
    QString m_probeSerial;
    bool m_probeRunning = false;
    QString m_selectedSerial;
    bool m_userSelected = false;
};

#endif // DEVICELISTMODEL_H
