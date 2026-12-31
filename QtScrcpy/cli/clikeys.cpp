#include "clicommands.h"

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

} // namespace cli
