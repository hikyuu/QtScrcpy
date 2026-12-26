#include <QtTest/QtTest>

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSet>
#include <QStringList>

#include "clicommands.h"
#include "cliuiadapter.h"

namespace
{

QString compactJson(const QJsonObject &object)
{
    return QString::fromUtf8(QJsonDocument(object).toJson(QJsonDocument::Compact));
}

QString positionalSample(const cli::PositionalSpec &pos)
{
    switch (pos.type) {
    case cli::ArgType::Int:
        return QStringLiteral("42");
    case cli::ArgType::StringList:
        return QStringLiteral("shell");
    case cli::ArgType::String:
    default:
        return QStringLiteral("dev-sample");
    }
}

QStringList requiredPositionals(const cli::CommandSpec &spec)
{
    QStringList result;
    for (int i = 0; i < spec.positionals.size(); ++i) {
        const cli::PositionalSpec &pos = spec.positionals.at(i);
        if (!pos.required) {
            continue;
        }
        if (pos.variadic) {
            result << QStringLiteral("shell") << QStringLiteral("ls");
        } else {
            result << positionalSample(pos);
        }
    }
    return result;
}

const cli::OptionSpec *findOptionByJsonKey(const cli::CommandSpec &spec, const QString &jsonKey)
{
    for (int i = 0; i < spec.options.size(); ++i) {
        if (spec.options.at(i).jsonKey == jsonKey) {
            return &spec.options.at(i);
        }
    }
    return nullptr;
}

bool buildFromCli(const QStringList &argv, QJsonObject &args, QString &error)
{
    cli::ParsedArgs parsed;
    if (!cli::parseArgs(argv, parsed, error)) {
        return false;
    }
    const cli::CommandSpec *spec = cli::findCommand(parsed.command);
    if (!spec) {
        error = QString("unknown command: %1").arg(parsed.command);
        return false;
    }
    if (!cli::buildRequestArgs(*spec, parsed, args, error)) {
        return false;
    }
    return cli::validateRequestArgs(*spec, args, error);
}

bool expectRequestArgs(const QStringList &argv, const QJsonObject &expected, QString &message)
{
    QJsonObject actual;
    QString error;
    if (!buildFromCli(argv, actual, error)) {
        message = error;
        return false;
    }
    if (actual != expected) {
        message = QString("argv=[%1]\n actual=%2\n expect=%3")
                      .arg(argv.join(" "), compactJson(actual), compactJson(expected));
        return false;
    }
    return true;
}

bool expectMissingArgumentMessage(const QStringList &argv, const QString &expectedError, QString &message)
{
    cli::ParsedArgs parsed;
    QString error;
    if (!cli::parseArgs(argv, parsed, error)) {
        message = error;
        return false;
    }
    const cli::CommandSpec *spec = cli::findCommand(parsed.command);
    if (!spec) {
        message = QString("unknown command: %1").arg(parsed.command);
        return false;
    }
    QJsonObject args;
    if (cli::buildRequestArgs(*spec, parsed, args, error)) {
        message = "buildRequestArgs unexpectedly succeeded";
        return false;
    }
    if (error != expectedError) {
        message = error;
        return false;
    }
    return true;
}

class FakeUiAdapter : public CliUiAdapter
{
public:
    explicit FakeUiAdapter(const qsc::DeviceParams &base) : m_base(base), lastSerial() {}

    qsc::DeviceParams buildDeviceParams(const QString &serial) override
    {
        lastSerial = serial;
        qsc::DeviceParams params = m_base;
        params.serial = serial;
        return params;
    }

    QString lastSerial;

private:
    qsc::DeviceParams m_base;
};

} // namespace

class CliCommandsTest : public QObject
{
    Q_OBJECT

private slots:
    void tableIsWellFormed();
    void everyCommandOptionRoundTrips();
    void clientWireShapeMatchesLegacy();
    void missingAndTypedArgumentValidation();
    void unknownCommandsAndOptions();
    void rejectsUnknownAndCrossCommandArgs();
    void protocolVersionValidation();
    void defaultsComeFromTable();
    void logLevelVocabularyShared();
    void startOptionsAllBound();
    void usageGeneratedFromTable();
    void sourcesConsumeSharedTable();
    void startArgsApplyToFakeAdapter();
};

QString readCliSource(const QString &relativePath)
{
    QFile file(QString::fromUtf8(QSCRCPY_CLI_DIR) + "/" + relativePath);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return QString();
    }
    return QString::fromUtf8(file.readAll());
}

QString stripLineComments(const QString &source)
{
    QStringList lines = source.split('\n');
    for (int i = 0; i < lines.size(); ++i) {
        const int pos = lines.at(i).indexOf("//");
        if (pos >= 0) {
            lines[i] = lines.at(i).left(pos);
        }
    }
    return lines.join('\n');
}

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

