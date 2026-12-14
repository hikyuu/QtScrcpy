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

QString usage()
{
    return QString(
        "qtscrcpy-cli - QtScrcpy 命令行客户端（需要 QtScrcpy 主程序正在运行）\n"
        "\n"
        "用法: qtscrcpy-cli [--json] <命令> [参数...]\n"
        "\n"
        "命令:\n"
        "  ping                          检查主程序是否在运行\n"
        "  devices                       列出全部设备及其连接/投屏状态\n"
        "  status [<serial>]             同上，可只看单台设备\n"
        "  log [选项]                    读取主程序日志\n"
        "      -n, --tail <count>        读取最近 N 条（默认 200）\n"
        "      --level <level>           只输出 >= 该级别：debug/info/warn/error/fatal\n"
        "      -f, --follow              持续跟踪新日志（Ctrl+C 退出）\n"
        "      --file                    只打印日志文件路径\n"
        "  start <serial> [选项]         对指定设备启动投屏\n"
        "      --max-size <n>            分辨率上限，0 表示原始\n"
        "      --bit-rate <bps>          码率\n"
        "      --max-fps <n>             帧率上限，0 表示不限制\n"
        "      --lock-orientation <n>    锁定方向 0/90/180/270，-1 表示不锁定\n"
        "      --codec-options <str>     编码器参数，如 profile=1,level=2\n"
        "      --codec-name <str>        指定 H.264 编码器名称\n"
        "      --push-file-path <dir>    文件推送目录，必须以 / 结尾\n"
        "      --server-remote-path <p>  设备端 server 路径\n"
        "      --log-level <level>       设备端 server 日志级别 verbose/debug/info/warn/error\n"
        "      --record                  录制到文件（--no-record 显式关闭）\n"
        "      --record-path <dir>       录制保存目录\n"
        "      --record-format <mp4|mkv> 录制格式\n"
        "      --game-script <file>      游戏按键映射脚本\n"
        "      --close-screen            启动后自动息屏\n"
        "      --stay-awake              保持设备唤醒\n"
        "      --not-display             不显示画面（仅后台录制）\n"
        "      --render-expired-frames   渲染过期帧\n"
        "      --no-reverse              不使用 adb reverse，改用 adb forward\n"
        "      --timeout <sec>           等待连接成功的秒数（默认 20）\n"
        "      --no-wait                 立即返回，不等待连接结果\n"
        "      未显式指定的选项一律沿用主程序 UI / config.ini 的当前值；\n"
        "      布尔项可用反向写法显式关闭：--no-close-screen / --no-stay-awake /\n"
        "      --display / --no-record / --no-render-expired-frames\n"
        "  stop <serial>                 停止指定设备的投屏\n"
        "  connect <地址>                无线连接设备，例如 192.168.31.66:5555\n"
        "  disconnect [<地址>]           断开无线设备，不带地址表示断开全部\n"
        "  tcpip [<serial>] [<端口>]     开启设备无线调试（默认端口 5555）\n"
        "  adb [--serial <serial>] -- <参数...>  透传 adb 命令\n"
        "\n"
        "全局选项:\n"
        "  --json                        以 JSON 输出（每条一行），便于脚本处理\n"
        "  -h, --help                    显示本帮助\n"
        "  -v, --version                 显示版本\n"
        "\n"
        "示例:\n"
        "  qtscrcpy-cli devices\n"
        "  qtscrcpy-cli status --json\n"
        "  qtscrcpy-cli log -n 50 -f\n"
        "  qtscrcpy-cli start 192.168.31.66:5555 --max-size 1080\n"
        "  qtscrcpy-cli adb --serial ABC123 -- shell input keyevent 3\n");
}

// ---------------------------------------------------------------- 参数解析

struct ParsedArgs
{
    bool json = false;
    QString command;
    QStringList positionals;              // 命令之后的非选项参数
    QMap<QString, QString> values;        // --key value
    QSet<QString> flags;                  // --flag

    bool hasValue(const QString &key) const { return values.contains(key); }
    QString value(const QString &key, const QString &defaultValue = QString()) const
    {
        return values.value(key, defaultValue);
    }
    bool hasFlag(const QString &key) const { return flags.contains(key); }
};

// 三态布尔：两个 flag 都没给就不下发，由主程序沿用自身配置
void putTriState(QJsonObject &requestArgs, const ParsedArgs &parsed,
                 const QString &key, const QString &positive, const QString &negative)
{
    if (parsed.hasFlag(positive)) {
        requestArgs.insert(key, true);
    } else if (parsed.hasFlag(negative)) {
        requestArgs.insert(key, false);
    }
}

