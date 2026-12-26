#ifndef CLICOMMANDS_H
#define CLICOMMANDS_H

#include <QJsonObject>
#include <QMap>
#include <QSet>
#include <QString>
#include <QStringList>
#include <QVector>

// qtscrcpy-cli 与主程序共享的命令 / 协议明细表。
// 客户端据此解析 argv、组装请求；服务端据此路由命令、校验参数。
// 只依赖 QtCore，不依赖 QWidget / QLocalSocket / QApplication，便于单元测试。
namespace cli
{

// ---- 协议常量（唯一来源：客户端、服务端、日志总线共用） ----

// 协议版本，客户端与服务端不一致时直接报错，避免静默错位
const int kProtocolVersion = 1;

// 单条请求等待响应的默认超时（毫秒）
const int kRequestTimeoutMs = 30000;

// 日志订阅推送的事件名
const char kEventLog[] = "log";

// 全局选项 token（解析器与 usage 共用）
const char kGlobalJsonOption[] = "--json";
const char kGlobalHelpOption[] = "--help";
const char kGlobalHelpShort[] = "-h";
const char kGlobalVersionOption[] = "--version";
const char kGlobalVersionShort[] = "-v";

// 协议 JSON 键名：客户端、服务端、协议明细表统一引用这里，避免各写一份字面量
namespace key
{
    // 请求 / 响应 / 事件信封
    extern const char Version[]; // "v"
    extern const char Id[];
    extern const char Cmd[];
    extern const char Args[];
    extern const char Ok[];
    extern const char Error[];
    extern const char Data[];
    extern const char Event[];

    // 请求 args
    extern const char Serial[];
    extern const char Count[];
    extern const char Level[];
    extern const char Follow[];
    extern const char MaxSize[];
    extern const char BitRate[];
    extern const char MaxFps[];
    extern const char UseReverse[];
    extern const char CloseScreen[];
    extern const char StayAwake[];
    extern const char Display[];
    extern const char RecordFile[];
    extern const char RecordPath[];
    extern const char GameScript[];
    extern const char LockVideoOrientation[];
    extern const char RecordFileFormat[];
    extern const char RenderExpiredFrames[];
    extern const char CodecOptions[];
    extern const char CodecName[];
    extern const char PushFilePath[];
    extern const char ServerRemotePath[];
    extern const char LogLevel[];
    extern const char Timeout[];
    extern const char Wait[];
    extern const char Address[];
    extern const char Port[];
    extern const char Probes[];
    extern const char TimeoutMs[];

    extern const char Host[];
    extern const char Traced[];
    extern const char Samples[];
    extern const char Stages[];
    extern const char GuiToEnqueue[];
    extern const char QueueWait[];
    extern const char SerializeWrite[];
    extern const char Total[];
    extern const char Loopback[];
    extern const char Requested[];
    extern const char Received[];
    extern const char Lost[];
    extern const char Rtt[];
    extern const char P50Ms[];
    extern const char P95Ms[];
    extern const char P99Ms[];
    extern const char MaxMs[];
    extern const char AvgMs[];