void CliCommandsTest::clientWireShapeMatchesLegacy()
{
    QString msg;

    {
        QJsonObject expected;
        QVERIFY2(expectRequestArgs(QStringList() << "ping", expected, msg), qPrintable(msg));
        QVERIFY2(expectRequestArgs(QStringList() << "devices", expected, msg), qPrintable(msg));
        QVERIFY2(expectRequestArgs(QStringList() << "status", expected, msg), qPrintable(msg));
    }
    {
        QJsonObject expected;
        expected.insert("serial", "abc");
        QVERIFY2(expectRequestArgs(QStringList() << "status" << "abc", expected, msg), qPrintable(msg));
    }
    {
        QJsonObject expected;
        expected.insert("count", 200);
        QVERIFY2(expectRequestArgs(QStringList() << "log", expected, msg), qPrintable(msg));
    }
    {
        QJsonObject expected;
        expected.insert("count", 5);
        expected.insert("level", "warn");
        expected.insert("follow", true);
        QVERIFY2(expectRequestArgs(QStringList() << "log" << "-n" << "5" << "--level" << "warn" << "-f",
                                   expected, msg),
                 qPrintable(msg));
    }
    {
        QJsonObject expected;
        expected.insert("count", 50);
        QVERIFY2(expectRequestArgs(QStringList() << "log" << "--tail=50", expected, msg), qPrintable(msg));
    }
    {
        QJsonObject expected;
        expected.insert("count", 0);
        QVERIFY2(expectRequestArgs(QStringList() << "log" << "--file", expected, msg), qPrintable(msg));
    }
    {
        QJsonObject expected;
        expected.insert("count", 0);
        expected.insert("level", "error");
        expected.insert("follow", true);
        QVERIFY2(expectRequestArgs(QStringList() << "log" << "--file" << "-n" << "99" << "--level" << "error"
                                                 << "--follow",
                                   expected, msg),
                 qPrintable(msg));
    }
    {
        QJsonObject expected;
        expected.insert("serial", "s");
        expected.insert("timeout", 20);
        expected.insert("wait", true);
        QVERIFY2(expectRequestArgs(QStringList() << "start" << "s", expected, msg), qPrintable(msg));
    }
    {
        QJsonObject expected;
        expected.insert("serial", "s");
        expected.insert("maxSize", 720);
        expected.insert("bitRate", 3000000);
        expected.insert("maxFps", 60);
        expected.insert("lockVideoOrientation", 90);
        expected.insert("codecOptions", "profile=1");
        expected.insert("codecName", "OMX");
        expected.insert("pushFilePath", "/a/");
        expected.insert("serverRemotePath", "/b.jar");
        expected.insert("logLevel", "warn");
        expected.insert("recordPath", "D:/r");
        expected.insert("recordFileFormat", "mkv");
        expected.insert("gameScript", "foo.json");
        expected.insert("timeout", 5);
        expected.insert("wait", false);
        expected.insert("useReverse", true);
        expected.insert("closeScreen", false);
        expected.insert("stayAwake", true);
        expected.insert("display", false);
        expected.insert("recordFile", true);
        expected.insert("renderExpiredFrames", true);
        QVERIFY2(expectRequestArgs(QStringList() << "start" << "s" << "--max-size" << "720"
                                                 << "--bit-rate" << "3000000" << "--max-fps" << "60"
                                                 << "--lock-orientation" << "90" << "--codec-options"
                                                 << "profile=1" << "--codec-name" << "OMX"
                                                 << "--push-file-path" << "/a/" << "--server-remote-path"
                                                 << "/b.jar" << "--log-level" << "warn" << "--record-path"
                                                 << "D:/r" << "--record-format" << "mkv" << "--game-script"
                                                 << "foo.json" << "--timeout" << "5" << "--no-wait"
                                                 << "--reverse" << "--no-close-screen" << "--stay-awake"
                                                 << "--not-display" << "--record" << "--render-expired-frames",
                                   expected, msg),
                 qPrintable(msg));
    }
    {
        QJsonObject expected;
        expected.insert("serial", "d");
        expected.insert("timeout", 20);
        expected.insert("wait", true);
        expected.insert("useReverse", false);
        expected.insert("closeScreen", true);
        expected.insert("stayAwake", false);
        expected.insert("display", true);
        expected.insert("recordFile", false);
        expected.insert("renderExpiredFrames", false);
        QVERIFY2(expectRequestArgs(QStringList() << "start" << "d" << "--no-reverse" << "--display"
                                                 << "--no-record" << "--no-stay-awake" << "--close-screen"
                                                 << "--no-render-expired-frames",
                                   expected, msg),
                 qPrintable(msg));
    }
    {
        QJsonObject expected;
        expected.insert("serial", "d");
        expected.insert("maxSize", 1080);
        expected.insert("bitRate", 4000000);
        expected.insert("timeout", 20);
        expected.insert("wait", true);
        QVERIFY2(expectRequestArgs(QStringList() << "start" << "d" << "--max-size=1080" << "--bit-rate=4000000",
                                   expected, msg),
                 qPrintable(msg));
    }
    {
        QJsonObject expected;
        expected.insert("serial", "d");
        expected.insert("maxSize", 0);
        expected.insert("timeout", 20);
        expected.insert("wait", true);
        QVERIFY2(expectRequestArgs(QStringList() << "start" << "d" << "--max-size" << "abc", expected, msg),
                 qPrintable(msg));
    }
    {
        QJsonObject expected;
        expected.insert("serial", "s");
        QVERIFY2(expectRequestArgs(QStringList() << "stop" << "s", expected, msg), qPrintable(msg));
    }
    {
        QJsonObject expected;
        expected.insert("address", "192.168.31.66:5555");
        QVERIFY2(expectRequestArgs(QStringList() << "connect" << "192.168.31.66:5555", expected, msg),
                 qPrintable(msg));
        QVERIFY2(expectRequestArgs(QStringList() << "disconnect" << "192.168.31.66:5555", expected, msg),
                 qPrintable(msg));
    }
    {
        QJsonObject expected;
        QVERIFY2(expectRequestArgs(QStringList() << "disconnect", expected, msg), qPrintable(msg));
        QVERIFY2(expectRequestArgs(QStringList() << "tcpip", expected, msg), qPrintable(msg));
    }
    {
        QJsonObject expected;
        expected.insert("serial", "SER");
        QVERIFY2(expectRequestArgs(QStringList() << "tcpip" << "SER", expected, msg), qPrintable(msg));
        expected.insert("port", 5556);
        QVERIFY2(expectRequestArgs(QStringList() << "tcpip" << "SER" << "5556", expected, msg), qPrintable(msg));
    }
    {
        QJsonObject expected;
        QJsonArray adbArgs;
        adbArgs.append("shell");
        adbArgs.append("input");
        adbArgs.append("keyevent");
        adbArgs.append("3");
        expected.insert("serial", "XYZ");
        expected.insert("args", adbArgs);
        QVERIFY2(expectRequestArgs(QStringList() << "adb" << "--serial" << "XYZ" << "--" << "shell"
                                                 << "input" << "keyevent" << "3",
                                   expected, msg),
                 qPrintable(msg));
    }
    {
        QJsonObject expected;
        QJsonArray adbArgs;
        adbArgs.append("shell");
        adbArgs.append("ls");
        expected.insert("args", adbArgs);
        QVERIFY2(expectRequestArgs(QStringList() << "adb" << "--" << "shell" << "ls", expected, msg),
                 qPrintable(msg));
        QVERIFY2(expectRequestArgs(QStringList() << "adb" << "shell" << "ls", expected, msg), qPrintable(msg));
    }

    // 全局选项 --json 放命令前后都生效
    cli::ParsedArgs parsed;
    QString error;
    QVERIFY2(cli::parseArgs(QStringList() << "--json" << "devices", parsed, error), qPrintable(error));
    QVERIFY(parsed.json);
    QCOMPARE(parsed.command, QString("devices"));
    QVERIFY2(cli::parseArgs(QStringList() << "devices" << "--json", parsed, error), qPrintable(error));
    QVERIFY(parsed.json);
    QCOMPARE(parsed.command, QString("devices"));
}

