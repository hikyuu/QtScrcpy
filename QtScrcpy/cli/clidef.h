#ifndef CLIDEF_H
#define CLIDEF_H

#include <QString>

// qtscrcpy-cli 与主程序之间的本地 IPC 协议定义
// 传输：QLocalServer / QLocalSocket（Windows 具名管道、Unix domain socket）
// 编码：JSON Lines（每行一个 JSON 对象，以 '\n' 结尾，UTF-8）
namespace cli
{

    // 协议版本，客户端与服务端不一致时直接报错，避免静默错位
    const int kProtocolVersion = 1;

    // 单条请求等待响应的默认超时（毫秒）
    const int kRequestTimeoutMs = 30000;

    // 日志订阅推送的事件名
    const char kEventLog[] = "log";

    // 具名管道名称。为避免不同用户互相干扰，拼上用户名。
    // 注意：同一用户的多个 QtScrcpy 实例会争抢同一个名字，本项目按单实例设计。
    inline QString pipeName()
    {
        QString user = QString::fromLocal8Bit(qgetenv("USERNAME"));
        if (user.isEmpty()) {
            user = QString::fromLocal8Bit(qgetenv("USER"));
        }
        if (user.isEmpty()) {
            user = QStringLiteral("default");
        }
        return QStringLiteral("QtScrcpy-%1").arg(user);
    }

    // 日志级别名称（顺序即权重，用于按级别过滤）
    inline QString levelNameFromQtMsgType(int qtMsgType)
    {
        // 不直接依赖 <QDebug>，这里按 QtMsgType 的取值映射
        // QtDebugMsg=0 QtWarningMsg=1 QtCriticalMsg=2 QtFatalMsg=3 QtInfoMsg=4
        switch (qtMsgType) {
        case 0:
            return QStringLiteral("debug");
        case 1:
            return QStringLiteral("warn");
        case 2:
            return QStringLiteral("error");
        case 3:
            return QStringLiteral("fatal");
        case 4:
            return QStringLiteral("info");
        default:
            return QStringLiteral("info");
        }
    }

} // namespace cli

#endif // CLIDEF_H