// 需要带值的长选项
const char *const kValueOptions[] = {
    "--tail", "--level", "--max-size", "--bit-rate", "--max-fps",
    "--record-path", "--record-format", "--game-script", "--timeout", "--serial",
    "--lock-orientation", "--codec-options", "--codec-name",
    "--push-file-path", "--server-remote-path", "--log-level"
};

// 不带值的开关选项
const char *const kFlagOptions[] = {
    "--file", "--follow", "--no-wait",
    "--reverse", "--no-reverse",
    "--close-screen", "--no-close-screen",
    "--stay-awake", "--no-stay-awake",
    "--display", "--not-display",
    "--record", "--no-record",
    "--render-expired-frames", "--no-render-expired-frames"
};

bool needsValue(const QString &token)
{
    for (const char *name : kValueOptions) {
        if (token == QLatin1String(name)) {
            return true;
        }
    }
    return false;
}

bool isFlagOption(const QString &token)
{
    for (const char *name : kFlagOptions) {
        if (token == QLatin1String(name)) {
            return true;
        }
    }
    return false;
}

bool parseArgs(const QStringList &raw, ParsedArgs &parsed, QString &error)
{
    QStringList tokens = raw;
    bool passthrough = false;

    for (int i = 0; i < tokens.size(); ++i) {
        const QString token = tokens.at(i);

        if (passthrough) {
            parsed.positionals.append(token);
            continue;
        }

        if ("--" == token) {
            passthrough = true;
            continue;
        }

        if (token.startsWith("--")) {
            QString key = token;
            QString value;
            const int eq = token.indexOf('=');
            if (eq > 0) {
                key = token.left(eq);
                value = token.mid(eq + 1);
            }

            if (parsed.command.isEmpty()) {
                if ("--json" == key) {
                    parsed.json = true;
                    continue;
                }
                if ("--help" == key || "--version" == key) {
                    parsed.command = key.mid(2);
                    continue;
                }
                error = QString("unknown option before command: %1").arg(token);
                return false;
            }

            if ("--json" == key) {
                parsed.json = true;
                continue;
            }
            if (isFlagOption(key)) {
                parsed.flags.insert(key.mid(2));
                continue;
            }
            if (eq <= 0 && needsValue(key)) {
                if (i + 1 >= tokens.size()) {
                    error = QString("option requires a value: %1").arg(key);
                    return false;
                }
                value = tokens.at(++i);
            }
            if (value.isNull()) {
                error = QString("unknown option: %1").arg(key);
                return false;
            }
            parsed.values.insert(key.mid(2), value);
            continue;
        }

        if (token.startsWith("-") && token.size() > 1 && !parsed.command.isEmpty()) {
            if ("-n" == token) {
                if (i + 1 >= tokens.size()) {
                    error = "option requires a value: -n";
                    return false;
                }
                parsed.values.insert("tail", tokens.at(++i));
                continue;
            }
            if ("-f" == token) {
                parsed.flags.insert("follow");
                continue;
            }
            error = QString("unknown option: %1").arg(token);
            return false;
        }

        if (token.startsWith("-") && token.size() > 1 && parsed.command.isEmpty()) {
            if ("-h" == token) {
                parsed.command = "help";
                continue;
            }
            if ("-v" == token) {
                parsed.command = "version";
                continue;
            }
            error = QString("unknown option: %1").arg(token);
            return false;
        }

        if (parsed.command.isEmpty()) {
            parsed.command = token;
        } else {
            parsed.positionals.append(token);
        }
    }

    return true;
}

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
        const QJsonObject stream = device.value("stream").toObject();

        QString state = stream.value("state").toString();
        if ("streaming" == state) {
            state = "投屏中";
        } else if ("connecting" == state) {
            state = "连接中";
        } else {
            state = "-";
        }

        const QString note = device.value("model").toString().isEmpty()
                                 ? device.value("nickname").toString()
                                 : device.value("nickname").toString() + " " + device.value("model").toString();

        out(QString("%1  %2  %3  %4  %5  %6")
                .arg(device.value("serial").toString(), -22)
                .arg(device.value("adbState").toString(), -14)
                .arg(state, -6)
                .arg(stream.value("size").toString().isEmpty() ? QString("-") : stream.value("size").toString(), -11)
                .arg(stream.value("fps").toInt(), -4)
                .arg(note));
    }
}

