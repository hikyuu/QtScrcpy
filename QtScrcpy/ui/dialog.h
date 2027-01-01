#ifndef DIALOG_H
#define DIALOG_H

#include <QWidget>
#include <QPointer>
#include <QHash>
#include <QMessageBox>
#include <QMenu>
#include <QSystemTrayIcon>
#include <QListWidget>
#include <QTimer>

#include "adbprocess.h"
#include "config.h"
#include "../QtScrcpyCore/include/QtScrcpyCore.h"
#include "../cli/cliuiadapter.h"
#include "audio/audiooutput.h"
#include "autoscriptcoordinator.h"
#include "logbuffer.h"

#ifdef Q_OS_WIN32
#include "../util/winutils.h"
#endif
namespace Ui
{
    class Widget;
}

class DeviceListController;
class AdbSequencer;
class KeyMapPanel;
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
    void on_adbCommandBtn_clicked();
    void on_stopAdbBtn_clicked();
    void on_clearOut_clicked();
    void on_stopAllServerBtn_clicked();
    void on_refreshGameScriptBtn_clicked();
    void on_applyScriptBtn_clicked();
    void on_recordScreenCheck_clicked(bool checked);
    void on_usbConnectBtn_clicked();
    void on_wifiConnectBtn_clicked();
    void onPhoneActivated(int row);
    void on_historyAddressList_itemDoubleClicked(QListWidgetItem *item);
    void on_updateNameBtn_clicked();
    void on_useSingleModeCheck_clicked();
    void on_lightThemeCheck_toggled(bool checked);
    void on_serialBox_currentIndexChanged(const QString &arg1);

    void on_startAudioBtn_clicked();

    void on_stopAudioBtn_clicked();

    void on_installSndcpyBtn_clicked();

    void on_autoUpdatecheckBox_toggled(bool checked);

private:
    void initUI();
    void updateBootConfig(bool toView = true);
    UserBootConfig bootConfigFromUi();
    void applyScriptWindowUi(const QString &serial, const QString &script);
    void openKeyMapEditorFor(const QString &serial);
    QString getGameScript(const QString &fileName);
    void onForegroundPackageChanged(const QString &serial, const QString &packageName);
    void slotActivated(QSystemTrayIcon::ActivationReason reason);
    QString currentSerial() const;
    void refreshDeviceListDisplay();
    quint32 getBitRate();

protected:
    void closeEvent(QCloseEvent *event);

private:
    Ui::Widget *ui;
    LogBuffer m_logBuffer;
    DeviceListController *m_deviceList = nullptr;
    AdbSequencer *m_adbSequencer = nullptr;
    KeyMapPanel *m_keyMapPanel = nullptr;
    QSystemTrayIcon *m_hideIcon;
    QMenu *m_menu;
    QAction *m_showWindow;
    QAction *m_quit;
    AudioOutput m_audioOutput;
    CliController *m_cliController = nullptr;
    QHash<QString, QPointer<VideoForm>> m_videoForms;
    // 前台应用 → 脚本自动切换（防抖/候选/映射开关策略都在 coordinator 内）
    AutoScriptCoordinator m_autoScriptCoordinator;
};

#endif // DIALOG_H
