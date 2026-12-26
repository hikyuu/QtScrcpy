#include "clicommands.h"

#include <QJsonArray>
#include <QJsonValue>

namespace cli
{

namespace key
{
    const char Version[] = "v";
    const char Id[] = "id";
    const char Cmd[] = "cmd";
    const char Args[] = "args";
    const char Ok[] = "ok";
    const char Error[] = "error";
    const char Data[] = "data";
    const char Event[] = "event";

    const char Serial[] = "serial";
    const char Count[] = "count";
    const char Level[] = "level";
    const char Follow[] = "follow";
    const char MaxSize[] = "maxSize";
    const char BitRate[] = "bitRate";
    const char MaxFps[] = "maxFps";
    const char UseReverse[] = "useReverse";
    const char CloseScreen[] = "closeScreen";
    const char StayAwake[] = "stayAwake";
    const char Display[] = "display";
    const char RecordFile[] = "recordFile";
    const char RecordPath[] = "recordPath";
    const char GameScript[] = "gameScript";
    const char LockVideoOrientation[] = "lockVideoOrientation";
    const char RecordFileFormat[] = "recordFileFormat";
    const char RenderExpiredFrames[] = "renderExpiredFrames";
    const char CodecOptions[] = "codecOptions";
    const char CodecName[] = "codecName";
    const char PushFilePath[] = "pushFilePath";
    const char ServerRemotePath[] = "serverRemotePath";
    const char LogLevel[] = "logLevel";
    const char Timeout[] = "timeout";
    const char Wait[] = "wait";
    const char Address[] = "address";
    const char Port[] = "port";
    const char Probes[] = "probes";
    const char TimeoutMs[] = "timeoutMs";

    const char Host[] = "host";
    const char Traced[] = "traced";
    const char Samples[] = "samples";
    const char Stages[] = "stages";
    const char GuiToEnqueue[] = "guiToEnqueue";
    const char QueueWait[] = "queueWait";
    const char SerializeWrite[] = "serializeWrite";
    const char Total[] = "total";
    const char Loopback[] = "loopback";
    const char Requested[] = "requested";
    const char Received[] = "received";
    const char Lost[] = "lost";
    const char Rtt[] = "rtt";
    const char P50Ms[] = "p50Ms";
    const char P95Ms[] = "p95Ms";
    const char P99Ms[] = "p99Ms";
    const char MaxMs[] = "maxMs";
    const char AvgMs[] = "avgMs";

