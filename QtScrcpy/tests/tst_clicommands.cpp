#include <QtTest/QtTest>

#include <QJsonDocument>
#include <QJsonObject>
#include <QSet>
#include <QStringList>

#include "clicommands.h"
#include "clitesthelpers.h"

using namespace clitest;

class CliCommandsTest : public QObject
{
    Q_OBJECT

private slots:
    void tableIsWellFormed();
    void everyCommandOptionRoundTrips();
    void usageGeneratedFromTable();
};

void CliCommandsTest::tableIsWellFormed()
{
    const QVector<cli::CommandSpec> &table = cli::commands();
    QVERIFY(!table.isEmpty());

    QSet<QString> commandNames;
    QSet<QString> optionTokens;
    QSet<int> handlers;

    for (int i = 0; i < table.size(); ++i) {
        const cli::CommandSpec &spec = table.at(i);
        QVERIFY(!spec.name.isEmpty());
        QVERIFY2(!commandNames.contains(spec.name), qPrintable(spec.name));
        commandNames.insert(spec.name);
        handlers.insert(static_cast<int>(spec.handler));

        // findCommand 必须返回表内同一条目
        QVERIFY(cli::findCommand(spec.name) == &spec);

        const bool local = (cli::Handler::Help == spec.handler || cli::Handler::Version == spec.handler);
        QCOMPARE(spec.remote, !local);

        QSet<QString> jsonKeys;
        for (int p = 0; p < spec.positionals.size(); ++p) {
            const cli::PositionalSpec &pos = spec.positionals.at(p);
            QVERIFY(!pos.name.isEmpty());
            QVERIFY(!pos.jsonKey.isEmpty());
            QVERIFY2(!jsonKeys.contains(pos.jsonKey), qPrintable(spec.name + ":" + pos.jsonKey));
            jsonKeys.insert(pos.jsonKey);
            if (pos.required) {
                QVERIFY(!pos.missingMessage.isEmpty());
            }
        }

        for (int o = 0; o < spec.options.size(); ++o) {
            const cli::OptionSpec &opt = spec.options.at(o);
            QVERIFY(!opt.name.isEmpty());
            QVERIFY2(!jsonKeys.contains(opt.jsonKey),
                     qPrintable(spec.name + ":" + opt.jsonKey));
            if (!opt.jsonKey.isEmpty()) {
                jsonKeys.insert(opt.jsonKey);
            } else {
                // 不直接下发 JSON 的选项必须通过 forceJsonKey 生效
                QVERIFY(!opt.forceJsonKey.isEmpty());
            }
            if (opt.type == cli::ArgType::Bool) {
                QVERIFY(!opt.takesValue);
            } else {
                QVERIFY(opt.takesValue);
            }
            if (opt.alwaysSend) {
                QVERIFY(!opt.defaultValue.isEmpty());
            }

            QStringList tokens;
            tokens << QString("--") + opt.name;
            if (!opt.shortName.isEmpty()) {
                tokens << QString("-") + opt.shortName;
            }
            if (!opt.negatedName.isEmpty()) {
                tokens << QString("--") + opt.negatedName;
            }
            for (int t = 0; t < tokens.size(); ++t) {
                const QString &token = tokens.at(t);
                QVERIFY2(!optionTokens.contains(token),
                         qPrintable(QString("duplicated option token: %1 (%2)").arg(token, spec.name)));
                optionTokens.insert(token);
            }
        }
    }

    // 所有命令 handler 都必须出现在表里
    QVERIFY(handlers.contains(static_cast<int>(cli::Handler::Ping)));
    QVERIFY(handlers.contains(static_cast<int>(cli::Handler::Devices)));
    QVERIFY(handlers.contains(static_cast<int>(cli::Handler::Log)));
    QVERIFY(handlers.contains(static_cast<int>(cli::Handler::Start)));
    QVERIFY(handlers.contains(static_cast<int>(cli::Handler::Stop)));
    QVERIFY(handlers.contains(static_cast<int>(cli::Handler::Latency)));
    QVERIFY(handlers.contains(static_cast<int>(cli::Handler::Connect)));
    QVERIFY(handlers.contains(static_cast<int>(cli::Handler::Disconnect)));
    QVERIFY(handlers.contains(static_cast<int>(cli::Handler::Tcpip)));
    QVERIFY(handlers.contains(static_cast<int>(cli::Handler::Adb)));
    QVERIFY(handlers.contains(static_cast<int>(cli::Handler::Help)));
    QVERIFY(handlers.contains(static_cast<int>(cli::Handler::Version)));
}

