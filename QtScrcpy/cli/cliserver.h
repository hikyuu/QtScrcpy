#ifndef CLISERVER_H
#define CLISERVER_H

#include <QByteArray>
#include <QHash>
#include <QJsonObject>
#include <QObject>
#include <QSet>

class QLocalServer;
class QLocalSocket;

// 主程序侧的本地 IPC 传输层。
// 只负责收包/拆包/回包/推送，不含任何业务逻辑，业务由 CliController 处理。
//
// 注意：socket 的读写可能引发 Qt 同步发出 disconnected/error 信号，
// 因此回调必须按“可重入”来写，不能跨 emit 持有容器内部引用。
class CliServer : public QObject
{
    Q_OBJECT
public:
    explicit CliServer(QObject *parent = nullptr);
    virtual ~CliServer();

    bool start();
    void stop();

    // 以下接口传入的指针可能已失效，内部会先校验其是否仍在连接表中
    void reply(QLocalSocket *socket, int id, const QString &cmd, const QJsonObject &data);
    void replyError(QLocalSocket *socket, int id, const QString &cmd, const QString &error);

    void pushEvent(const QString &event, const QJsonObject &data);
    void subscribeEvent(QLocalSocket *socket);
    void unsubscribeEvent(QLocalSocket *socket);
    bool hasSubscribers() const;

    bool isRunning() const;
    bool isAlive(QLocalSocket *socket) const;

signals:
    // 收到一条完整请求，已在主线程
    void requestReceived(QLocalSocket *socket, int id, const QString &cmd, const QJsonObject &args);
    void clientDisconnected(QLocalSocket *socket);
    // 是否存在日志事件订阅者（m_subscribers 非空状态变化时发出，主线程）
    void subscribersChanged(bool hasSubscribers);

private slots:
    void onNewConnection();
    void onReadyRead();
    void onDisconnected();

private:
    void writeObject(QLocalSocket *socket, const QJsonObject &obj);
    void sendError(QLocalSocket *socket, int id, const QString &cmd, const QString &error);
    void dropClient(QLocalSocket *socket);
    void updateSubscribersState();

    QLocalServer *m_server;
    QHash<QLocalSocket *, QByteArray> m_buffers;
    QSet<QLocalSocket *> m_subscribers;
    bool m_pushing;
    bool m_hasSubscribers;
};

#endif // CLISERVER_H