    const char ProtocolVersion[] = "version";
    const char AppVersion[] = "appVersion";
    const char Pid[] = "pid";
    const char LogFile[] = "logFile";
    const char File[] = "file";
    const char Entries[] = "entries";
    const char Time[] = "time";
    const char Msg[] = "msg";
    const char Devices[] = "devices";
    const char Stream[] = "stream";
    const char State[] = "state";
    const char Streaming[] = "streaming";
    const char Size[] = "size";
    const char Fps[] = "fps";
    const char AdbState[] = "adbState";
    const char Nickname[] = "nickname";
    const char Model[] = "model";
    const char Stopped[] = "stopped";
    const char StdOut[] = "stdout";
    const char StdErr[] = "stderr";
    const char Success[] = "success";
}

namespace value
{
    const char Streaming[] = "streaming";
    const char Connecting[] = "connecting";
    const char Idle[] = "idle";
    const char Unknown[] = "unknown";
}

namespace level
{
    const char Debug[] = "debug";
    const char Info[] = "info";
    const char Warn[] = "warn";
    const char Error[] = "error";
    const char Fatal[] = "fatal";
}

namespace opt
{
    const char File[] = "file";
    const char Follow[] = "follow";
}

const QStringList &levelNames()
{
    static const QStringList names = QStringList()
                                     << QString::fromLatin1(level::Debug)
                                     << QString::fromLatin1(level::Info)
                                     << QString::fromLatin1(level::Warn)
                                     << QString::fromLatin1(level::Error)
                                     << QString::fromLatin1(level::Fatal);
    return names;
}

int levelWeight(const QString &lev)
{
    const QStringList &names = levelNames();
    const int index = names.indexOf(lev);
    if (index >= 0) {
        return index;
    }
    // 未知级别按 info 处理（与历史行为一致）
    return names.indexOf(QString::fromLatin1(level::Info));
}

QString levelFromQtMsgType(int qtMsgType)
{
    // 不直接依赖 <QDebug>，这里按 QtMsgType 的取值映射
    // QtDebugMsg=0 QtWarningMsg=1 QtCriticalMsg=2 QtFatalMsg=3 QtInfoMsg=4
    switch (qtMsgType) {
    case 0:
        return QString::fromLatin1(level::Debug);
    case 1:
        return QString::fromLatin1(level::Warn);
    case 2:
        return QString::fromLatin1(level::Error);
    case 3:
        return QString::fromLatin1(level::Fatal);
    case 4:
        return QString::fromLatin1(level::Info);
    default:
        return QString::fromLatin1(level::Info);
    }
}

namespace
{

PositionalSpec positional(const QString &name, const QString &jsonKey, ArgType type,
                          bool required = false, bool variadic = false,
                          const QString &missingMessage = QString())
{
    PositionalSpec spec;
    spec.name = name;
    spec.jsonKey = jsonKey;
    spec.type = type;
    spec.required = required;
    spec.variadic = variadic;
    spec.missingMessage = missingMessage;
    return spec;
}

OptionSpec stringOpt(const QString &name, const QString &jsonKey, const QString &shortName = QString(),
                     const QString &valueName = QString(), const QString &description = QString())
{
    OptionSpec opt;
    opt.name = name;
    opt.shortName = shortName;
    opt.jsonKey = jsonKey;
    opt.type = ArgType::String;
    opt.takesValue = true;
    opt.valueName = valueName;
    opt.description = description;
    return opt;
}

OptionSpec intOpt(const QString &name, const QString &jsonKey, const QString &shortName = QString(),
                  const QString &valueName = QString(), const QString &description = QString())
{
    OptionSpec opt;
    opt.name = name;
    opt.shortName = shortName;
    opt.jsonKey = jsonKey;
    opt.type = ArgType::Int;
    opt.takesValue = true;
    opt.valueName = valueName;
    opt.description = description;
    return opt;
}

OptionSpec flagOpt(const QString &name, const QString &jsonKey, const QString &shortName = QString(),
                   bool flagValue = true, const QString &description = QString())
{
    OptionSpec opt;
    opt.name = name;
    opt.shortName = shortName;
    opt.jsonKey = jsonKey;
    opt.type = ArgType::Bool;
    opt.takesValue = false;
    opt.flagValue = flagValue;
    opt.description = description;
    return opt;
}

OptionSpec triStateOpt(const QString &positive, const QString &negative, const QString &jsonKey,
                       StartBinding binding, const QString &description)
{
    OptionSpec opt;
    opt.name = positive;
    opt.negatedName = negative;
    opt.jsonKey = jsonKey;
    opt.type = ArgType::Bool;
    opt.takesValue = false;
    opt.description = description;
    opt.startBinding = binding;
    return opt;
}

// start 设备选项：显式声明映射到 DeviceParams 的哪个字段
OptionSpec deviceOpt(const QString &name, const QString &jsonKey, ArgType type, StartBinding binding,
                     const QString &valueName, const QString &description)
{
    OptionSpec opt;
    opt.name = name;
    opt.jsonKey = jsonKey;
    opt.type = type;
    opt.takesValue = true;
    opt.valueName = valueName;
    opt.description = description;
    opt.startBinding = binding;
    return opt;
}

QVector<CommandSpec> buildCommandTable()
{
    QVector<CommandSpec> list;

    // ping
    {
        CommandSpec cmd;
        cmd.name = "ping";
        cmd.handler = Handler::Ping;
        cmd.summary = QString::fromUtf8("检查主程序是否在运行");
        list.append(cmd);
    }

    // devices
    {
        CommandSpec cmd;
        cmd.name = "devices";
        cmd.handler = Handler::Devices;
        cmd.summary = QString::fromUtf8("列出全部设备及其连接/投屏状态");
        list.append(cmd);
    }

    // status [<serial>]
    {
        CommandSpec cmd;
        cmd.name = "status";
        cmd.handler = Handler::Devices;
        cmd.summary = QString::fromUtf8("同上，可只看单台设备");
        cmd.positionals.append(positional(key::Serial, key::Serial, ArgType::String));
        list.append(cmd);
    }

    // log [选项]
    {
        CommandSpec cmd;
        cmd.name = "log";
        cmd.handler = Handler::Log;
        cmd.summary = QString::fromUtf8("读取主程序日志");

        OptionSpec tail = intOpt("tail", key::Count, "n", "count", QString::fromUtf8("读取最近 N 条"));
        tail.alwaysSend = true;
        tail.defaultValue = "200";
        cmd.options.append(tail);

        cmd.options.append(stringOpt("level", key::Level, QString(), "level",
                                     QString::fromUtf8("只输出 >= 该级别：%1").arg(levelNames().join("/"))));
        cmd.options.append(flagOpt(opt::Follow, key::Follow, "f", true,
                                   QString::fromUtf8("持续跟踪新日志（Ctrl+C 退出）")));

        // --file 只要日志文件路径，强制 count=0（优先于 --tail）
        OptionSpec file = flagOpt(opt::File, QString(), QString(), true,
                                  QString::fromUtf8("只打印日志文件路径"));
        file.forceJsonKey = key::Count;
        file.forceJsonValue = "0";
        cmd.options.append(file);

        list.append(cmd);
    }

    // start <serial> [选项]
    {
        CommandSpec cmd;
        cmd.name = "start";
        cmd.handler = Handler::Start;
        cmd.summary = QString::fromUtf8("对指定设备启动投屏");
        cmd.positionals.append(positional(key::Serial, key::Serial, ArgType::String, true, false,
                                          QString::fromUtf8("start 需要指定设备序列号")));

        cmd.options.append(deviceOpt("max-size", key::MaxSize, ArgType::Int, StartBinding::MaxSize, "n",
                                     QString::fromUtf8("分辨率上限，0 表示原始")));
        cmd.options.append(deviceOpt("bit-rate", key::BitRate, ArgType::Int, StartBinding::BitRate, "bps",
                                     QString::fromUtf8("码率")));
        cmd.options.append(deviceOpt("max-fps", key::MaxFps, ArgType::Int, StartBinding::MaxFps, "n",
                                     QString::fromUtf8("帧率上限，0 表示不限制")));
        cmd.options.append(deviceOpt("lock-orientation", key::LockVideoOrientation, ArgType::Int,
                                     StartBinding::LockVideoOrientation, "n",
                                     QString::fromUtf8("锁定方向 0/90/180/270，-1 表示不锁定")));
        cmd.options.append(deviceOpt("codec-options", key::CodecOptions, ArgType::String,
                                     StartBinding::CodecOptions, "str",
                                     QString::fromUtf8("编码器参数，如 profile=1,level=2")));
        cmd.options.append(deviceOpt("codec-name", key::CodecName, ArgType::String,
                                     StartBinding::CodecName, "str",
                                     QString::fromUtf8("指定 H.264 编码器名称")));
        cmd.options.append(deviceOpt("push-file-path", key::PushFilePath, ArgType::String,
                                     StartBinding::PushFilePath, "dir",
                                     QString::fromUtf8("文件推送目录，必须以 / 结尾")));
        cmd.options.append(deviceOpt("server-remote-path", key::ServerRemotePath, ArgType::String,
                                     StartBinding::ServerRemotePath, "p",
                                     QString::fromUtf8("设备端 server 路径")));
        cmd.options.append(deviceOpt("log-level", key::LogLevel, ArgType::String, StartBinding::LogLevel,
                                     "level",
                                     QString::fromUtf8("设备端 server 日志级别 verbose/debug/info/warn/error")));
        cmd.options.append(deviceOpt("record-path", key::RecordPath, ArgType::String,
                                     StartBinding::RecordPath, "dir",
                                     QString::fromUtf8("录制保存目录")));
        cmd.options.append(deviceOpt("record-format", key::RecordFileFormat, ArgType::String,
                                     StartBinding::RecordFileFormat, "mp4|mkv",
                                     QString::fromUtf8("录制格式")));
        cmd.options.append(deviceOpt("game-script", key::GameScript, ArgType::String,
                                     StartBinding::GameScript, "file",
                                     QString::fromUtf8("游戏按键映射脚本")));

        // 三态布尔：正反开关都没给就不下发，沿用主程序 UI / config.ini 的当前值
        cmd.options.append(triStateOpt("reverse", "no-reverse", key::UseReverse, StartBinding::UseReverse,
                                       QString::fromUtf8("使用 adb reverse（反向改用 adb forward）")));
        cmd.options.append(triStateOpt("close-screen", "no-close-screen", key::CloseScreen,
                                       StartBinding::CloseScreen, QString::fromUtf8("启动后自动息屏")));
        cmd.options.append(triStateOpt("stay-awake", "no-stay-awake", key::StayAwake,
                                       StartBinding::StayAwake, QString::fromUtf8("保持设备唤醒")));
        cmd.options.append(triStateOpt("display", "not-display", key::Display, StartBinding::Display,
                                       QString::fromUtf8("显示画面（反向写法仅后台录制）")));
        cmd.options.append(triStateOpt("record", "no-record", key::RecordFile, StartBinding::RecordFile,
                                       QString::fromUtf8("录制到文件")));
        cmd.options.append(triStateOpt("render-expired-frames", "no-render-expired-frames",
                                       key::RenderExpiredFrames, StartBinding::RenderExpiredFrames,
                                       QString::fromUtf8("渲染过期帧")));

        OptionSpec timeout = intOpt("timeout", key::Timeout, QString(), "sec",
                                    QString::fromUtf8("等待连接成功的秒数"));
        timeout.alwaysSend = true;
        timeout.defaultValue = "20";
        timeout.startBinding = StartBinding::Control;
        cmd.options.append(timeout);

        OptionSpec noWait = flagOpt("no-wait", key::Wait, QString(), false,
                                    QString::fromUtf8("立即返回，不等待连接结果"));
        noWait.alwaysSend = true;
        noWait.defaultValue = "true";
        noWait.startBinding = StartBinding::Control;
        cmd.options.append(noWait);

        list.append(cmd);
    }

    // stop <serial>
    {
        CommandSpec cmd;
        cmd.name = "stop";
        cmd.handler = Handler::Stop;
        cmd.summary = QString::fromUtf8("停止指定设备的投屏");
        cmd.positionals.append(positional(key::Serial, key::Serial, ArgType::String, true, false,
                                          QString::fromUtf8("stop 需要指定设备序列号")));
        list.append(cmd);
    }

    // latency <serial> [选项]
    {
        CommandSpec cmd;
        cmd.name = "latency";
        cmd.handler = Handler::Latency;
        cmd.summary = QString::fromUtf8("查询键鼠事件分段时延并执行设备侧回环测试");
        cmd.positionals.append(positional(key::Serial, key::Serial, ArgType::String, true, false,
                                          QString::fromUtf8("latency 需要指定设备序列号")));

        OptionSpec probes = intOpt("probes", key::Probes, QString(), "n",
                                   QString::fromUtf8("设备侧回环探测次数"));
        probes.alwaysSend = true;
        probes.defaultValue = "10";
        cmd.options.append(probes);

        OptionSpec timeout = intOpt("timeout-ms", key::TimeoutMs, QString(), "ms",
                                    QString::fromUtf8("单次回环探测超时（毫秒）"));
        timeout.alwaysSend = true;
        timeout.defaultValue = "2000";
        cmd.options.append(timeout);

        list.append(cmd);
    }

    // connect <address>
    {
        CommandSpec cmd;
        cmd.name = "connect";
        cmd.handler = Handler::Connect;
        cmd.summary = QString::fromUtf8("无线连接设备，例如 192.168.31.66:5555");
        cmd.positionals.append(positional(key::Address, key::Address, ArgType::String, true, false,
                                          QString::fromUtf8("connect 需要指定设备地址，例如 192.168.31.66:5555")));
        list.append(cmd);
    }

    // disconnect [<address>]
    {
        CommandSpec cmd;
        cmd.name = "disconnect";
        cmd.handler = Handler::Disconnect;
        cmd.summary = QString::fromUtf8("断开无线设备，不带地址表示断开全部");
        cmd.positionals.append(positional(key::Address, key::Address, ArgType::String));
        list.append(cmd);
    }

    // tcpip [<serial>] [<port>]
    {
        CommandSpec cmd;
        cmd.name = "tcpip";
        cmd.handler = Handler::Tcpip;
        cmd.positionals.append(positional(key::Serial, key::Serial, ArgType::String));
        PositionalSpec port = positional(key::Port, key::Port, ArgType::Int);
        port.defaultValue = "5555";
        cmd.positionals.append(port);
        cmd.summary = QString::fromUtf8("开启设备无线调试（默认端口 %1）").arg(port.defaultValue);
        list.append(cmd);
    }

    // adb [--serial <serial>] -- <参数...>
    {
        CommandSpec cmd;
        cmd.name = "adb";
        cmd.handler = Handler::Adb;
        cmd.summary = QString::fromUtf8("透传 adb 命令");
        cmd.options.append(stringOpt(key::Serial, key::Serial, QString(), "serial",
                                     QString::fromUtf8("指定设备序列号")));
        cmd.positionals.append(positional(key::Args, key::Args, ArgType::StringList, true, true,
                                          QString::fromUtf8("adb 需要指定要透传的参数，例如 qtscrcpy-cli adb -- shell ls")));
        list.append(cmd);
    }

    // 本地命令（不发给服务端）
    {
        CommandSpec cmd;
        cmd.name = "help";
        cmd.handler = Handler::Help;
        cmd.remote = false;
        cmd.summary = QString::fromUtf8("显示本帮助");
        list.append(cmd);
    }
    {
        CommandSpec cmd;
        cmd.name = "version";
        cmd.handler = Handler::Version;
        cmd.remote = false;
        cmd.summary = QString::fromUtf8("显示版本");
        list.append(cmd);
    }

    return list;
}

QJsonValue toJsonValue(ArgType type, const QString &text)
{
    switch (type) {
    case ArgType::Int:
        return QJsonValue(text.toInt());
    case ArgType::Bool:
        return QJsonValue(text == QLatin1String("true") || text == QLatin1String("1"));
    case ArgType::StringList:
    case ArgType::String:
    default:
        return QJsonValue(text);
    }
}

ArgType jsonKeyType(const CommandSpec &spec, const QString &jsonKey)
{
    for (int i = 0; i < spec.options.size(); ++i) {
        if (spec.options.at(i).jsonKey == jsonKey) {
            return spec.options.at(i).type;
        }
    }
    for (int i = 0; i < spec.positionals.size(); ++i) {
        if (spec.positionals.at(i).jsonKey == jsonKey) {
            return spec.positionals.at(i).type;
        }
    }
    return ArgType::String;
}

bool valueMatchesType(ArgType type, const QJsonValue &value)
{
    switch (type) {
    case ArgType::String:
        return value.isString();
    case ArgType::Int:
        return value.isDouble();
    case ArgType::Bool:
        return value.isBool();
    case ArgType::StringList:
        return value.isArray();
    default:
        return false;
    }
}

// ---- usage 生成辅助 ----

QString optionValuePlaceholder(const OptionSpec &opt)
{
    return opt.valueName.isEmpty() ? QStringLiteral("value") : opt.valueName;
}

QString optionDisplay(const OptionSpec &opt)
{
    QString text;
    if (!opt.shortName.isEmpty()) {
        text += QString("-") + opt.shortName + ", ";
    }
    text += QString("--") + opt.name;
    if (opt.takesValue) {
        text += " <" + optionValuePlaceholder(opt) + ">";
    }
    if (!opt.negatedName.isEmpty()) {
        text += " / --" + opt.negatedName;
    }
    return text;
}

QString optionInlineUsage(const OptionSpec &opt)
{
    QString text = QString("[--") + opt.name;
    if (opt.takesValue) {
        text += " <" + optionValuePlaceholder(opt) + ">";
    }
    text += "]";
    return text;
}

QString positionalSynopsis(const PositionalSpec &pos)
{
    if (pos.variadic) {
        const QString core = QString("-- <%1...>").arg(pos.name);
        return pos.required ? core : QString("[%1]").arg(core);
    }
    if (pos.required) {
        return QString("<%1>").arg(pos.name);
    }
    return QString("[<%1>]").arg(pos.name);
}

QString commandSynopsis(const CommandSpec &spec)
{
    bool hasVariadic = false;
    for (int i = 0; i < spec.positionals.size(); ++i) {
        if (spec.positionals.at(i).variadic) {
            hasVariadic = true;
        }
    }

    QStringList parts;
    parts << spec.name;
    if (hasVariadic) {
        for (int i = 0; i < spec.options.size(); ++i) {
            parts << optionInlineUsage(spec.options.at(i));
        }
    }
    for (int i = 0; i < spec.positionals.size(); ++i) {
        parts << positionalSynopsis(spec.positionals.at(i));
    }
    if (!hasVariadic && !spec.options.isEmpty()) {
        parts << QString::fromUtf8("[选项]");
    }
    return parts.join(" ");
}

} // namespace

const QVector<CommandSpec> &commands()
{
    static const QVector<CommandSpec> table = buildCommandTable();
    return table;
}

const CommandSpec *findCommand(const QString &name)
{
    const QVector<CommandSpec> &table = commands();
    for (int i = 0; i < table.size(); ++i) {
        if (table.at(i).name == name) {
            return &table.at(i);
        }
    }
    return nullptr;
}

const OptionSpec *findOption(const CommandSpec &spec, const QString &token)
{
    if (token.startsWith("--")) {
        const QString name = token.mid(2);
        for (int i = 0; i < spec.options.size(); ++i) {
            const OptionSpec &opt = spec.options.at(i);
            if (name == opt.name) {
                return &opt;
            }
            if (!opt.negatedName.isEmpty() && name == opt.negatedName) {
                return &opt;
            }
        }
        return nullptr;
    }

    if (token.startsWith("-") && token.size() > 1) {
        const QString name = token.mid(1);
        for (int i = 0; i < spec.options.size(); ++i) {
            const OptionSpec &opt = spec.options.at(i);
            if (!opt.shortName.isEmpty() && name == opt.shortName) {
                return &opt;
            }
        }
    }
    return nullptr;
}

QString declaredDefault(const CommandSpec &spec, const QString &jsonKey)
{
    for (int i = 0; i < spec.options.size(); ++i) {
        const OptionSpec &opt = spec.options.at(i);
        if (opt.jsonKey == jsonKey && !opt.defaultValue.isEmpty()) {
            return opt.defaultValue;
        }
    }
    for (int i = 0; i < spec.positionals.size(); ++i) {
        const PositionalSpec &pos = spec.positionals.at(i);
        if (pos.jsonKey == jsonKey && !pos.defaultValue.isEmpty()) {
            return pos.defaultValue;
        }
    }
    return QString();
}

int intArg(const CommandSpec &spec, const QJsonObject &args, const QString &jsonKey)
{
    const QJsonValue value = args.value(jsonKey);
    if (value.isDouble()) {
        return value.toInt();
    }
    return declaredDefault(spec, jsonKey).toInt();
}

bool boolArg(const CommandSpec &spec, const QJsonObject &args, const QString &jsonKey)
{
    const QJsonValue value = args.value(jsonKey);
    if (value.isBool()) {
        return value.toBool();
    }
    return declaredDefault(spec, jsonKey) == QLatin1String("true");
}

QString stringArg(const CommandSpec &spec, const QJsonObject &args, const QString &jsonKey)
{
    const QJsonValue value = args.value(jsonKey);
    if (value.isString()) {
        return value.toString();
    }
    return declaredDefault(spec, jsonKey);
}

bool parseArgs(const QStringList &raw, ParsedArgs &parsed, QString &error)
{
    parsed = ParsedArgs();
    error.clear();

    const QStringList tokens = raw;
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

        // 选项查找限定在当前命令内，避免跨命令接受无关选项
        const CommandSpec *spec = parsed.command.isEmpty() ? nullptr : findCommand(parsed.command);

        if (token.startsWith("--")) {
            QString key = token;
            QString value;
            const int eq = token.indexOf('=');
            if (eq > 0) {
                key = token.left(eq);
                value = token.mid(eq + 1);
            }

            if (parsed.command.isEmpty()) {
                if (kGlobalJsonOption == key) {
                    parsed.json = true;
                    continue;
                }
                if (kGlobalHelpOption == key || kGlobalVersionOption == key) {
                    parsed.command = key.mid(2);
                    continue;
                }
                error = QString("unknown option before command: %1").arg(token);
                return false;
            }

            if (kGlobalJsonOption == key) {
                parsed.json = true;
                continue;
            }

            const OptionSpec *opt = spec ? findOption(*spec, key) : nullptr;
            if (!opt) {
                error = QString("unknown option: %1").arg(key);
                return false;
            }
            if (!opt->takesValue) {
                parsed.flags.insert(key.mid(2));
                continue;
            }
            if (eq <= 0) {
                if (i + 1 >= tokens.size()) {
                    error = QString("option requires a value: %1").arg(key);
                    return false;
                }
                value = tokens.at(++i);
            }
            parsed.values.insert(opt->name, value);
            continue;
        }

        if (token.startsWith("-") && token.size() > 1) {
            if (parsed.command.isEmpty()) {
                if (kGlobalHelpShort == token) {
                    parsed.command = "help";
                    continue;
                }
                if (kGlobalVersionShort == token) {
                    parsed.command = "version";
                    continue;
                }
                error = QString("unknown option: %1").arg(token);
                return false;
            }

            const OptionSpec *opt = spec ? findOption(*spec, token) : nullptr;
            if (!opt) {
                error = QString("unknown option: %1").arg(token);
                return false;
            }
            if (opt->takesValue) {
                if (i + 1 >= tokens.size()) {
                    error = QString("option requires a value: %1").arg(token);
                    return false;
                }
                parsed.values.insert(opt->name, tokens.at(++i));
                continue;
            }
            parsed.flags.insert(opt->name);
            continue;
        }

        if (parsed.command.isEmpty()) {
            parsed.command = token;
        } else {
            parsed.positionals.append(token);
        }
    }