void CliCommandsTest::missingAndTypedArgumentValidation()
{
    QString msg;
    QVERIFY2(expectMissingArgumentMessage(QStringList() << "start", QString::fromUtf8("start 需要指定设备序列号"),
                                          msg),
             qPrintable(msg));
    QVERIFY2(expectMissingArgumentMessage(QStringList() << "stop", QString::fromUtf8("stop 需要指定设备序列号"),
                                          msg),
             qPrintable(msg));
    QVERIFY2(expectMissingArgumentMessage(QStringList() << "connect",
                                          QString::fromUtf8("connect 需要指定设备地址，例如 192.168.31.66:5555"), msg),
             qPrintable(msg));
    QVERIFY2(expectMissingArgumentMessage(QStringList() << "adb",
                                          QString::fromUtf8("adb 需要指定要透传的参数，例如 qtscrcpy-cli adb -- shell ls"),
                                          msg),
             qPrintable(msg));

    // 表中所有必填位置参数：客户端构建失败，服务端校验报 missing argument
    const QVector<cli::CommandSpec> &table = cli::commands();
    for (int i = 0; i < table.size(); ++i) {
        const cli::CommandSpec &spec = table.at(i);
        bool hasRequired = false;
        for (int p = 0; p < spec.positionals.size(); ++p) {
            if (spec.positionals.at(p).required) {
                hasRequired = true;
            }
        }
        if (!hasRequired) {
            continue;
        }

        cli::ParsedArgs parsed;
        parsed.command = spec.name;
        QJsonObject args;
        QString error;
        QVERIFY2(!cli::buildRequestArgs(spec, parsed, args, error), qPrintable(spec.name));
        QVERIFY2(!error.isEmpty(), qPrintable(spec.name));

        QVERIFY2(!cli::validateRequestArgs(spec, QJsonObject(), error), qPrintable(spec.name));
        QVERIFY2(error.startsWith("missing argument: "), qPrintable(spec.name + ": " + error));
    }

    const cli::CommandSpec *start = cli::findCommand("start");
    const cli::CommandSpec *log = cli::findCommand("log");
    const cli::CommandSpec *adb = cli::findCommand("adb");
    const cli::CommandSpec *status = cli::findCommand("status");
    const cli::CommandSpec *tcpip = cli::findCommand("tcpip");
    QVERIFY(start && log && adb && status && tcpip);

    QString error;
    {
        QJsonObject args;
        args.insert("serial", "   ");
        QVERIFY(!cli::validateRequestArgs(*start, args, error));
        QCOMPARE(error, QString("missing argument: serial"));
    }
    {
        QJsonObject args;
        args.insert("serial", "dev");
        args.insert("maxSize", QString("720"));
        QVERIFY(!cli::validateRequestArgs(*start, args, error));
        QCOMPARE(error, QString("invalid argument type: maxSize"));
    }
    {
        QJsonObject args;
        args.insert("serial", "dev");
        args.insert("timeout", QString("20"));
        QVERIFY(!cli::validateRequestArgs(*start, args, error));
        QCOMPARE(error, QString("invalid argument type: timeout"));
    }
    {
        QJsonObject args;
        args.insert("serial", "dev");
        args.insert("closeScreen", 1);
        QVERIFY(!cli::validateRequestArgs(*start, args, error));
        QCOMPARE(error, QString("invalid argument type: closeScreen"));
    }
    {
        QJsonObject args;
        args.insert("serial", "dev");
        args.insert("wait", "true");
        QVERIFY(!cli::validateRequestArgs(*start, args, error));
        QCOMPARE(error, QString("invalid argument type: wait"));
    }
    {
        QJsonObject args;
        args.insert("count", QString("200"));
        QVERIFY(!cli::validateRequestArgs(*log, args, error));
        QCOMPARE(error, QString("invalid argument type: count"));
    }
    {
        QJsonObject args;
        args.insert("level", 3);
        QVERIFY(!cli::validateRequestArgs(*log, args, error));
        QCOMPARE(error, QString("invalid argument type: level"));
    }
    {
        QJsonObject args;
        args.insert("follow", "yes");
        QVERIFY(!cli::validateRequestArgs(*log, args, error));
        QCOMPARE(error, QString("invalid argument type: follow"));
    }
    {
        QJsonObject args;
        args.insert("args", "shell ls");
        QVERIFY(!cli::validateRequestArgs(*adb, args, error));
        QCOMPARE(error, QString("invalid argument type: args"));
    }
    {
        QJsonObject args;
        QJsonArray list;
        list.append("shell");
        list.append(3);
        args.insert("args", list);
        QVERIFY(!cli::validateRequestArgs(*adb, args, error));
        QCOMPARE(error, QString("invalid argument type: args"));
    }
    {
        QJsonObject args;
        args.insert("args", QJsonArray());
        QVERIFY(!cli::validateRequestArgs(*adb, args, error));
        QCOMPARE(error, QString("missing argument: args"));
    }
    {
        QJsonObject args;
        args.insert("serial", 123);
        QVERIFY(!cli::validateRequestArgs(*status, args, error));
        QCOMPARE(error, QString("invalid argument type: serial"));
    }
    {
        QJsonObject args;
        args.insert("port", QString("5556"));
        QVERIFY(!cli::validateRequestArgs(*tcpip, args, error));
        QCOMPARE(error, QString("invalid argument type: port"));
    }
}