void CliCommandsTest::everyCommandOptionRoundTrips()
{
    const QVector<cli::CommandSpec> &table = cli::commands();
    for (int c = 0; c < table.size(); ++c) {
        const cli::CommandSpec &spec = table.at(c);
        const QStringList base = QStringList() << spec.name << requiredPositionals(spec);

        cli::ParsedArgs baseParsed;
        QString error;
        QVERIFY2(cli::parseArgs(base, baseParsed, error),
                 qPrintable(QString("%1: %2").arg(spec.name, error)));
        QCOMPARE(baseParsed.command, spec.name);

        QJsonObject baseArgs;
        QVERIFY2(cli::buildRequestArgs(spec, baseParsed, baseArgs, error),
                 qPrintable(QString("%1: %2").arg(spec.name, error)));
        QVERIFY2(cli::validateRequestArgs(spec, baseArgs, error),
                 qPrintable(QString("%1: %2").arg(spec.name, error)));

        // 未指定选项时，alwaysSend 的默认值必须下发且类型正确
        for (int o = 0; o < spec.options.size(); ++o) {
            const cli::OptionSpec &opt = spec.options.at(o);
            if (!opt.alwaysSend || opt.jsonKey.isEmpty()) {
                continue;
            }
            QVERIFY2(baseArgs.contains(opt.jsonKey),
                     qPrintable(QString("%1: missing default %2").arg(spec.name, opt.jsonKey)));
            const QJsonValue value = baseArgs.value(opt.jsonKey);
            if (opt.type == cli::ArgType::Int) {
                QVERIFY2(value.isDouble(), qPrintable(spec.name + ":" + opt.jsonKey));
                QCOMPARE(value.toInt(), opt.defaultValue.toInt());
            } else if (opt.type == cli::ArgType::Bool) {
                QVERIFY2(value.isBool(), qPrintable(spec.name + ":" + opt.jsonKey));
                QCOMPARE(value.toBool(), opt.defaultValue == QLatin1String("true"));
            } else {
                QVERIFY2(value.isString(), qPrintable(spec.name + ":" + opt.jsonKey));
                QCOMPARE(value.toString(), opt.defaultValue);
            }
        }

        for (int o = 0; o < spec.options.size(); ++o) {
            const cli::OptionSpec &opt = spec.options.at(o);
            QStringList tokens;
            tokens << QString("--") + opt.name;
            if (!opt.shortName.isEmpty()) {
                tokens << QString("-") + opt.shortName;
            }
            if (!opt.negatedName.isEmpty()) {
                tokens << QString("--") + opt.negatedName;
            }

            for (int t = 0; t < tokens.size(); ++t) {
                const QString token = tokens.at(t);
                const QString ctx = QString("%1 %2").arg(spec.name, token);
                QString stringValue;
                if (opt.takesValue) {
                    stringValue = (opt.type == cli::ArgType::Int) ? QStringLiteral("42")
                                                                  : QStringLiteral("sample-value");
                }

                QStringList argv = base;
                argv << token;
                if (opt.takesValue) {
                    argv << stringValue;
                }

                cli::ParsedArgs parsed;
                QVERIFY2(cli::parseArgs(argv, parsed, error), qPrintable(ctx + ": " + error));
                QCOMPARE(parsed.command, spec.name);

                QJsonObject args;
                QVERIFY2(cli::buildRequestArgs(spec, parsed, args, error), qPrintable(ctx + ": " + error));
                QVERIFY2(cli::validateRequestArgs(spec, args, error), qPrintable(ctx + ": " + error));

                // JSON 往返后仍合法，确保线上格式一致
                const QJsonObject wire = QJsonDocument::fromJson(
                                                 QJsonDocument(args).toJson(QJsonDocument::Compact))
                                             .object();
                QVERIFY2(wire == args, qPrintable(ctx + ": wire mismatch"));
                QVERIFY2(cli::validateRequestArgs(spec, wire, error), qPrintable(ctx + ": wire " + error));

                if (!opt.jsonKey.isEmpty()) {
                    QVERIFY2(wire.contains(opt.jsonKey),
                             qPrintable(ctx + ": missing key " + opt.jsonKey));
                    const QJsonValue value = wire.value(opt.jsonKey);
                    if (opt.type == cli::ArgType::Int) {
                        QVERIFY2(value.isDouble(), qPrintable(ctx));
                        QCOMPARE(value.toInt(), stringValue.toInt());
                    } else if (opt.type == cli::ArgType::String) {
                        QVERIFY2(value.isString(), qPrintable(ctx));
                        QCOMPARE(value.toString(), stringValue);
                    } else if (opt.type == cli::ArgType::Bool) {
                        QVERIFY2(value.isBool(), qPrintable(ctx));
                        bool expected = opt.flagValue;
                        if (!opt.negatedName.isEmpty()) {
                            expected = (token != QString("--") + opt.negatedName);
                        }
                        QCOMPARE(value.toBool(), expected);
                    }
                } else if (!opt.forceJsonKey.isEmpty()) {
                    QVERIFY2(wire.contains(opt.forceJsonKey),
                             qPrintable(ctx + ": missing forced key " + opt.forceJsonKey));
                    const cli::OptionSpec *target = findOptionByJsonKey(spec, opt.forceJsonKey);
                    QVERIFY(target != nullptr);
                    const QJsonValue value = wire.value(opt.forceJsonKey);
                    if (target->type == cli::ArgType::Int) {
                        QVERIFY2(value.isDouble(), qPrintable(ctx));
                        QCOMPARE(value.toInt(), opt.forceJsonValue.toInt());
                    } else if (target->type == cli::ArgType::Bool) {
                        QVERIFY2(value.isBool(), qPrintable(ctx));
                        QCOMPARE(value.toBool(), opt.forceJsonValue == QLatin1String("true"));
                    } else {
                        QVERIFY2(value.isString(), qPrintable(ctx));
                        QCOMPARE(value.toString(), opt.forceJsonValue);
                    }
                }
            }

            if (opt.takesValue) {
                // 也验证 --opt=value 形式
                const QString ctx = QString("%1 --%2=77").arg(spec.name, opt.name);
                QStringList argv = base;
                argv << QString("--%1=77").arg(opt.name);

                cli::ParsedArgs parsed;
                QVERIFY2(cli::parseArgs(argv, parsed, error), qPrintable(ctx + ": " + error));
                QJsonObject args;
                QVERIFY2(cli::buildRequestArgs(spec, parsed, args, error), qPrintable(ctx + ": " + error));
                QVERIFY2(cli::validateRequestArgs(spec, args, error), qPrintable(ctx + ": " + error));
                QVERIFY2(args.contains(opt.jsonKey), qPrintable(ctx));
                if (opt.type == cli::ArgType::Int) {
                    QCOMPARE(args.value(opt.jsonKey).toInt(), 77);
                } else {
                    QCOMPARE(args.value(opt.jsonKey).toString(), QStringLiteral("77"));
                }
            }
        }
    }
}

