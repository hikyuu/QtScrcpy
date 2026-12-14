#ifndef CLICONTROLLER_H
#define CLICONTROLLER_H

#include <QJsonArray>
#include <QJsonObject>
#include <QList>
#include <QMap>
#include <QObject>
#include <QPointer>
#include <QSize>
#include <QStringList>
#include <QTimer>
#include <QVector>

#include "../QtScrcpyCore/include/adbprocess.h"

class Dialog;
class CliServer;
class QLocalSocket;

// CLI 业务逻辑：解析命令、调 adb / 设备管理、组装 JSON 响应。
// 所有槽都在主线程执行。
class CliController : public QObject
{
    Q_OBJECT
public:
    explicit CliController(Dialog *dialog, QObject *parent = nullptr);
    virtual ~CliController();

    bool start();

private slots:
    void onRequest(QLocalSocket *socket, int id, const QString &cmd, const QJsonObject &args);
    void onAdbResult(qsc::AdbProcess::ADB_EXEC_RESULT result);
    void onLogAdded(const QString &time, const QString &level, const QString &msg);
    void onDeviceConnected(bool success, const QString &serial, const QString &deviceName, const QSize &size);
    void onDeviceDisconnected(QString serial);
    void onAdbTimeout();
    void flushPendingLogs();

private:
    struct AdbRequest
    {
        QPointer<QLocalSocket> socket;
        int id = -1;
        QString cmd;
        QJsonObject args;
        QString serial;
        QStringList adbArgs;
        bool parseDevices = false; // 按 adb devices 的格式解析输出
        bool answered = false;
    };

    struct StartRequest
    {
        QPointer<QLocalSocket> socket;
        int id = -1;
        QString serial;
    };

    // 命令处理
    void handlePing(QLocalSocket *socket, int id, const QJsonObject &args);
    void handleDevices(QLocalSocket *socket, int id, const QString &cmd, const QJsonObject &args);
    void handleLog(QLocalSocket *socket, int id, const QJsonObject &args);
    void handleStart(QLocalSocket *socket, int id, const QJsonObject &args);
    void handleStop(QLocalSocket *socket, int id, const QJsonObject &args);
    void handleAdb(QLocalSocket *socket, int id, const QString &cmd, const QJsonObject &args);

    // adb 串行队列
    void enqueueAdb(const AdbRequest &request);
    void runNextAdb();
    void finishCurrentAdb(const QJsonObject &data, const QString &error);

    // 数据组装
    QJsonArray parseAdbDevices(const QString &stdOut) const;
    QJsonObject buildDeviceObject(const QString &serial, const QJsonObject &adbInfo) const;
    QJsonObject buildStreamObject(const QString &serial) const;
    QJsonArray collectDevices(const QJsonArray &adbDevices, const QString &filter = QString()) const;

    static QString adbStateOf(const QJsonObject &adbInfo);

    Dialog *m_dialog;
    CliServer *m_server;
    qsc::AdbProcess m_adb;
    QList<AdbRequest> m_adbQueue;
    AdbRequest m_currentAdb;
    bool m_adbBusy;
    QTimer m_adbTimer;

    QMap<QString, QString> m_streamStates; // serial -> connecting / streaming
    QMap<QString, QSize> m_streamSizes;
    QMap<QString, quint32> m_streamBitRates;
    QList<StartRequest> m_startRequests;

    // 日志推送先入队，由事件循环统一下发，避开日志回调路径里的 socket 写入
    QVector<QJsonObject> m_pendingLogs;
    bool m_logFlushScheduled;
};

#endif // CLICONTROLLER_H
