#include "cliserver.h"

#include <QDebug>
#include <QJsonDocument>
#include <QLocalServer>
#include <QLocalSocket>
#include <QPointer>

#include "clicommands.h"
#include "clidef.h"

CliServer::CliServer(QObject *parent) : QObject(parent), m_server(nullptr), m_pushing(false), m_hasSubscribers(false)
{
}

CliServer::~CliServer()
{
    stop();
}

bool CliServer::isRunning() const
{
    return m_server && m_server->isListening();
}

bool CliServer::isAlive(QLocalSocket *socket) const
{
    // 只查表不解引用，即使 socket 已析构也能安全返回 false
    return socket && m_buffers.contains(socket);
}

bool CliServer::hasSubscribers() const
{
    return !m_subscribers.isEmpty();
}

void CliServer::updateSubscribersState()
{
    const bool has = !m_subscribers.isEmpty();
    if (has != m_hasSubscribers) {
        m_hasSubscribers = has;
        emit subscribersChanged(has);
    }
}

bool CliServer::start()
{
    if (isRunning()) {
        return true;
    }

    const QString name = cli::pipeName();
    // 上次异常退出可能留下残留的 socket 文件（Unix），先清掉
    QLocalServer::removeServer(name);

    m_server = new QLocalServer(this);
    m_server->setSocketOptions(QLocalServer::UserAccessOption);
    connect(m_server, &QLocalServer::newConnection, this, &CliServer::onNewConnection);

    if (!m_server->listen(name)) {
        qWarning() << "cli server listen failed:" << name << m_server->errorString();
        m_server->deleteLater();
        m_server = nullptr;
        return false;
    }

    qInfo() << "cli server listening:" << name;
    return true;
}

void CliServer::stop()
{
    if (!m_server) {
        return;
    }
    m_server->close();
    m_server->deleteLater();
    m_server = nullptr;
    m_buffers.clear();
    m_subscribers.clear();
    updateSubscribersState();
}

void CliServer::onNewConnection()
{
    if (!m_server) {
        return;
    }
    while (m_server->hasPendingConnections()) {
        QLocalSocket *socket = m_server->nextPendingConnection();
        if (!socket) {
            break;
        }
        m_buffers.insert(socket, QByteArray());
        connect(socket, &QLocalSocket::readyRead, this, &CliServer::onReadyRead);
        connect(socket, &QLocalSocket::disconnected, this, &CliServer::onDisconnected);
        // 兜底：socket 被析构时清理连接表，避免残留悬垂键
        connect(socket, &QObject::destroyed, this, [this, socket]() {
            m_buffers.remove(socket);
            m_subscribers.remove(socket);
            updateSubscribersState();
        });
    }
}

void CliServer::onReadyRead()
{
    const QPointer<QLocalSocket> socket = qobject_cast<QLocalSocket *>(sender());
    if (!socket || !m_buffers.contains(socket)) {
        return;
    }

    m_buffers[socket].append(socket->readAll());

    // 每轮都按 socket 重新查表并取副本，
    // 避免 emit 期间触发 disconnected/析构把容器条目删掉导致悬垂引用
    while (socket && m_buffers.contains(socket)) {
        const QByteArray buffer = m_buffers.value(socket);
        const int index = buffer.indexOf('\n');
        if (index < 0) {
            break;
        }

        const QByteArray line = buffer.left(index);
        m_buffers[socket] = buffer.mid(index + 1);
        if (line.trimmed().isEmpty()) {
            continue;
        }

        QJsonParseError parseError;
        const QJsonDocument doc = QJsonDocument::fromJson(line, &parseError);
        if (QJsonParseError::NoError != parseError.error || !doc.isObject()) {
            sendError(socket, -1, "", QString("invalid json request: %1").arg(parseError.errorString()));
            continue;
        }

        const QJsonObject obj = doc.object();
        const int id = obj.value(cli::key::Id).toInt(-1);
        const QString cmd = obj.value(cli::key::Cmd).toString();

        // 客户端与服务端协议版本不一致时直接回错误，避免静默错位
        QString versionError;
        if (!cli::validateProtocolVersion(obj, versionError)) {
            sendError(socket, id, cmd, versionError);
            continue;
        }

        const QJsonObject args = obj.value(cli::key::Args).toObject();
        if (cmd.isEmpty()) {
            sendError(socket, id, cmd, "missing field: cmd");
            continue;
        }

        emit requestReceived(socket, id, cmd, args);
    }
}

void CliServer::onDisconnected()
{
    QLocalSocket *socket = qobject_cast<QLocalSocket *>(sender());
    if (!socket) {
        return;
    }
    emit clientDisconnected(socket);
    dropClient(socket);
}

void CliServer::dropClient(QLocalSocket *socket)
{
    if (!socket) {
        return;
    }
    m_buffers.remove(socket);
    m_subscribers.remove(socket);
    updateSubscribersState();
    socket->deleteLater();
}

void CliServer::writeObject(QLocalSocket *socket, const QJsonObject &obj)
{
    if (!isAlive(socket)) {
        return;
    }
    QByteArray line = QJsonDocument(obj).toJson(QJsonDocument::Compact);
    line.append('\n');
    socket->write(line);
    socket->flush();
}

void CliServer::sendError(QLocalSocket *socket, int id, const QString &cmd, const QString &error)
{
    if (!isAlive(socket)) {
        return;
    }
    QJsonObject obj;
    obj.insert(cli::key::Version, cli::kProtocolVersion);
    obj.insert(cli::key::Id, id);
    obj.insert(cli::key::Ok, false);
    obj.insert(cli::key::Cmd, cmd);
    obj.insert(cli::key::Error, error);
    writeObject(socket, obj);
}

void CliServer::reply(QLocalSocket *socket, int id, const QString &cmd, const QJsonObject &data)
{
    if (!isAlive(socket)) {
        return;
    }
    QJsonObject obj;
    obj.insert(cli::key::Version, cli::kProtocolVersion);
    obj.insert(cli::key::Id, id);
    obj.insert(cli::key::Ok, true);
    obj.insert(cli::key::Cmd, cmd);
    obj.insert(cli::key::Data, data);
    writeObject(socket, obj);
}

void CliServer::replyError(QLocalSocket *socket, int id, const QString &cmd, const QString &error)
{
    sendError(socket, id, cmd, error);
}

void CliServer::pushEvent(const QString &event, const QJsonObject &data)
{
    if (m_subscribers.isEmpty() || m_pushing) {
        return;
    }
    m_pushing = true;

    QJsonObject obj;
    obj.insert(cli::key::Version, cli::kProtocolVersion);
    obj.insert(cli::key::Event, event);
    obj.insert(cli::key::Ok, true);
    obj.insert(cli::key::Data, data);

    const QSet<QLocalSocket *> subscribers = m_subscribers;
    for (QLocalSocket *socket : subscribers) {
        if (!isAlive(socket) || QLocalSocket::ConnectedState != socket->state()) {
            m_subscribers.remove(socket);
            continue;
        }
        writeObject(socket, obj);
    }

    m_pushing = false;
    updateSubscribersState();
}

void CliServer::subscribeEvent(QLocalSocket *socket)
{
    if (isAlive(socket)) {
        m_subscribers.insert(socket);
        updateSubscribersState();
    }
}

void CliServer::unsubscribeEvent(QLocalSocket *socket)
{
    m_subscribers.remove(socket);
    updateSubscribersState();
}
