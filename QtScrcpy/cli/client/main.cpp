// qtscrcpy-cli —— QtScrcpy 的命令行客户端
// 通过本地 IPC（Windows 具名管道 / Unix domain socket）与正在运行的 QtScrcpy 主程序通信。
//
//   qtscrcpy-cli devices
//   qtscrcpy-cli status <serial>
//   qtscrcpy-cli log -n 100 --level warn -f
//   qtscrcpy-cli start <serial> --max-size 720
//   qtscrcpy-cli stop <serial>
//   qtscrcpy-cli connect 192.168.31.66:5555
//   qtscrcpy-cli adb --serial <serial> -- shell input keyevent 3

#include <QLocalSocket>
#include <QCoreApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QMap>
#include <QSet>
#include <QStringList>

#include <csignal>
#include <cstdio>
#include <cstdlib>

#include "clicommands.h"
#include "clidef.h"

#ifdef Q_OS_WIN32
#include <windows.h>
#endif

namespace {

volatile sig_atomic_t g_interrupted = 0;

void onSignal(int)
{
    g_interrupted = 1;
}

// 控制台按 UTF-8 输出，避免中文乱码
void setupConsole()
{
#ifdef Q_OS_WIN32
    SetConsoleOutputCP(CP_UTF8);
#endif
}

void out(const QString &text)
{
    const QByteArray utf8 = text.toUtf8();
    fwrite(utf8.constData(), 1, static_cast<size_t>(utf8.size()), stdout);
    fputc('\n', stdout);
    fflush(stdout);
}

void errOut(const QString &text)
{
    const QByteArray utf8 = text.toUtf8();
    fwrite(utf8.constData(), 1, static_cast<size_t>(utf8.size()), stderr);
    fputc('\n', stderr);
    fflush(stderr);
}

const int kExitOk = 0;
const int kExitError = 1;
const int kExitUsage = 2;
const int kExitNotRunning = 3;

// usage 文本由 clicommands 的命令表统一生成（cli::formatUsage）

// 参数解析与请求组装统一由 clicommands 明细表驱动（见 cli/clicommands.h）

// ---------------------------------------------------------------- IPC 客户端

class CliClient
{
public:
    bool connectToHost(QString &error)
    {
        m_socket.connectToServer(cli::pipeName());
        if (!m_socket.waitForConnected(3000)) {
            error = m_socket.errorString();
            return false;
        }
        return true;
    }

    void close()
    {
        m_socket.disconnectFromServer();
    }

    bool send(const QJsonObject &request)
    {
        QByteArray line = QJsonDocument(request).toJson(QJsonDocument::Compact);
        line.append('\n');
        if (m_socket.write(line) < 0) {
            return false;
        }
        return m_socket.waitForBytesWritten(3000);
    }

    // 读取一行；返回 1 成功，0 超时，-1 连接结束
    int readLine(QJsonObject &result, int timeoutMs)
    {
        while (true) {
            const int index = m_buffer.indexOf('\n');
            if (index >= 0) {
                const QByteArray line = m_buffer.left(index);
                m_buffer.remove(0, index + 1);
                if (line.trimmed().isEmpty()) {
                    continue;
                }
                const QJsonDocument doc = QJsonDocument::fromJson(line);
                if (doc.isObject()) {
                    result = doc.object();
                    return 1;
                }
                continue;
            }

            if (QLocalSocket::ConnectedState != m_socket.state()) {
                return -1;
            }
            if (!m_socket.waitForReadyRead(timeoutMs)) {
                if (QLocalSocket::ConnectedState != m_socket.state()) {
                    return -1;
                }
                return 0;
            }
            m_buffer.append(m_socket.readAll());
        }
    }

private:
    QLocalSocket m_socket;
    QByteArray m_buffer;
};

int failNotRunning(const QString &message)
{
    errOut(QString("无法连接 QtScrcpy 主程序（管道 %1）：%2").arg(cli::pipeName()).arg(message));
    errOut("请先启动 QtScrcpy，并确认和当前用户是同一个登录会话。");
    return kExitNotRunning;
}

} // namespace

