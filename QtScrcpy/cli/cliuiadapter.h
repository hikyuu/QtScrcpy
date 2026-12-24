#ifndef CLIUIADAPTER_H
#define CLIUIADAPTER_H

#include <QJsonObject>
#include <QJsonValue>
#include <QString>

#include "../QtScrcpyCore/include/QtScrcpyCoreDef.h"
#include "clicommands.h"

// CLI 服务端需要的 UI 能力，仅暴露设备参数组装。
// 正式程序里由 Dialog 实现（读取 UI / config.ini）；测试可提供假实现，无需 QWidget。
class CliUiAdapter
{
public:
    virtual ~CliUiAdapter() {}
    virtual qsc::DeviceParams buildDeviceParams(const QString &serial) = 0;
};

namespace cli
{

// 把一个已解析的 start 选项值写入 DeviceParams（映射关系由 OptionSpec::startBinding 声明）。
// 返回 false 表示该选项尚未归类（StartBinding::Unset）或映射分支缺失，避免静默丢弃。
inline bool applyStartOption(const OptionSpec &opt, const QJsonValue &value, qsc::DeviceParams &params)
{
    switch (opt.startBinding) {
    case StartBinding::Control:
        // timeout / no-wait 只由服务端 start 流程消费，不写入设备参数
        return true;
    case StartBinding::MaxSize: {
        const int maxSize = value.toInt(static_cast<int>(params.maxSize));
        params.maxSize = static_cast<quint16>(maxSize < 0 ? 0 : maxSize);
        return true;
    }
    case StartBinding::BitRate:
        params.bitRate = static_cast<quint32>(value.toInt(static_cast<int>(params.bitRate)));
        return true;
    case StartBinding::MaxFps:
        params.maxFps = static_cast<quint32>(value.toInt(static_cast<int>(params.maxFps)));
        return true;
    case StartBinding::LockVideoOrientation:
        params.lockVideoOrientation = value.toInt(params.lockVideoOrientation);
        return true;
    case StartBinding::CodecOptions:
        params.codecOptions = value.toString();
        return true;
    case StartBinding::CodecName:
        params.codecName = value.toString();
        return true;
    case StartBinding::PushFilePath:
        params.pushFilePath = value.toString();
        return true;
    case StartBinding::ServerRemotePath:
        params.serverRemotePath = value.toString();
        return true;
    case StartBinding::LogLevel:
        params.logLevel = value.toString();
        return true;
    case StartBinding::RecordPath:
        params.recordPath = value.toString();
        return true;
    case StartBinding::RecordFileFormat:
        params.recordFileFormat = value.toString();
        return true;
    case StartBinding::GameScript:
        params.gameScript = value.toString();
        return true;
    case StartBinding::UseReverse:
        params.useReverse = value.toBool(params.useReverse);
        return true;
    case StartBinding::CloseScreen:
        params.closeScreen = value.toBool(params.closeScreen);
        return true;
    case StartBinding::StayAwake:
        params.stayAwake = value.toBool(params.stayAwake);
        return true;
    case StartBinding::Display:
        params.display = value.toBool(params.display);
        return true;
    case StartBinding::RecordFile:
        params.recordFile = value.toBool(params.recordFile);
        return true;
    case StartBinding::RenderExpiredFrames:
        params.renderExpiredFrames = value.toBool(params.renderExpiredFrames);
        return true;
    case StartBinding::Unset:
    default:
        return false;
    }
}

// 表驱动把 start 请求里的可选项覆盖到基准设备参数上；请求中未出现的键保持 params 原值。
// 逐项按命令表的 OptionSpec::startBinding 分派，新增 start 选项漏归类会报错而不是静默丢弃。
inline bool applyStartArgs(const CommandSpec &spec, const QJsonObject &args,
                           qsc::DeviceParams &params, QString *error = nullptr)
{
    for (int i = 0; i < spec.options.size(); ++i) {
        const OptionSpec &opt = spec.options.at(i);
        if (opt.jsonKey.isEmpty() || !args.contains(opt.jsonKey)) {
            continue;
        }
        if (!applyStartOption(opt, args.value(opt.jsonKey), params)) {
            if (error) {
                *error = QString("unmapped start option: %1")
                             .arg(opt.name.isEmpty() ? opt.jsonKey : opt.name);
            }
            return false;
        }
    }
    return true;
}

// 兼容旧调用：按 Handler::Start 找到 start 命令后走同一张表。
inline bool applyStartArgs(const QJsonObject &args, qsc::DeviceParams &params, QString *error = nullptr)
{
    const QVector<CommandSpec> &table = commands();
    for (int i = 0; i < table.size(); ++i) {
        if (Handler::Start == table.at(i).handler) {
            return applyStartArgs(table.at(i), args, params, error);
        }
    }
    if (error) {
        *error = QString("start command not found");
    }
    return false;
}

} // namespace cli

#endif // CLIUIADAPTER_H
