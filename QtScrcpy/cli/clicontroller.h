#ifndef CLICONTROLLER_H
#define CLICONTROLLER_H

#include <QJsonArray>
#include <QJsonObject>
#include <QList>
#include <QObject>
#include <QSize>
#include <QStringList>
#include <QTimer>
#include <QVector>

#include "clicommands.h"
#include "cliseams.h"

class CliUiAdapter;

// CLI 业务逻辑：按 clicommands 明细表路由命令、校验参数、调 adb / 设备管理、组装 JSON 响应。
// 所有槽都在主线程执行。与具体 UI / 传输 / 设备 / 日志实现解耦：
// - 生产环境：CliController(ui, parent) 内部创建 CliServer / AdbProcess / IDeviceManage / LogBus 适配器；
// - 测试：CliController(deps, ui, parent) 注入 fake 接口，可在 QtCore-only 单测里驱动。
class CliController : public QObject,
                      private cli::CliTransportListener,
                      private cli::CliAdbListener,
                      private cli::CliDeviceListener,
                      private cli::CliLogListener
{
    Q_OBJECT
public:
    // 生产构造（定义在 cli/cliadapters.cpp）
    explicit CliController(CliUiAdapter *ui, QObject *parent = nullptr);
    // 测试 / 注入构造
    CliController(const cli::CliControllerDeps &deps, CliUiAdapter *ui, QObject *parent = nullptr);
    virtual ~CliController();

    bool start();

    // 纯逻辑辅助（便于单测直接调用）
    static QJsonArray parseAdbDevices(const QString &stdOut);
    QJsonArray collectDevices(const QJsonArray &adbDevices, const QString &filter = QString()) const;
    QJsonObject buildStreamObject(const QString &serial) const;

private:
    struct AdbRequest
    {
        cli::CliClientId client = cli::kInvalidClientId;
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
        cli::CliClientId client = cli::kInvalidClientId;
        int id = -1;
        QString cmd;
        QString serial;
    };

    void initWithDeps(const cli::CliControllerDeps &deps);

    // 注入接口的事件回调（私有继承自对应 Listener 接口）
    void onTransportRequest(cli::CliClientId client, int id, const QString &cmd,
                            const QJsonObject &args) override;
    void onTransportSubscribersChanged(bool hasSubscribers) override;
    void onAdbResult(cli::CliAdbResult result) override;
    void onDeviceConnected(bool success, const QString &serial, const QString &deviceName,
                           const QSize &size) override;
    void onDeviceDisconnected(const QString &serial) override;
    void onLogAdded(const QString &time, const QString &level, const QString &msg) override;

    // 命令处理
    void handlePing(cli::CliClientId client, int id, const QString &cmd, const QJsonObject &args);
    void handleDevices(cli::CliClientId client, int id, const QString &cmd, const QJsonObject &args);
    void handleLog(cli::CliClientId client, int id, const QString &cmd, const QJsonObject &args);
    void handleStart(cli::CliClientId client, int id, const QString &cmd, const QJsonObject &args);
    void handleStop(cli::CliClientId client, int id, const QString &cmd, const QJsonObject &args);
    void handleLatency(cli::CliClientId client, int id, const QString &cmd, const QJsonObject &args);
    void handleAdb(cli::CliClientId client, int id, cli::Handler handler, const QString &cmd,
                   const QJsonObject &args);

    // adb 串行队列
    void enqueueAdb(const AdbRequest &request);
    void runNextAdb();
    void finishCurrentAdb(const QJsonObject &data, const QString &error);

    // 数据组装
    QJsonObject buildDeviceObject(const QString &serial, const QJsonObject &adbInfo) const;
    static QString adbStateOf(const QJsonObject &adbInfo);

    void onAdbTimeout();
    void flushPendingLogs();

    CliUiAdapter *m_ui = nullptr;
    cli::CliTransport *m_transport = nullptr;
    cli::CliAdbExecutor *m_adb = nullptr;
    cli::CliDeviceGateway *m_devices = nullptr;
    cli::CliLogTail *m_logTail = nullptr;
    cli::CliConfigSource *m_config = nullptr;
    int m_adbTimeoutMs = cli::kRequestTimeoutMs;

    QList<AdbRequest> m_adbQueue;
    AdbRequest m_currentAdb;
    bool m_adbBusy = false;
    QTimer m_adbTimer;

    QList<StartRequest> m_startRequests;

    // 日志推送先入队，由事件循环统一下发，避开日志回调路径里的 socket 写入
    QVector<QJsonObject> m_pendingLogs;
    bool m_logFlushScheduled = false;
};

#endif // CLICONTROLLER_H