void CliCommandsTest::unknownCommandsAndOptions()
{
    QVERIFY(cli::findCommand(QString()) == nullptr);
    QVERIFY(cli::findCommand("bogus") == nullptr);

    cli::ParsedArgs parsed;
    QString error;
    QVERIFY(cli::parseArgs(QStringList() << "bogus", parsed, error));
    QCOMPARE(parsed.command, QString("bogus"));
    QVERIFY(cli::findCommand(parsed.command) == nullptr);

    // 未知选项
    QVERIFY(!cli::parseArgs(QStringList() << "--bogus" << "devices", parsed, error));
    QCOMPARE(error, QString("unknown option before command: --bogus"));
    QVERIFY(!cli::parseArgs(QStringList() << "devices" << "--bogus", parsed, error));
    QCOMPARE(error, QString("unknown option: --bogus"));
    QVERIFY(!cli::parseArgs(QStringList() << "start" << "dev" << "--bogus", parsed, error));
    QCOMPARE(error, QString("unknown option: --bogus"));
    QVERIFY(!cli::parseArgs(QStringList() << "-z" << "devices", parsed, error));
    QCOMPARE(error, QString("unknown option: -z"));
    QVERIFY(!cli::parseArgs(QStringList() << "devices" << "-z", parsed, error));
    QCOMPARE(error, QString("unknown option: -z"));
    // 文档约定：-h/--help 接在命令后无效
    QVERIFY(!cli::parseArgs(QStringList() << "devices" << "--help", parsed, error));
    QCOMPARE(error, QString("unknown option: --help"));

    // 缺少选项值
    QVERIFY(!cli::parseArgs(QStringList() << "log" << "--tail", parsed, error));
    QCOMPARE(error, QString("option requires a value: --tail"));
    QVERIFY(!cli::parseArgs(QStringList() << "log" << "-n", parsed, error));
    QCOMPARE(error, QString("option requires a value: -n"));
    QVERIFY(!cli::parseArgs(QStringList() << "start" << "dev" << "--max-size", parsed, error));
    QCOMPARE(error, QString("option requires a value: --max-size"));

    // --help / --version 及其短选项
    QVERIFY(cli::parseArgs(QStringList() << "--help", parsed, error));
    QCOMPARE(parsed.command, QString("help"));
    const cli::CommandSpec *helpSpec = cli::findCommand(parsed.command);
    QVERIFY(helpSpec && cli::Handler::Help == helpSpec->handler);
    QVERIFY(cli::parseArgs(QStringList() << "-h", parsed, error));
    QCOMPARE(parsed.command, QString("help"));
    QVERIFY(cli::parseArgs(QStringList() << "--version", parsed, error));
    QCOMPARE(parsed.command, QString("version"));
    const cli::CommandSpec *versionSpec = cli::findCommand(parsed.command);
    QVERIFY(versionSpec && cli::Handler::Version == versionSpec->handler);
    QVERIFY(cli::parseArgs(QStringList() << "-v", parsed, error));
    QCOMPARE(parsed.command, QString("version"));
}