    return true;
}

bool buildRequestArgs(const CommandSpec &spec, const ParsedArgs &parsed, QJsonObject &args, QString &error)
{
    args = QJsonObject();
    error.clear();

    int posIndex = 0;
    for (int i = 0; i < spec.positionals.size(); ++i) {
        const PositionalSpec &pos = spec.positionals.at(i);
        if (pos.variadic) {
            QJsonArray values;
            while (posIndex < parsed.positionals.size()) {
                values.append(parsed.positionals.at(posIndex++));
            }
            if (pos.required && values.isEmpty()) {
                error = pos.missingMessage;
                return false;
            }
            if (!values.isEmpty()) {
                args.insert(pos.jsonKey, values);
            }
            continue;
        }

        if (posIndex < parsed.positionals.size()) {
            const QString text = parsed.positionals.at(posIndex++);
            args.insert(pos.jsonKey, toJsonValue(pos.type, text));
        } else if (pos.required) {
            error = pos.missingMessage;
            return false;
        }
    }

    for (int i = 0; i < spec.options.size(); ++i) {
        const OptionSpec &opt = spec.options.at(i);
        if (opt.type == ArgType::Bool) {
            bool hasValue = false;
            bool value = false;
            if (!opt.negatedName.isEmpty()) {
                if (parsed.flags.contains(opt.name)) {
                    hasValue = true;
                    value = true;
                } else if (parsed.flags.contains(opt.negatedName)) {
                    hasValue = true;
                    value = false;
                }
            } else if (parsed.flags.contains(opt.name)) {
                hasValue = true;
                value = opt.flagValue;
            }

            if (hasValue) {
                if (!opt.jsonKey.isEmpty()) {
                    args.insert(opt.jsonKey, QJsonValue(value));
                }
            } else if (opt.alwaysSend && !opt.jsonKey.isEmpty()) {
                args.insert(opt.jsonKey, toJsonValue(ArgType::Bool, opt.defaultValue));
            }
            continue;
        }

        if (parsed.values.contains(opt.name)) {
            if (!opt.jsonKey.isEmpty()) {
                args.insert(opt.jsonKey, toJsonValue(opt.type, parsed.values.value(opt.name)));
            }
        } else if (opt.alwaysSend && !opt.jsonKey.isEmpty()) {
            args.insert(opt.jsonKey, toJsonValue(opt.type, opt.defaultValue));
        }
    }

    // 强制覆盖（如 log --file -> count=0）放在普通选项之后，保证优先级最高
    for (int i = 0; i < spec.options.size(); ++i) {
        const OptionSpec &opt = spec.options.at(i);
        if (opt.forceJsonKey.isEmpty()) {
            continue;
        }
        const bool present = parsed.flags.contains(opt.name)
                             || (!opt.negatedName.isEmpty() && parsed.flags.contains(opt.negatedName));
        if (!present) {
            continue;
        }
        const ArgType targetType = jsonKeyType(spec, opt.forceJsonKey);
        args.insert(opt.forceJsonKey, toJsonValue(targetType, opt.forceJsonValue));
    }

    return true;
}

