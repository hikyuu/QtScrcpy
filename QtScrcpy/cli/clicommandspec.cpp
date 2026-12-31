#include "clicommands.h"

#include <QJsonValue>

namespace cli
{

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

} // namespace cli
