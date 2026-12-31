#ifndef DIALOG_H
#define DIALOG_H

#include <QWidget>
#include <QPointer>
#include <QHash>
#include <QSet>
#include <QMessageBox>
#include <QMenu>
#include <QMutex>
#include <QSystemTrayIcon>
#include <QListWidget>
#include <QTimer>


#include "adbprocess.h"
#include "../QtScrcpyCore/include/QtScrcpyCore.h"
#include "../cli/cliuiadapter.h"
#include "audio/audiooutput.h"
#include "autoscriptcoordinator.h"
#include "transportclassifier.h"

#ifdef Q_OS_WIN32
#include "../util/winutils.h"
#endif
namespace Ui
{
    class Widget;
}

class QYUVOpenGLWidget;
class CliController;
class VideoForm;
class Dialog : public QWidget, public CliUiAdapter
{
    Q_OBJECT

public:
    explicit Dialog(QWidget *parent = 0);
    ~Dialog();

    void outLog(const QString &log, bool newLine = true);
    bool filterLog(const QString &log);

    // 按当前 UI / config.ini 的设置组装连接参数（serial 由参数指定）
    qsc::DeviceParams buildDeviceParams(const QString &serial) override;
    // 是否为 MOBA 模式脚本（脚本顶层 "moba": true）
    static bool isMobaScript(const QString &script);

private slots:
    void onDeviceConnected(bool success, const QString& serial, const QString& deviceName, const QSize& size);
    void onDeviceDisconnected(QString serial);
    void on_updateDevice_clicked();
    void on_startServerBtn_clicked();
    void on_stopServerBtn_clicked();
    void on_wirelessConnectBtn_clicked();
    void on_startAdbdBtn_clicked();
    void on_getIPBtn_clicked();
    void on_wirelessDisConnectBtn_clicked();
    void on_selectRecordPathBtn_clicked();
    void on_recordPathEdt_textChanged(const QString &arg1);
    void on_adbCommandBtn_clicked();
    void on_stopAdbBtn_clicked();
    void on_clearOut_clicked();
    void on_stopAllServerBtn_clicked();
    void on_refreshGameScriptBtn_clicked();
    void on_applyScriptBtn_clicked();
    void on_recordScreenCheck_clicked(bool checked);
    void on_usbConnectBtn_clicked();
    void on_wifiConnectBtn_clicked();
    void on_connectedPhoneList_itemDoubleClicked(QListWidgetItem *item);
    void on_historyAddressList_itemDoubleClicked(QListWidgetItem *item);
    void on_updateNameBtn_clicked();
    void on_useSingleModeCheck_clicked();
    void on_serialBox_currentIndexChanged(const QString &arg1);

    void on_startAudioBtn_clicked();

    void on_stopAudioBtn_clicked();

    void on_installSndcpyBtn_clicked();

    void on_autoUpdatecheckBox_toggled(bool checked);

    // 在 GUI 线程批量追加 outLog 缓冲
    void flushPendingOutLogs();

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

    bool checkAdbRun();
    void initUI();
    void updateBootConfig(bool toView = true);
    void reloadGameScriptList(bool preserveSelection);
    void syncGameScriptUi(const QString &serial, const QString &scriptFile);
    void applyScriptWindowUi(const QString &serial, const QString &script);
    void openKeyMapEditorFor(const QString &serial);
    void onKeyMapScriptSaved(const QString &serial, const QString &filePath, const QString &scriptText);
    void execAdbCmd();
    QString getGameScript(const QString &fileName);
    void onForegroundPackageChanged(const QString &serial, const QString &packageName);
    void slotActivated(QSystemTrayIcon::ActivationReason reason);
    int findDeviceFromeSerialBox(bool wifi);
    quint32 getBitRate();
    const QString &getServerPath();

    static bool isWirelessSerial(const QString &serial);
    static bool isAdbConnectSuccess(qsc::AdbProcess::ADB_EXEC_RESULT processResult, const QString &stdOut);
    void updateDeviceListFromStdOut();
    void refreshDeviceListDisplay();
    void startNextTransportProbe();
    void finishTransportProbe(qsc::AdbProcess::ADB_EXEC_RESULT processResult);
    QString deviceDisplayText(const QString &serial) const;
    QString buildWirelessAddress(const QString &ip) const;
    // 一键连接 / 无线连接 / 获取 IP 的异步状态机（由 adb 结果信号推进）
    void startOneClickConnect(bool wifi);
    void startWirelessConnectSequence(const QString &addr, bool forOneClickWifi);
    void beginManagedSequence(AdbSequenceKind kind, const QString &serial = QString());
    void finishManagedSequence();
    void handleAdbResult(qsc::AdbProcess::ADB_EXEC_RESULT processResult);
    void advanceManagedSequence(qsc::AdbProcess::ADB_EXEC_RESULT processResult);
    void scheduleSequenceStep(int delayMs = 0);
    void executeSequenceStage();

protected:
    void closeEvent(QCloseEvent *event);

private:
    Ui::Widget *ui;
    qsc::AdbProcess m_adb;
    // 设备网卡类型探测使用独立 adb 进程，避免与连接/刷新状态机抢 m_adb
    qsc::AdbProcess m_transportAdb;
    QTimer m_transportProbeTimer;
    QStringList m_deviceSerials;       // 最近一次 adb devices 的原始顺序
    QHash<QString, DeviceTransport> m_transportKinds;
    QHash<QString, QString> m_transportInterfaces;
    QSet<QString> m_transportProbed;
    QStringList m_transportProbeQueue;
    QString m_transportProbeSerial;
    bool m_transportProbeRunning = false;
    QString m_selectedSerial;          // 用户/连接流程明确选中的 serial，刷新列表时保留
    bool m_userSelectedSerial = false;
    QSystemTrayIcon *m_hideIcon;
    QMenu *m_menu;
    QAction *m_showWindow;
    QAction *m_quit;
    AudioOutput m_audioOutput;
    QTimer m_autoUpdatetimer;
    AdbSequenceKind m_sequenceKind = AdbSequenceKind::None;
    AdbSequenceStage m_sequenceStage = AdbSequenceStage::Idle;
    QString m_sequenceSerial;
    QString m_sequenceAddress;
    int m_connectAttempts = 0;
    quint64 m_sequenceId = 0;
    CliController *m_cliController = nullptr;
    QHash<QString, QPointer<VideoForm>> m_videoForms;
    // 各设备当前生效的键位脚本文件名（图形化编辑器据此定位要编辑的文件）
    QHash<QString, QString> m_deviceScriptFile;
    // 前台应用 → 脚本自动切换（防抖/候选/映射开关策略都在 coordinator 内）
    AutoScriptCoordinator m_autoScriptCoordinator;

    // outLog 跨线程缓冲：outLog 只入缓冲并投递一次 flush 事件
    QMutex m_outLogMutex;
    QString m_pendingOutLogText;
    bool m_pendingOutLogHasPart = false;
    bool m_outLogFlushScheduled = false;
    int m_outLogDropped = 0;
};

#endif // DIALOG_H