bool validateRequestArgs(const CommandSpec &spec, const QJsonObject &args, QString &error)
{
    error.clear();

    // 只允许当前命令声明的键：拒绝未知键与其它命令的选项
    QSet<QString> allowedKeys;
    for (int i = 0; i < spec.positionals.size(); ++i) {
        allowedKeys.insert(spec.positionals.at(i).jsonKey);
    }
    for (int i = 0; i < spec.options.size(); ++i) {
        const OptionSpec &opt = spec.options.at(i);
        if (!opt.jsonKey.isEmpty()) {
            allowedKeys.insert(opt.jsonKey);
        }
    }
    const QStringList actualKeys = args.keys();
    for (int i = 0; i < actualKeys.size(); ++i) {
        if (!allowedKeys.contains(actualKeys.at(i))) {
            error = QString("unknown argument: %1").arg(actualKeys.at(i));
            return false;
        }
    }

    for (int i = 0; i < spec.positionals.size(); ++i) {
        const PositionalSpec &pos = spec.positionals.at(i);
        const QJsonValue value = args.value(pos.jsonKey);
        if (value.isUndefined() || value.isNull()) {
            if (pos.required) {
                error = QString("missing argument: %1").arg(pos.name);
                return false;
            }
            continue;
        }
        if (!valueMatchesType(pos.type, value)) {
            error = QString("invalid argument type: %1").arg(pos.name);
            return false;
        }
        if (pos.type == ArgType::String && pos.required && value.toString().trimmed().isEmpty()) {
            error = QString("missing argument: %1").arg(pos.name);
            return false;
        }
        if (pos.type == ArgType::StringList) {
            const QJsonArray list = value.toArray();
            if (pos.required && list.isEmpty()) {
                error = QString("missing argument: %1").arg(pos.name);
                return false;
            }
            for (int j = 0; j < list.size(); ++j) {
                if (!list.at(j).isString()) {
                    error = QString("invalid argument type: %1").arg(pos.name);
                    return false;
                }
            }
        }
    }

    for (int i = 0; i < spec.options.size(); ++i) {
        const OptionSpec &opt = spec.options.at(i);
        if (opt.jsonKey.isEmpty()) {
            continue;
        }
        const QJsonValue value = args.value(opt.jsonKey);
        if (value.isUndefined() || value.isNull()) {
            continue;
        }
        if (!valueMatchesType(opt.type, value)) {
            error = QString("invalid argument type: %1").arg(opt.jsonKey);
            return false;
        }
    }

    return true;
}

