#include "clicommands.h"

namespace cli
{

namespace
{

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