void printLogEntry(const QJsonObject &data, bool json)
{
    if (json) {
        out(QString::fromUtf8(QJsonDocument(data).toJson(QJsonDocument::Compact)));
        return;
    }
    out(QString("%1 [%2] %3")
            .arg(data.value("time").toString(), data.value("level").toString(), data.value("msg").toString()));
}

void printAdbResult(const QJsonObject &data, bool json)
{
    if (json) {
        out(QString::fromUtf8(QJsonDocument(data).toJson(QJsonDocument::Compact)));
        return;
    }
    const QString stdOut = data.value("stdout").toString();
    const QString stdErr = data.value("stderr").toString();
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

    ParsedArgs args;
    QString error;
    if (!parseArgs(raw, args, error)) {
        errOut(error);
        errOut("");
        errOut(usage());
        return kExitUsage;
    }

    if (args.command.isEmpty() || "help" == args.command) {
        out(usage());
        return args.command.isEmpty() ? kExitUsage : kExitOk;
    }
    if ("version" == args.command) {
        out(QString("qtscrcpy-cli %1 (protocol %2)")
                .arg(QCoreApplication::applicationVersion())
                .arg(cli::kProtocolVersion));
        return kExitOk;
    }

    const QString command = args.command;
    const bool json = args.json;

    // 组装请求
    QJsonObject requestArgs;
    int readTimeoutMs = 60000;

    if ("devices" == command || "ping" == command) {
        // 无参数
    } else if ("status" == command) {
        if (!args.positionals.isEmpty()) {
            requestArgs.insert("serial", args.positionals.first());
        }
    } else if ("log" == command) {
        if (args.hasFlag("file")) {
            // --file 只要路径，不需要拉历史
            requestArgs.insert("count", 0);
        } else {
            requestArgs.insert("count", args.value("tail", "200").toInt());
        }
        if (args.hasValue("level")) {
            requestArgs.insert("level", args.value("level"));
        }
        if (args.hasFlag("follow")) {
            requestArgs.insert("follow", true);
        }
    } else if ("start" == command) {
        if (args.positionals.isEmpty()) {
            errOut("start 需要指定设备序列号");
            return kExitUsage;
        }
        requestArgs.insert("serial", args.positionals.first());
        if (args.hasValue("max-size")) {
            requestArgs.insert("maxSize", args.value("max-size").toInt());
        }
        if (args.hasValue("bit-rate")) {
            requestArgs.insert("bitRate", args.value("bit-rate").toInt());
        }
        if (args.hasValue("max-fps")) {
            requestArgs.insert("maxFps", args.value("max-fps").toInt());
        }
        if (args.hasValue("lock-orientation")) {
            requestArgs.insert("lockVideoOrientation", args.value("lock-orientation").toInt());
        }
        if (args.hasValue("record-path")) {
            requestArgs.insert("recordPath", args.value("record-path"));
        }
        if (args.hasValue("record-format")) {
            requestArgs.insert("recordFileFormat", args.value("record-format"));
        }
        if (args.hasValue("game-script")) {
            requestArgs.insert("gameScript", args.value("game-script"));
        }
        if (args.hasValue("codec-options")) {
            requestArgs.insert("codecOptions", args.value("codec-options"));
        }
        if (args.hasValue("codec-name")) {
            requestArgs.insert("codecName", args.value("codec-name"));
        }
        if (args.hasValue("push-file-path")) {
            requestArgs.insert("pushFilePath", args.value("push-file-path"));
        }
        if (args.hasValue("server-remote-path")) {
            requestArgs.insert("serverRemotePath", args.value("server-remote-path"));
        }
        if (args.hasValue("log-level")) {
            requestArgs.insert("logLevel", args.value("log-level"));
        }

        // 三态：两个 flag 都没给就不下发，沿用主程序 UI / config.ini 的当前值
        putTriState(requestArgs, args, "useReverse", "reverse", "no-reverse");
        putTriState(requestArgs, args, "closeScreen", "close-screen", "no-close-screen");
        putTriState(requestArgs, args, "stayAwake", "stay-awake", "no-stay-awake");
        putTriState(requestArgs, args, "display", "display", "not-display");
        putTriState(requestArgs, args, "recordFile", "record", "no-record");
        putTriState(requestArgs, args, "renderExpiredFrames", "render-expired-frames", "no-render-expired-frames");

        const int timeout = args.value("timeout", "20").toInt();
        requestArgs.insert("timeout", timeout);
        requestArgs.insert("wait", !args.hasFlag("no-wait"));
        if (!args.hasFlag("no-wait") && timeout > 0) {
            readTimeoutMs = (timeout + 10) * 1000;
        }
    } else if ("stop" == command) {
        if (args.positionals.isEmpty()) {
            errOut("stop 需要指定设备序列号");
            return kExitUsage;
        }
        requestArgs.insert("serial", args.positionals.first());
    } else if ("connect" == command) {
        if (args.positionals.isEmpty()) {
            errOut("connect 需要指定设备地址，例如 192.168.31.66:5555");
            return kExitUsage;
        }
        requestArgs.insert("address", args.positionals.first());
    } else if ("disconnect" == command) {
        if (!args.positionals.isEmpty()) {
            requestArgs.insert("address", args.positionals.first());
        }
    } else if ("tcpip" == command) {
        if (!args.positionals.isEmpty()) {
            requestArgs.insert("serial", args.positionals.first());
        }
        if (args.positionals.size() > 1) {
            requestArgs.insert("port", args.positionals.at(1).toInt());
        }
    } else if ("adb" == command) {
        if (args.positionals.isEmpty()) {
            errOut("adb 需要指定要透传的参数，例如 qtscrcpy-cli adb -- shell ls");
            return kExitUsage;
        }
        if (args.hasValue("serial")) {
            requestArgs.insert("serial", args.value("serial"));
        }
        QJsonArray adbArgs;
        for (int i = 0; i < args.positionals.size(); ++i) {
            adbArgs.append(args.positionals.at(i));
        }
        requestArgs.insert("args", adbArgs);
    } else {
        errOut(QString("未知命令: %1").arg(command));
        errOut("");
        errOut(usage());
        return kExitUsage;
    }

    // 纯本地输出的命令
    if ("log" == command && args.hasFlag("file")) {
        // 由服务端返回日志文件路径，此处仅作标记
    }

    QJsonObject request;
    request.insert("v", cli::kProtocolVersion);
    request.insert("id", 1);
    request.insert("cmd", command);
    request.insert("args", requestArgs);

    CliClient client;
    if (!client.connectToHost(error)) {
        return failNotRunning(error);
    }
    if (!client.send(request)) {
        errOut("请求发送失败");
        return kExitError;
    }

    const bool follow = args.hasFlag("follow");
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
        if (message.contains("event")) {
            const QJsonObject data = message.value("data").toObject();
            if (cli::kEventLog == message.value("event").toString()) {
                printLogEntry(data, json);
            }
            continue;
        }

        const bool ok = message.value("ok").toBool(false);
        if (!ok) {
            errOut(QString("错误: %1").arg(message.value("error").toString()));
            exitCode = kExitError;
        } else {
            const QJsonObject data = message.value("data").toObject();

            if ("ping" == command) {
                if (json) {
                    out(QString::fromUtf8(QJsonDocument(data).toJson(QJsonDocument::Compact)));
                } else {
                    out(QString("QtScrcpy 正在运行：版本 %1，pid %2")
                            .arg(data.value("appVersion").toString())
                            .arg(static_cast<qint64>(data.value("pid").toDouble())));
                    out(QString("日志文件：%1").arg(data.value("logFile").toString()));
                }
            } else if ("devices" == command || "status" == command) {
                const QJsonArray devices = data.value("devices").toArray();
                if (json) {
                    out(QString::fromUtf8(QJsonDocument(data).toJson(QJsonDocument::Compact)));
                } else if (devices.isEmpty() && !args.positionals.isEmpty()) {
                    errOut(QString("未找到设备: %1").arg(args.positionals.first()));
                    exitCode = kExitError;
                } else {
                    printDevicesHuman(devices);
                }
            } else if ("log" == command) {
                if (args.hasFlag("file")) {
                    out(data.value("file").toString());
                } else {
                    const QJsonArray entries = data.value("entries").toArray();
                    for (int i = 0; i < entries.size(); ++i) {
                        printLogEntry(entries.at(i).toObject(), json);
                    }
                }
            } else if ("start" == command) {
                if (json) {
                    out(QString::fromUtf8(QJsonDocument(data).toJson(QJsonDocument::Compact)));
                } else {
                    const QString state = data.value("state").toString();
                    if ("streaming" == state) {
                        out(QString("已开始投屏：%1 (%2)")
                                .arg(data.value("serial").toString(), data.value("size").toString()));
                    } else {
                        out(QString("已发起投屏请求：%1").arg(data.value("serial").toString()));
                    }
                }
            } else if ("stop" == command) {
                if (json) {
                    out(QString::fromUtf8(QJsonDocument(data).toJson(QJsonDocument::Compact)));
                } else {
                    out(QString("已停止投屏：%1").arg(data.value("serial").toString()));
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