//
// 各种命令的输出渲染
//

namespace {

void printDevicesHuman(const QJsonArray &devices)
{
    if (devices.isEmpty()) {
        out("没有发现设备");
        return;
    }

    out(QString("%1  %2  %3  %4  %5  %6").arg("SERIAL", -22).arg("ADB", -14).arg("投屏", -6).arg("分辨率", -11).arg("FPS", -4).arg("备注"));
    for (int i = 0; i < devices.size(); ++i) {
        const QJsonObject device = devices.at(i).toObject();
        const QJsonObject stream = device.value(cli::key::Stream).toObject();

        const QString rawState = stream.value(cli::key::State).toString();
        QString state;
        if (cli::value::Streaming == rawState) {
            state = "投屏中";
        } else if (cli::value::Connecting == rawState) {
            state = "连接中";
        } else {
            state = "-";
        }

        const QString model = device.value(cli::key::Model).toString();
        const QString nickname = device.value(cli::key::Nickname).toString();
        const QString note = model.isEmpty() ? nickname : nickname + " " + model;
        const QString streamSize = stream.value(cli::key::Size).toString();

        out(QString("%1  %2  %3  %4  %5  %6")
                .arg(device.value(cli::key::Serial).toString(), -22)
                .arg(device.value(cli::key::AdbState).toString(), -14)
                .arg(state, -6)
                .arg(streamSize.isEmpty() ? QString("-") : streamSize, -11)
                .arg(stream.value(cli::key::Fps).toInt(), -4)
                .arg(note));
    }
}

void printLatencyStats(const QString &label, const QJsonObject &stats)
{
    out(QString("  %1: n=%2  avg=%3  p50=%4  p95=%5  p99=%6  max=%7 ms")
            .arg(label, -14)
            .arg(stats.value(cli::key::Count).toInt())
            .arg(stats.value(cli::key::AvgMs).toDouble(), 0, 'f', 3)
            .arg(stats.value(cli::key::P50Ms).toDouble(), 0, 'f', 3)
            .arg(stats.value(cli::key::P95Ms).toDouble(), 0, 'f', 3)
            .arg(stats.value(cli::key::P99Ms).toDouble(), 0, 'f', 3)
            .arg(stats.value(cli::key::MaxMs).toDouble(), 0, 'f', 3));
}

void printLatencyHuman(const QJsonObject &data)
{
    out(QString("设备: %1").arg(data.value(cli::key::Serial).toString()));

    const QJsonObject host = data.value(cli::key::Host).toObject();
    const QJsonObject stages = host.value(cli::key::Stages).toObject();
    out(QString("本地阶段（累计 %1 条，最近 %2 个样本，单位 ms）：")
            .arg(static_cast<qint64>(host.value(cli::key::Traced).toDouble()))
            .arg(host.value(cli::key::Samples).toInt()));
    printLatencyStats(QString::fromUtf8("GUI->入队"), stages.value(cli::key::GuiToEnqueue).toObject());
    printLatencyStats(QString::fromUtf8("队列等待"), stages.value(cli::key::QueueWait).toObject());
    printLatencyStats(QString::fromUtf8("序列化+写socket"), stages.value(cli::key::SerializeWrite).toObject());
    printLatencyStats(QString::fromUtf8("本地总计"), stages.value(cli::key::Total).toObject());

    const QJsonObject loopback = data.value(cli::key::Loopback).toObject();
    out(QString::fromUtf8("设备侧回环（请求 %1 次，成功 %2 次，丢失 %3 次，单次超时 %4 ms）：")
            .arg(loopback.value(cli::key::Requested).toInt())
            .arg(loopback.value(cli::key::Received).toInt())
            .arg(loopback.value(cli::key::Lost).toInt())
            .arg(loopback.value(cli::key::TimeoutMs).toInt()));
    printLatencyStats(QString::fromUtf8("回环 RTT"), loopback.value(cli::key::Rtt).toObject());
}

void printLogEntry(const QJsonObject &data, bool json)
{
    if (json) {
        out(QString::fromUtf8(QJsonDocument(data).toJson(QJsonDocument::Compact)));
        return;
    }
    out(QString("%1 [%2] %3")
            .arg(data.value(cli::key::Time).toString(), data.value(cli::key::Level).toString(),
                 data.value(cli::key::Msg).toString()));
}

void printAdbResult(const QJsonObject &data, bool json)
{
    if (json) {
        out(QString::fromUtf8(QJsonDocument(data).toJson(QJsonDocument::Compact)));
        return;
    }
    const QString stdOut = data.value(cli::key::StdOut).toString();
    const QString stdErr = data.value(cli::key::StdErr).toString();
    if (!stdOut.isEmpty()) {
        out(stdOut);
    }
    if (!stdErr.isEmpty()) {
        errOut(stdErr);
    }
}

} // namespace

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);
    QCoreApplication::setApplicationName("qtscrcpy-cli");
    QCoreApplication::setApplicationVersion("1.0");

    setupConsole();
    signal(SIGINT, onSignal);
    signal(SIGTERM, onSignal);

    QStringList raw = QCoreApplication::arguments();
    if (!raw.isEmpty()) {
        raw.removeFirst();
    }

    cli::ParsedArgs args;
    QString error;
    if (!cli::parseArgs(raw, args, error)) {
        errOut(error);
        errOut("");
        errOut(cli::formatUsage());
        return kExitUsage;
    }

    if (args.command.isEmpty()) {
        out(cli::formatUsage());
        return kExitUsage;
    }

    const cli::CommandSpec *spec = cli::findCommand(args.command);
    if (spec && cli::Handler::Help == spec->handler) {
        out(cli::formatUsage());
        return kExitOk;
    }
    if (spec && cli::Handler::Version == spec->handler) {
        out(QString("qtscrcpy-cli %1 (protocol %2)")
                .arg(QCoreApplication::applicationVersion())
                .arg(cli::kProtocolVersion));
        return kExitOk;
    }
    if (!spec) {
        errOut(QString("未知命令: %1").arg(args.command));
        errOut("");
        errOut(cli::formatUsage());
        return kExitUsage;
    }

    const QString command = spec->name;
    const bool json = args.json;

    // 按明细表组装请求 args
    QJsonObject requestArgs;
    QString buildError;
    if (!cli::buildRequestArgs(*spec, args, requestArgs, buildError)) {
        errOut(buildError);
        return kExitUsage;
    }

    int readTimeoutMs = 60000;
    if (cli::Handler::Start == spec->handler) {
        const int timeout = cli::intArg(*spec, requestArgs, cli::key::Timeout);
        if (cli::boolArg(*spec, requestArgs, cli::key::Wait) && timeout > 0) {
            readTimeoutMs = (timeout + 10) * 1000;
        }
    } else if (cli::Handler::Latency == spec->handler) {
        const int probes = cli::intArg(*spec, requestArgs, cli::key::Probes);
        const int timeoutMs = cli::intArg(*spec, requestArgs, cli::key::TimeoutMs);
        const qint64 planned = static_cast<qint64>(probes) * timeoutMs + 10000;
        if (planned > readTimeoutMs) {
            readTimeoutMs = static_cast<int>(qMin<qint64>(planned, 600000));
        }
    }

    QJsonObject request;
    request.insert(cli::key::Version, cli::kProtocolVersion);
    request.insert(cli::key::Id, 1);
    request.insert(cli::key::Cmd, command);
    request.insert(cli::key::Args, requestArgs);

    CliClient client;
    if (!client.connectToHost(error)) {
        return failNotRunning(error);
    }
    if (!client.send(request)) {
        errOut("请求发送失败");
        return kExitError;
    }

    const bool follow = args.hasFlag(cli::opt::Follow);
    if (follow) {
        // 跟随模式靠反复轮询等待，超时设短一点，Ctrl+C 才能及时退出
        readTimeoutMs = 500;
    }

    // 消费响应
    bool firstResponseHandled = false;
    int exitCode = kExitOk;
    while (!g_interrupted) {
        QJsonObject message;
        const int status = client.readLine(message, readTimeoutMs);
        if (0 == status) {
            if (follow) {
                continue; // 持续跟踪时超时属正常
            }
            errOut("等待主程序响应超时");
            return kExitError;
        }
        if (status < 0) {
            if (follow) {
                break;
            }
            errOut("主程序已断开连接");
            return kExitError;
        }

        // 推送事件（log -f）
        if (message.contains(cli::key::Event)) {
            const QJsonObject data = message.value(cli::key::Data).toObject();
            if (cli::kEventLog == message.value(cli::key::Event).toString()) {
                printLogEntry(data, json);
            }
            continue;
        }

        const bool ok = message.value(cli::key::Ok).toBool(false);
        if (!ok) {
            errOut(QString("错误: %1").arg(message.value(cli::key::Error).toString()));
            exitCode = kExitError;
        } else {
            const QJsonObject data = message.value(cli::key::Data).toObject();

            if (cli::Handler::Ping == spec->handler) {
                if (json) {
                    out(QString::fromUtf8(QJsonDocument(data).toJson(QJsonDocument::Compact)));
                } else {
                    out(QString("QtScrcpy 正在运行：版本 %1，pid %2")
                            .arg(data.value(cli::key::AppVersion).toString())
                            .arg(static_cast<qint64>(data.value(cli::key::Pid).toDouble())));
                    out(QString("日志文件：%1").arg(data.value(cli::key::LogFile).toString()));
                }
            } else if (cli::Handler::Devices == spec->handler) {
                const QJsonArray devices = data.value(cli::key::Devices).toArray();
                if (json) {
                    out(QString::fromUtf8(QJsonDocument(data).toJson(QJsonDocument::Compact)));
                } else if (devices.isEmpty() && !args.positionals.isEmpty()) {
                    errOut(QString("未找到设备: %1").arg(args.positionals.first()));
                    exitCode = kExitError;
                } else {
                    printDevicesHuman(devices);
                }
            } else if (cli::Handler::Log == spec->handler) {
                if (args.hasFlag(cli::opt::File)) {
                    out(data.value(cli::key::File).toString());
                } else {
                    const QJsonArray entries = data.value(cli::key::Entries).toArray();
                    for (int i = 0; i < entries.size(); ++i) {
                        printLogEntry(entries.at(i).toObject(), json);
                    }
                }
            } else if (cli::Handler::Start == spec->handler) {
                if (json) {
                    out(QString::fromUtf8(QJsonDocument(data).toJson(QJsonDocument::Compact)));
                } else {
                    const QString state = data.value(cli::key::State).toString();
                    if (cli::value::Streaming == state) {
                        out(QString("已开始投屏：%1 (%2)")
                                .arg(data.value(cli::key::Serial).toString(),
                                     data.value(cli::key::Size).toString()));
                    } else {
                        out(QString("已发起投屏请求：%1").arg(data.value(cli::key::Serial).toString()));
                    }
                }
            } else if (cli::Handler::Stop == spec->handler) {
                if (json) {
                    out(QString::fromUtf8(QJsonDocument(data).toJson(QJsonDocument::Compact)));
                } else {
                    out(QString("已停止投屏：%1").arg(data.value(cli::key::Serial).toString()));
                }
            } else if (cli::Handler::Latency == spec->handler) {
                if (json) {
                    out(QString::fromUtf8(QJsonDocument(data).toJson(QJsonDocument::Compact)));
                } else {
                    printLatencyHuman(data);
                }
            } else {
                printAdbResult(data, json);
            }
        }

        firstResponseHandled = true;

        if (!follow) {
            break;
        }
    }

    Q_UNUSED(firstResponseHandled);
    client.close();
    return exitCode;
}