void CliCommandsTest::rejectsUnknownAndCrossCommandArgs()
{
    cli::ParsedArgs parsed;
    QString error;

    // 选项查找限定在当前命令内：其它命令的选项必须报错
    QVERIFY(!cli::parseArgs(QStringList() << "ping" << "--follow", parsed, error));
    QCOMPARE(error, QString("unknown option: --follow"));
    QVERIFY(!cli::parseArgs(QStringList() << "devices" << "-f", parsed, error));
    QCOMPARE(error, QString("unknown option: -f"));
    QVERIFY(!cli::parseArgs(QStringList() << "log" << "--max-size" << "720", parsed, error));
    QCOMPARE(error, QString("unknown option: --max-size"));
    QVERIFY(!cli::parseArgs(QStringList() << "start" << "dev" << "--tail" << "5", parsed, error));
    QCOMPARE(error, QString("unknown option: --tail"));
    QVERIFY(!cli::parseArgs(QStringList() << "status" << "--serial" << "dev", parsed, error));
    QCOMPARE(error, QString("unknown option: --serial"));
    QVERIFY(!cli::parseArgs(QStringList() << "stop" << "dev" << "--no-wait", parsed, error));
    QCOMPARE(error, QString("unknown option: --no-wait"));

    // 全局 --json 仍在命令前后都可用
    QVERIFY2(cli::parseArgs(QStringList() << "ping" << "--json", parsed, error), qPrintable(error));
    QVERIFY(parsed.json);
    QVERIFY2(cli::parseArgs(QStringList() << "--json" << "ping", parsed, error), qPrintable(error));
    QVERIFY(parsed.json);

    const cli::CommandSpec *ping = cli::findCommand("ping");
    const cli::CommandSpec *log = cli::findCommand("log");
    const cli::CommandSpec *start = cli::findCommand("start");
    const cli::CommandSpec *status = cli::findCommand("status");
    QVERIFY(ping && log && start && status);

    // 服务端拒绝未知键与不属于当前命令的选项
    {
        QJsonObject args;
        args.insert("follow", true);
        QVERIFY(!cli::validateRequestArgs(*ping, args, error));
        QCOMPARE(error, QString("unknown argument: follow"));
    }
    {
        QJsonObject args;
        args.insert("bogus", 1);
        QVERIFY(!cli::validateRequestArgs(*ping, args, error));
        QCOMPARE(error, QString("unknown argument: bogus"));
    }
    {
        QJsonObject args;
        args.insert("count", 200);
        args.insert("serial", "dev");
        QVERIFY(!cli::validateRequestArgs(*log, args, error));
        QCOMPARE(error, QString("unknown argument: serial"));
    }
    {
        QJsonObject args;
        args.insert("serial", "dev");
        args.insert("follow", true);
        QVERIFY(!cli::validateRequestArgs(*start, args, error));
        QCOMPARE(error, QString("unknown argument: follow"));
    }
    {
        QJsonObject args;
        args.insert("maxSize", 720);
        QVERIFY(!cli::validateRequestArgs(*status, args, error));
        QCOMPARE(error, QString("unknown argument: maxSize"));
    }

    // 选项查找 API 也只在给定命令内查找
    QVERIFY(cli::findOption(*ping, "--follow") == nullptr);
    QVERIFY(cli::findOption(*ping, "-f") == nullptr);
    QVERIFY(cli::findOption(*log, "--follow") != nullptr);
    QVERIFY(cli::findOption(*log, "-f") != nullptr);
    QVERIFY(cli::findOption(*start, "--max-size") != nullptr);
    QVERIFY(cli::findOption(*start, "--no-reverse") != nullptr);
    QVERIFY(cli::findOption(*log, "--max-size") == nullptr);
    QVERIFY(cli::findOption(*start, "--tail") == nullptr);
}

void CliCommandsTest::protocolVersionValidation()
{
    QJsonObject request;
    QString error;
    request.insert(cli::key::Version, cli::kProtocolVersion);
    request.insert(cli::key::Cmd, "ping");
    QVERIFY2(cli::validateProtocolVersion(request, error), qPrintable(error));
    QVERIFY(error.isEmpty());

    QJsonObject missing;
    QVERIFY(!cli::validateProtocolVersion(missing, error));
    QCOMPARE(error, QString("missing protocol version"));

    QJsonObject wrongType;
    wrongType.insert(cli::key::Version, QString("1"));
    QVERIFY(!cli::validateProtocolVersion(wrongType, error));
    QCOMPARE(error, QString("invalid protocol version"));

    QJsonObject mismatch;
    mismatch.insert(cli::key::Version, cli::kProtocolVersion + 1);
    QVERIFY(!cli::validateProtocolVersion(mismatch, error));
    QCOMPARE(error, QString("protocol version mismatch: client %1, server %2")
                        .arg(cli::kProtocolVersion + 1)
                        .arg(cli::kProtocolVersion));

    // 服务端必须校验版本；客户端与服务端都引用同一份协议常量
    const QString serverSource = readCliSource("cliserver.cpp");
    const QString commandsHeader = readCliSource("clicommands.h");
    const QString mainSource = readCliSource("client/main.cpp");
    QVERIFY(serverSource.contains("cli::validateProtocolVersion"));
    QVERIFY(commandsHeader.contains("kProtocolVersion"));
    QVERIFY(commandsHeader.contains("kRequestTimeoutMs"));
    QVERIFY(commandsHeader.contains("kEventLog"));
    QVERIFY(mainSource.contains("cli::kProtocolVersion"));
    QVERIFY(mainSource.contains("cli::kEventLog"));
}

