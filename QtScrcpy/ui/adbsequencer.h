#ifndef ADBSEQUENCER_H
#define ADBSEQUENCER_H

#include <QObject>
#include <QString>
#include <QStringList>
#include <QTimer>

#include <functional>

#include "adbprocess.h"

// 一键连接 / 无线连接 / 获取 IP 的异步状态机（由 adb 结果信号推进）。
// 持有 adb 进程与自动刷新定时器；不直接引用 UI，通过 Host 回调读取当前设备/IP/端口，
// 通过信号把日志、解析出的 IP、设备列表刷新、选中设备与启动服务请求通知 Dialog。
class AdbSequencer : public QObject
{
    Q_OBJECT
public:
    // Dialog 注入的 UI 状态读取回调（均为同步、无副作用或仅更新 UI 的轻量操作）
    struct Host
    {
        std::function<QString()> currentSerial;           // 当前选中设备序列号（已 trim）
        std::function<QString()> currentIp;               // 无线 IP 输入框文本（已 trim）
        std::function<QString()> wirelessPort;            // 无线端口（输入框文本或占位文本，已 trim）
        std::function<int(bool wifi)> findDeviceIndex;    // 排序后设备列表中第一个 USB/Wi-Fi 设备下标
        std::function<int(const QString &serial)> findSerialIndex;
        std::function<QString(int index)> serialAt;
    };

    explicit AdbSequencer(QObject *parent = nullptr);
    ~AdbSequencer();

    void setHost(const Host &host) { m_host = host; }

    // 自动刷新开关（对应 auto update 复选框；序列执行期间暂停，结束后按开关恢复）
    void setAutoUpdateEnabled(bool enabled);

    // 普通刷新设备列表（刷新按钮 / 自动刷新定时器）
    void refreshDevices();
    // 透传执行任意 adb 命令（adb 命令输入框）
    void execAdbCommand(const QString &cmd);
    void killAdb();
    void startAdbd();          // adb tcpip 5555
    void getDeviceIp();        // 获取当前设备 IP
    void connectWireless();    // 用当前 IP/端口发起无线连接
    void disconnectWireless();
    // 一键连接（false=USB，true=Wi-Fi）
    void startOneClickConnect(bool wifi);

    QString buildWirelessAddress(const QString &ip) const;
    bool isRunning();

signals:
    void logMessage(const QString &log, bool newLine);
    void ipResolved(const QString &ip);
    void devicesUpdated(const QStringList &serials);
    void startServerRequested();
    void deviceSelected(const QString &serial);
    void busyChanged(bool busy);

private:
    enum class AdbSequenceKind
    {
        None,
        OneClickUsb,
        OneClickWifi,
        ManualConnect,
        ManualGetIp,
    };

    enum class AdbSequenceStage
    {
        Idle,
        RefreshForUsb,
        GetIpIfconfig,
        GetIpIpCommand,
        EnableTcpip,
        ConnectProbe,
        DisconnectOffline,
        ConnectAdb,
        RefreshForWifi,
        RefreshAfterConnect,
    };

    QString currentSerial() const;
    QString currentIp() const;
    bool checkAdbRun();
    static bool isAdbConnectSuccess(qsc::AdbProcess::ADB_EXEC_RESULT processResult, const QString &stdOut);
    void startWirelessConnectSequence(const QString &addr, bool forOneClickWifi);
    void beginManagedSequence(AdbSequenceKind kind, const QString &serial = QString());
    void finishManagedSequence();
    void handleAdbResult(qsc::AdbProcess::ADB_EXEC_RESULT processResult);
    void advanceManagedSequence(qsc::AdbProcess::ADB_EXEC_RESULT processResult);
    void scheduleSequenceStep(int delayMs = 0);
    void executeSequenceStage();

    Host m_host;
    qsc::AdbProcess m_adb;
    QTimer m_autoUpdateTimer;
    bool m_autoUpdateEnabled = false;
    AdbSequenceKind m_sequenceKind = AdbSequenceKind::None;
    AdbSequenceStage m_sequenceStage = AdbSequenceStage::Idle;
    QString m_sequenceSerial;
    QString m_sequenceAddress;
    int m_connectAttempts = 0;
    quint64 m_sequenceId = 0;
};

#endif // ADBSEQUENCER_H
