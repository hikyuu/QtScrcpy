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
#include "../QtScrcpyCore/include/QtScrcpyCore.h"
#include "audio/audiooutput.h"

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
class Dialog : public QWidget
{
    Q_OBJECT

public:
    explicit Dialog(QWidget *parent = 0);
    ~Dialog();

    void outLog(const QString &log, bool newLine = true);
    bool filterLog(const QString &log);
    void getIPbyIp();

    // 按当前 UI / config.ini 的设置组装连接参数（serial 由参数指定）
    qsc::DeviceParams buildDeviceParams(const QString &serial);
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

private:
    bool checkAdbRun();
    void initUI();
    void updateBootConfig(bool toView = true);
    void reloadGameScriptList(bool preserveSelection);
    void syncGameScriptUi(const QString &serial, const QString &scriptFile);
    void applyScriptWindowUi(const QString &serial, const QString &script);
    void execAdbCmd();
    void delayMs(int ms);
    QString getGameScript(const QString &fileName);
    QStringList findScriptsForPackage(const QString &packageName) const;
    void onForegroundPackageChanged(const QString &serial, const QString &packageName);
    void applyAutoScript(const QString &serial, const QString &packageName);
    void slotActivated(QSystemTrayIcon::ActivationReason reason);
    int findDeviceFromeSerialBox(bool wifi);
    quint32 getBitRate();
    const QString &getServerPath();

protected:
    void closeEvent(QCloseEvent *event);

private:
    Ui::Widget *ui;
    qsc::AdbProcess m_adb;
    QSystemTrayIcon *m_hideIcon;
    QMenu *m_menu;
    QAction *m_showWindow;
    QAction *m_quit;
    AudioOutput m_audioOutput;
    QTimer m_autoUpdatetimer;
    CliController *m_cliController = nullptr;
    QHash<QString, QPointer<VideoForm>> m_videoForms;
    struct AutoScriptState
    {
        QString foregroundPackage;
        QString scriptFile;
        bool autoEnabledGameMap = false;
        quint64 foregroundGeneration = 0;
    };
    QHash<QString, AutoScriptState> m_autoScriptStates;

};

#endif // DIALOG_H