void CliCommandsTest::defaultsComeFromTable()
{
    const cli::CommandSpec *log = cli::findCommand("log");
    const cli::CommandSpec *start = cli::findCommand("start");
    const cli::CommandSpec *tcpip = cli::findCommand("tcpip");
    QVERIFY(log && start && tcpip);

    QCOMPARE(cli::declaredDefault(*log, cli::key::Count), QString("200"));
    QCOMPARE(cli::declaredDefault(*start, cli::key::Timeout), QString("20"));
    QCOMPARE(cli::declaredDefault(*start, cli::key::Wait), QString("true"));
    QCOMPARE(cli::declaredDefault(*tcpip, cli::key::Port), QString("5555"));

    {
        QJsonObject empty;
        QCOMPARE(cli::intArg(*log, empty, cli::key::Count), 200);
        QCOMPARE(cli::intArg(*start, empty, cli::key::Timeout), 20);
        QVERIFY(cli::boolArg(*start, empty, cli::key::Wait));
        QCOMPARE(cli::intArg(*tcpip, empty, cli::key::Port), 5555);
        QCOMPARE(cli::stringArg(*log, empty, cli::key::Level), QString());
    }
    {
        QJsonObject args;
        args.insert(cli::key::Count, 5);
        args.insert(cli::key::Timeout, 7);
        args.insert(cli::key::Wait, false);
        args.insert(cli::key::Port, 5556);
        args.insert(cli::key::Level, QString("warn"));
        QCOMPARE(cli::intArg(*log, args, cli::key::Count), 5);
        QCOMPARE(cli::intArg(*start, args, cli::key::Timeout), 7);
        QVERIFY(!cli::boolArg(*start, args, cli::key::Wait));
        QCOMPARE(cli::intArg(*tcpip, args, cli::key::Port), 5556);
        QCOMPARE(cli::stringArg(*log, args, cli::key::Level), QString("warn"));
    }

    // client / controller 不再各自复制默认值，统一走命令表读取
    const QString controllerSource = stripLineComments(readCliSource("clicontroller.cpp"));
    const QString mainSource = readCliSource("client/main.cpp");
    const int mainIndex = mainSource.indexOf("int main(");
    QVERIFY(mainIndex >= 0);
    const QString mainBody = stripLineComments(mainSource.mid(mainIndex));

    QVERIFY(controllerSource.contains("cli::intArg"));
    QVERIFY(controllerSource.contains("cli::boolArg"));
    QVERIFY(!controllerSource.contains("toInt(200)"));
    QVERIFY(!controllerSource.contains("toInt(20)"));
    QVERIFY(!controllerSource.contains("toInt(5555)"));
    QVERIFY(!controllerSource.contains("toBool(true)"));
    QVERIFY(mainBody.contains("cli::intArg"));
    QVERIFY(mainBody.contains("cli::boolArg"));
    QVERIFY(!mainBody.contains("toInt(20)"));
    QVERIFY(!mainBody.contains("toBool(true)"));
}

void CliCommandsTest::logLevelVocabularyShared()
{
    const QStringList expected = QStringList() << "debug" << "info" << "warn" << "error" << "fatal";
    const QStringList names = cli::levelNames();
    QCOMPARE(names.size(), expected.size());
    for (int i = 0; i < expected.size(); ++i) {
        QCOMPARE(names.at(i), expected.at(i));
        QCOMPARE(cli::levelWeight(expected.at(i)), i);
    }
    QCOMPARE(cli::levelWeight("bogus"), 1); // 未知级别按 info 处理
    QCOMPARE(cli::levelWeight(QString()), 1);

    QCOMPARE(cli::levelFromQtMsgType(0), QString(cli::level::Debug));
    QCOMPARE(cli::levelFromQtMsgType(1), QString(cli::level::Warn));
    QCOMPARE(cli::levelFromQtMsgType(2), QString(cli::level::Error));
    QCOMPARE(cli::levelFromQtMsgType(3), QString(cli::level::Fatal));
    QCOMPARE(cli::levelFromQtMsgType(4), QString(cli::level::Info));
    QCOMPARE(cli::levelFromQtMsgType(99), QString(cli::level::Info));

    // LogBus 直接复用 clicommands 的级别词表，不再维护第二份字面量
    const QString logbusSource = stripLineComments(readCliSource("logbus.cpp"));
    QVERIFY(logbusSource.contains("cli::levelWeight"));
    QVERIFY(logbusSource.contains("cli::level::Warn"));
    QVERIFY(!logbusSource.contains("\"debug\""));
    QVERIFY(!logbusSource.contains("\"fatal\""));

    // clidef.h 只保留兼容包装，协议常量与级别词已在 clicommands
    const QString defSource = stripLineComments(readCliSource("clidef.h"));
    QVERIFY(defSource.contains("levelFromQtMsgType"));
    QVERIFY(!defSource.contains("const int kProtocolVersion"));
    QVERIFY(!defSource.contains("\"debug\""));
    QVERIFY(!defSource.contains("\"fatal\""));
}

