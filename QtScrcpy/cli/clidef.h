#ifndef CLIDEF_H
#define CLIDEF_H

#include <QString>

#include "clicommands.h"

// qtscrcpy-cli 与主程序之间的本地 IPC 协议定义
// 传输：QLocalServer / QLocalSocket（Windows 具名管道、Unix domain socket）
// 编码：JSON Lines（每行一个 JSON 对象，以 '\n' 结尾，UTF-8）
//
// 协议常量（kProtocolVersion / kRequestTimeoutMs / kEventLog）与日志级别词表
// 统一由 clicommands 定义，这里只保留本地 IPC 辅助函数。
namespace cli
{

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

    // 兼容旧调用：日志级别名统一由 clicommands 的级别词表提供
    inline QString levelNameFromQtMsgType(int qtMsgType)
    {
        return levelFromQtMsgType(qtMsgType);
    }

} // namespace cli

#endif // CLIDEF_H
