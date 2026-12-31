#include "clicommands.h"

#include <QJsonArray>
#include <QJsonValue>

namespace cli
{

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

} // namespace cli