void CliCommandsTest::startOptionsAllBound()
{
    const cli::CommandSpec *start = cli::findCommand("start");
    QVERIFY(start);

    int controlCount = 0;
    int deviceCount = 0;
    for (int i = 0; i < start->options.size(); ++i) {
        const cli::OptionSpec &opt = start->options.at(i);
        QVERIFY2(opt.startBinding != cli::StartBinding::Unset,
                 qPrintable("start option without binding: " + opt.name));
        if (cli::StartBinding::Control == opt.startBinding) {
            ++controlCount;
        } else {
            ++deviceCount;
        }
    }
    QCOMPARE(controlCount, 2); // timeout / no-wait 只由服务端流程消费
    QCOMPARE(deviceCount, 18); // 其余 18 项映射到 DeviceParams

    using namespace cli;
    qsc::DeviceParams base;
    base.maxSize = 1080;
    base.bitRate = 8000000;
    base.maxFps = 30;
    base.useReverse = true;
    base.closeScreen = true;
    base.stayAwake = false;
    base.display = false;
    base.recordFile = false;
    base.recordPath = "base/";
    base.gameScript = "base.json";
    base.lockVideoOrientation = 90;
    base.recordFileFormat = "mkv";
    base.renderExpiredFrames = true;
    base.codecOptions = "profile=1";
    base.codecName = "base-codec";
    base.pushFilePath = "/base/";
    base.serverRemotePath = "/base.jar";
    base.logLevel = "info";

    QJsonObject args;
    args.insert(key::Serial, "dev");
    args.insert(key::MaxSize, 720);
    args.insert(key::BitRate, 3000000);
    args.insert(key::MaxFps, 60);
    args.insert(key::UseReverse, false);
    args.insert(key::CloseScreen, false);
    args.insert(key::StayAwake, true);
    args.insert(key::Display, true);
    args.insert(key::RecordFile, true);
    args.insert(key::RecordPath, "D:/rec");
    args.insert(key::GameScript, "cli.json");
    args.insert(key::LockVideoOrientation, 180);
    args.insert(key::RecordFileFormat, "mp4");
    args.insert(key::RenderExpiredFrames, false);
    args.insert(key::CodecOptions, "profile=2");
    args.insert(key::CodecName, "cli-codec");
    args.insert(key::PushFilePath, "/cli/");
    args.insert(key::ServerRemotePath, "/cli.jar");
    args.insert(key::LogLevel, "debug");
    args.insert(key::Timeout, 5);
    args.insert(key::Wait, false);

    qsc::DeviceParams params = base;
    params.serial = "dev";
    QString error;
    QVERIFY2(cli::applyStartArgs(*start, args, params, &error), qPrintable(error));
    QCOMPARE(static_cast<int>(params.maxSize), 720);
    QCOMPARE(params.bitRate, static_cast<quint32>(3000000));
    QCOMPARE(params.maxFps, static_cast<quint32>(60));
    QVERIFY(!params.useReverse);
    QVERIFY(!params.closeScreen);
    QVERIFY(params.stayAwake);
    QVERIFY(params.display);
    QVERIFY(params.recordFile);
    QCOMPARE(params.recordPath, QString("D:/rec"));
    QCOMPARE(params.gameScript, QString("cli.json"));
    QCOMPARE(params.lockVideoOrientation, 180);
    QCOMPARE(params.recordFileFormat, QString("mp4"));
    QVERIFY(!params.renderExpiredFrames);
    QCOMPARE(params.codecOptions, QString("profile=2"));
    QCOMPARE(params.codecName, QString("cli-codec"));
    QCOMPARE(params.pushFilePath, QString("/cli/"));
    QCOMPARE(params.serverRemotePath, QString("/cli.jar"));
    QCOMPARE(params.logLevel, QString("debug"));

    // 旧的两参数调用仍可用（按 Handler::Start 找到同一张表）
    qsc::DeviceParams legacy = base;
    legacy.serial = "dev";
    QVERIFY2(cli::applyStartArgs(args, legacy), qPrintable("legacy applyStartArgs failed"));
    QCOMPARE(static_cast<int>(legacy.maxSize), 720);
    QCOMPARE(legacy.logLevel, QString("debug"));

    // 逐个选项单独应用都必须成功，保证没有漏 switch 分支被静默丢弃
    for (int i = 0; i < start->options.size(); ++i) {
        const cli::OptionSpec &opt = start->options.at(i);
        if (opt.jsonKey.isEmpty()) {
            continue;
        }
        QJsonObject single;
        single.insert(opt.jsonKey, args.value(opt.jsonKey));
        qsc::DeviceParams one = base;
        one.serial = "dev";
        QString singleError;
        QVERIFY2(cli::applyStartArgs(*start, single, one, &singleError),
                 qPrintable(opt.name + ": " + singleError));
    }

    // 新增 start 选项若未归类，applyStartArgs 必须报错而不是静默丢弃
    cli::CommandSpec copied = *start;
    cli::OptionSpec unbound;
    unbound.name = "mystery";
    unbound.jsonKey = "mystery";
    unbound.type = cli::ArgType::String;
    unbound.takesValue = true;
    copied.options.append(unbound);
    QJsonObject badArgs;
    badArgs.insert("mystery", QString("x"));
    qsc::DeviceParams badParams = base;
    badParams.serial = "dev";
    QString badError;
    QVERIFY(!cli::applyStartArgs(copied, badArgs, badParams, &badError));
    QVERIFY2(badError.contains("mystery"), qPrintable(badError));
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

void CliCommandsTest::sourcesConsumeSharedTable()
{
    const QString mainSource = readCliSource("client/main.cpp");
    const QString controllerSource = readCliSource("clicontroller.cpp");
    const QString controllerHeader = readCliSource("clicontroller.h");
    QVERIFY(!mainSource.isEmpty());
    QVERIFY(!controllerSource.isEmpty());
    QVERIFY(!controllerHeader.isEmpty());

    // 客户端 / 服务端都必须走明细表，而不是各自维护一份字面量
    QVERIFY(mainSource.contains("cli::parseArgs"));
    QVERIFY(mainSource.contains("cli::buildRequestArgs"));
    QVERIFY(mainSource.contains("cli::findCommand"));
    QVERIFY(controllerSource.contains("cli::findCommand"));
    QVERIFY(controllerSource.contains("cli::validateRequestArgs"));
    QVERIFY(controllerSource.contains("cli::applyStartArgs"));

    // 服务端不再依赖具体 Dialog（只依赖 CliUiAdapter 接口）
    QVERIFY(!controllerHeader.contains("Dialog"));
    QVERIFY(!controllerSource.contains("Dialog"));
    QVERIFY(!controllerSource.contains("ui/dialog.h"));

    // 客户端 main() 与控制器源码里不能再出现明细表中的选项 token（忽略注释）
    const int mainIndex = mainSource.indexOf("int main(");
    QVERIFY(mainIndex >= 0);
    const QString mainBody = stripLineComments(mainSource.mid(mainIndex));
    const QString controllerCode = stripLineComments(controllerSource);

    const QVector<cli::CommandSpec> &table = cli::commands();
    for (int i = 0; i < table.size(); ++i) {
        const cli::CommandSpec &spec = table.at(i);
        // 客户端 main() 不再按命令名字面量比较；服务端也不按命令名字面量分发
        QVERIFY2(!mainBody.contains(QString("\"%1\"").arg(spec.name)),
                 qPrintable("client main still has command literal: " + spec.name));

        for (int p = 0; p < spec.positionals.size(); ++p) {
            const cli::PositionalSpec &pos = spec.positionals.at(p);
            QVERIFY2(!mainBody.contains(QString("\"%1\"").arg(pos.jsonKey)),
                     qPrintable("client main still has json key literal: " + pos.jsonKey));
        }

        for (int o = 0; o < spec.options.size(); ++o) {
            const cli::OptionSpec &opt = spec.options.at(o);
            const QString longToken = QString("--") + opt.name;
            QVERIFY2(!mainBody.contains(longToken),
                     qPrintable("client main still has option literal: " + longToken));
            QVERIFY2(!controllerCode.contains(longToken),
                     qPrintable("controller still has option literal: " + longToken));
            if (!opt.jsonKey.isEmpty()) {
                const QString quotedKey = QString("\"%1\"").arg(opt.jsonKey);
                QVERIFY2(!mainBody.contains(quotedKey),
                         qPrintable("client main still has json key literal: " + opt.jsonKey));
                QVERIFY2(!controllerCode.contains(quotedKey),
                         qPrintable("controller still has json key literal: " + opt.jsonKey));
            }
            if (!opt.negatedName.isEmpty()) {
                const QString negatedToken = QString("--") + opt.negatedName;
                QVERIFY2(!mainBody.contains(negatedToken),
                         qPrintable("client main still has option literal: " + negatedToken));
            }
        }
    }
}

void CliCommandsTest::startArgsApplyToFakeAdapter()
{
    cli::ParsedArgs parsed;
    QString error;
    QVERIFY(cli::parseArgs(QStringList() << "start" << "dev-1" << "--max-size" << "720" << "--no-reverse"
                                         << "--display" << "--record" << "--record-path" << "D:/rec"
                                         << "--codec-name" << "cli-codec",
                           parsed, error));
    const cli::CommandSpec *spec = cli::findCommand("start");
    QVERIFY(spec);
    QJsonObject args;
    QVERIFY(cli::buildRequestArgs(*spec, parsed, args, error));
    QVERIFY(cli::validateRequestArgs(*spec, args, error));

    qsc::DeviceParams base;
    base.maxSize = 1080;
    base.bitRate = 8000000;
    base.maxFps = 30;
    base.useReverse = true;
    base.closeScreen = true;
    base.stayAwake = false;
    base.display = false;
    base.recordFile = false;
    base.recordPath = "base/";
    base.recordFileFormat = "mkv";
    base.gameScript = "base.json";
    base.lockVideoOrientation = 90;
    base.renderExpiredFrames = true;
    base.codecOptions = "profile=1";
    base.codecName = "base-codec";
    base.pushFilePath = "/base/";
    base.serverRemotePath = "/base.jar";
    base.logLevel = "info";

    FakeUiAdapter ui(base);
    qsc::DeviceParams params = ui.buildDeviceParams("dev-1");
    QCOMPARE(ui.lastSerial, QString("dev-1"));
    QCOMPARE(params.serial, QString("dev-1"));
    QCOMPARE(static_cast<int>(params.maxSize), 1080);

    cli::applyStartArgs(args, params);
    QCOMPARE(static_cast<int>(params.maxSize), 720);
    QVERIFY(!params.useReverse);
    QVERIFY(params.display);
    QVERIFY(params.recordFile);
    QCOMPARE(params.recordPath, QString("D:/rec"));
    QCOMPARE(params.codecName, QString("cli-codec"));
    // CLI 未指定的项沿用基准值
    QCOMPARE(params.bitRate, static_cast<quint32>(8000000));
    QCOMPARE(params.maxFps, static_cast<quint32>(30));
    QVERIFY(params.closeScreen);
    QVERIFY(!params.stayAwake);
    QCOMPARE(params.recordFileFormat, QString("mkv"));
    QCOMPARE(params.gameScript, QString("base.json"));
    QCOMPARE(params.lockVideoOrientation, 90);
    QVERIFY(params.renderExpiredFrames);
    QCOMPARE(params.codecOptions, QString("profile=1"));
    QCOMPARE(params.pushFilePath, QString("/base/"));
    QCOMPARE(params.serverRemotePath, QString("/base.jar"));
    QCOMPARE(params.logLevel, QString("info"));

    // 什么都不传时完全沿用基准值
    cli::ParsedArgs bare;
    QVERIFY(cli::parseArgs(QStringList() << "start" << "dev-2", bare, error));
    QJsonObject bareArgs;
    QVERIFY(cli::buildRequestArgs(*spec, bare, bareArgs, error));
    QVERIFY(cli::validateRequestArgs(*spec, bareArgs, error));
    qsc::DeviceParams preserved = ui.buildDeviceParams("dev-2");
    cli::applyStartArgs(bareArgs, preserved);
    QCOMPARE(preserved.serial, QString("dev-2"));
    QCOMPARE(static_cast<int>(preserved.maxSize), 1080);
    QCOMPARE(preserved.bitRate, static_cast<quint32>(8000000));
    QVERIFY(preserved.useReverse);
    QCOMPARE(preserved.codecName, QString("base-codec"));

    // 负数 maxSize 与旧服务端一致，钳到 0
    cli::ParsedArgs negative;
    QVERIFY(cli::parseArgs(QStringList() << "start" << "dev-3" << "--max-size" << "-5", negative, error));
    QJsonObject negativeArgs;
    QVERIFY(cli::buildRequestArgs(*spec, negative, negativeArgs, error));
    QVERIFY(cli::validateRequestArgs(*spec, negativeArgs, error));
    qsc::DeviceParams clamped = base;
    clamped.serial = "dev-3";
    cli::applyStartArgs(negativeArgs, clamped);
    QCOMPARE(static_cast<int>(clamped.maxSize), 0);
}

QTEST_GUILESS_MAIN(CliCommandsTest)

#include "tst_clicommands.moc"