    // 响应 data / 事件 data
    extern const char ProtocolVersion[]; // "version"
    extern const char AppVersion[];
    extern const char Pid[];
    extern const char LogFile[];
    extern const char File[];
    extern const char Entries[];
    extern const char Time[];
    extern const char Msg[];
    extern const char Devices[];
    extern const char Stream[];
    extern const char State[];
    extern const char Streaming[];
    extern const char Size[];
    extern const char Fps[];
    extern const char AdbState[];
    extern const char Nickname[];
    extern const char Model[];
    extern const char Stopped[];
    extern const char StdOut[];
    extern const char StdErr[];
    extern const char Success[];
}

// 协议里的固定状态值
namespace value
{
    extern const char Streaming[];  // "streaming"
    extern const char Connecting[]; // "connecting"
    extern const char Idle[];       // "idle"
    extern const char Unknown[];    // "unknown"
}

// 日志级别词表（顺序即权重，用于按级别过滤；LogBus 与 log 命令共用）
namespace level
{
    extern const char Debug[];
    extern const char Info[];
    extern const char Warn[];
    extern const char Error[];
    extern const char Fatal[];
}

// CLI 选项名（供客户端在明细表之外查询某个开关是否出现）
namespace opt
{
    extern const char File[];   // "file"
    extern const char Follow[]; // "follow"
}

enum class ArgType
{
    String,
    Int,
    Bool,
    StringList
};

// 命令对应的服务端处理路径（客户端也按它选择响应渲染方式）
enum class Handler
{
    Ping,
    Devices,
    Log,
    Start,
    Stop,
    Latency,
    Connect,
    Disconnect,
    Tcpip,
    Adb,
    Help,
    Version
};

// start 选项的去向。必须显式归类，避免新增 start 选项后映射被静默丢弃：
// - Unset：尚未归类，applyStartArgs 会报错；
// - Control：只由服务端 start 流程消费，不写入 DeviceParams（如 timeout / no-wait）；
// - 其余：映射到 DeviceParams 的对应字段。
enum class StartBinding
{
    Unset = 0,
    Control,
    MaxSize,
    BitRate,
    MaxFps,
    LockVideoOrientation,
    CodecOptions,
    CodecName,
    PushFilePath,
    ServerRemotePath,
    LogLevel,
    RecordPath,
    RecordFileFormat,
    GameScript,
    UseReverse,
    CloseScreen,
    StayAwake,
    Display,
    RecordFile,
    RenderExpiredFrames
};

struct PositionalSpec
{
    QString name;           // 错误信息里的参数名
    QString jsonKey;        // 映射到请求 args 的键
    ArgType type = ArgType::String;
    bool required = false;
    bool variadic = false;  // 收集剩余全部位置参数为 StringList
    QString missingMessage; // 客户端缺少必填位置参数时的提示文案
    QString defaultValue;   // 未指定时服务端使用的默认值（如 tcpip 端口）
    QString description;    // usage 说明
};

struct OptionSpec
{
    QString name;         // 长选项名，不含 "--"
    QString shortName;    // 短选项名，不含 "-"
    QString negatedName;  // 三态布尔的反向长选项名，不含 "--"
    QString jsonKey;      // 映射到请求 args 的键；空表示该选项不直接下发
    ArgType type = ArgType::String;
    bool takesValue = true;
    bool alwaysSend = false;  // 未指定时也按 defaultValue 下发
    QString defaultValue;     // alwaysSend 时未指定使用的值
    bool flagValue = true;    // 布尔开关出现时写入的值
    QString forceJsonKey;     // 该开关出现时强制覆盖的键（如 log --file -> count=0）
    QString forceJsonValue;   // 覆盖值，按目标键类型转换
    QString valueName;        // usage 里的值占位名（如 count / bps）
    QString description;      // usage 说明
    StartBinding startBinding = StartBinding::Unset; // start 选项的去向
};

struct CommandSpec
{
    QString name;
    Handler handler = Handler::Ping;
    bool remote = true; // false 表示本地命令（help / version），不发给服务端
    QString summary;    // usage 里的一句话说明
    QVector<PositionalSpec> positionals;
    QVector<OptionSpec> options;
};

// 命令行解析结果（与明细表配套）
struct ParsedArgs
{
    bool json = false;
    QString command;
    QStringList positionals;
    QMap<QString, QString> values; // 选项名 -> 值
    QSet<QString> flags;           // 出现的开关选项名

    bool hasValue(const QString &name) const { return values.contains(name); }
    QString value(const QString &name, const QString &defaultValue = QString()) const
    {
        return values.value(name, defaultValue);
    }
    bool hasFlag(const QString &name) const { return flags.contains(name); }
};

// 协议明细表（静态常量表）
const QVector<CommandSpec> &commands();
const CommandSpec *findCommand(const QString &name);
// 在指定命令的选项表内按 token（--long / -s / --negated）查找选项
const OptionSpec *findOption(const CommandSpec &spec, const QString &token);

// 参数默认值 / 读取：默认值只在命令表声明一次，客户端与服务端共用
QString declaredDefault(const CommandSpec &spec, const QString &jsonKey);
int intArg(const CommandSpec &spec, const QJsonObject &args, const QString &jsonKey);
bool boolArg(const CommandSpec &spec, const QJsonObject &args, const QString &jsonKey);
QString stringArg(const CommandSpec &spec, const QJsonObject &args, const QString &jsonKey);

// 日志级别词表
const QStringList &levelNames();
int levelWeight(const QString &level);
QString levelFromQtMsgType(int qtMsgType);

// 客户端：解析 argv（选项查找限定在当前命令内）
bool parseArgs(const QStringList &raw, ParsedArgs &parsed, QString &error);
// 客户端：按明细表把解析结果组装成请求 args
bool buildRequestArgs(const CommandSpec &spec, const ParsedArgs &parsed, QJsonObject &args, QString &error);
// 服务端：按明细表校验请求 args（未知键、必填项与类型）
bool validateRequestArgs(const CommandSpec &spec, const QJsonObject &args, QString &error);
// 服务端：校验请求信封里的协议版本字段 v
bool validateProtocolVersion(const QJsonObject &request, QString &error);
// 由命令表生成 usage 文本（qtscrcpy-cli --help）
QString formatUsage();

} // namespace cli

#endif // CLICOMMANDS_H