bool validateProtocolVersion(const QJsonObject &request, QString &error)
{
    error.clear();
    const QJsonValue value = request.value(key::Version);
    if (value.isUndefined() || value.isNull()) {
        error = QString("missing protocol version");
        return false;
    }
    if (!value.isDouble()) {
        error = QString("invalid protocol version");
        return false;
    }
    if (value.toInt() != kProtocolVersion) {
        error = QString("protocol version mismatch: client %1, server %2")
                    .arg(value.toInt())
                    .arg(kProtocolVersion);
        return false;
    }
    return true;
}

QString formatUsage()
{
    QString text;
    text += QString::fromUtf8("qtscrcpy-cli - QtScrcpy 命令行客户端（需要 QtScrcpy 主程序正在运行）\n\n");
    text += QString::fromUtf8("用法: qtscrcpy-cli [%1] <命令> [参数...]\n\n").arg(QString::fromLatin1(kGlobalJsonOption));
    text += QString::fromUtf8("命令:\n");

    const QVector<CommandSpec> &table = commands();
    for (int i = 0; i < table.size(); ++i) {
        const CommandSpec &spec = table.at(i);
        text += QString("  %1  %2\n").arg(commandSynopsis(spec), -29).arg(spec.summary);

        bool hasTriState = false;
        for (int j = 0; j < spec.options.size(); ++j) {
            const OptionSpec &opt = spec.options.at(j);
            QString desc = opt.description;
            if (opt.type != ArgType::Bool && !opt.defaultValue.isEmpty()) {
                desc += QString::fromUtf8("（默认 %1）").arg(opt.defaultValue);
            }
            text += QString("      %1  %2\n").arg(optionDisplay(opt), -25).arg(desc);
            if (!opt.negatedName.isEmpty()) {
                hasTriState = true;
            }
        }

        if (hasTriState) {
            text += QString::fromUtf8("      未显式指定的选项一律沿用主程序 UI / config.ini 的当前值；\n");
            QStringList pairs;
            for (int j = 0; j < spec.options.size(); ++j) {
                const OptionSpec &opt = spec.options.at(j);
                if (!opt.negatedName.isEmpty()) {
                    pairs << QString("--%1/--%2").arg(opt.name, opt.negatedName);
                }
            }
            text += QString::fromUtf8("      三态布尔选项支持正反写法：%1\n")
                        .arg(pairs.join(QString::fromUtf8("、")));
        }
    }

    text += QString::fromUtf8("\n全局选项:\n");
    text += QString("  %1  %2\n")
                .arg(QString::fromLatin1(kGlobalJsonOption), -29)
                .arg(QString::fromUtf8("以 JSON 输出（每条一行），便于脚本处理"));
    text += QString("  %1  %2\n")
                .arg(QString("%1, %2").arg(QString::fromLatin1(kGlobalHelpShort),
                                           QString::fromLatin1(kGlobalHelpOption)),
                     -29)
                .arg(QString::fromUtf8("显示本帮助"));
    text += QString("  %1  %2\n")
                .arg(QString("%1, %2").arg(QString::fromLatin1(kGlobalVersionShort),
                                           QString::fromLatin1(kGlobalVersionOption)),
                     -29)
                .arg(QString::fromUtf8("显示版本"));

    text += QString::fromUtf8("\n示例:\n"
                              "  qtscrcpy-cli devices\n"
                              "  qtscrcpy-cli status --json\n"
                              "  qtscrcpy-cli log -n 50 -f\n"
                              "  qtscrcpy-cli start 192.168.31.66:5555 --max-size 1080\n"
                              "  qtscrcpy-cli adb --serial ABC123 -- shell input keyevent 3\n");
    return text;
}

} // namespace cli