void CliCommandsTest::usageGeneratedFromTable()
{
    const QString usage = cli::formatUsage();
    QVERIFY(!usage.isEmpty());
    QVERIFY(usage.contains(QString::fromUtf8("用法: qtscrcpy-cli")));
    QVERIFY(usage.contains(cli::kGlobalJsonOption));
    QVERIFY(usage.contains(cli::kGlobalHelpOption));
    QVERIFY(usage.contains(cli::kGlobalHelpShort));
    QVERIFY(usage.contains(cli::kGlobalVersionOption));
    QVERIFY(usage.contains(cli::kGlobalVersionShort));
    QVERIFY(usage.contains("5555")); // tcpip 默认端口来自位置参数声明

    const QVector<cli::CommandSpec> &table = cli::commands();
    for (int i = 0; i < table.size(); ++i) {
        const cli::CommandSpec &spec = table.at(i);
        QVERIFY2(usage.contains(spec.name), qPrintable("usage missing command: " + spec.name));
        QVERIFY2(usage.contains(spec.summary), qPrintable("usage missing summary: " + spec.name));
        for (int p = 0; p < spec.positionals.size(); ++p) {
            const cli::PositionalSpec &pos = spec.positionals.at(p);
            QVERIFY2(usage.contains(pos.name), qPrintable("usage missing positional: " + pos.name));
        }
        for (int o = 0; o < spec.options.size(); ++o) {
            const cli::OptionSpec &opt = spec.options.at(o);
            const QString longToken = QString("--") + opt.name;
            QVERIFY2(usage.contains(longToken), qPrintable("usage missing option: " + longToken));
            if (!opt.shortName.isEmpty()) {
                QVERIFY2(usage.contains(QString("-") + opt.shortName),
                         qPrintable("usage missing short option: " + opt.name));
            }
            if (!opt.negatedName.isEmpty()) {
                QVERIFY2(usage.contains(QString("--") + opt.negatedName),
                         qPrintable("usage missing negated option: " + opt.name));
            }
            if (!opt.description.isEmpty()) {
                QVERIFY2(usage.contains(opt.description),
                         qPrintable("usage missing description: " + opt.name));
            }
            if (opt.type != cli::ArgType::Bool && !opt.defaultValue.isEmpty()) {
                QVERIFY2(usage.contains(QString::fromUtf8("（默认 %1）").arg(opt.defaultValue)),
                         qPrintable("usage missing default: " + opt.name));
            }
        }
    }

    const QStringList levels = cli::levelNames();
    for (int i = 0; i < levels.size(); ++i) {
        QVERIFY2(usage.contains(levels.at(i)), qPrintable("usage missing level: " + levels.at(i)));
    }

    // usage 由 clicommands 生成，客户端 main 不再手写副本
    const QString mainSource = readCliSource("client/main.cpp");
    QVERIFY(mainSource.contains("cli::formatUsage"));
    QVERIFY(!mainSource.contains(QString::fromUtf8("用法: qtscrcpy-cli")));
    QVERIFY(!mainSource.contains(QString::fromUtf8("qtscrcpy-cli - QtScrcpy 命令行客户端")));
}

QTEST_GUILESS_MAIN(CliCommandsTest)

#include "tst_clicommands.moc"
