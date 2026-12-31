#include <QtTest/QtTest>

#include <QJsonArray>
#include <QJsonObject>
#include <QStringList>

#include "clicommands.h"
#include "clitesthelpers.h"

using namespace clitest;

class CliParsingTest : public QObject
{
    Q_OBJECT

private slots:
    void clientWireShapeMatchesLegacy();
    void missingAndTypedArgumentValidation();
    void unknownCommandsAndOptions();
    void rejectsUnknownAndCrossCommandArgs();
};

void CliParsingTest::clientWireShapeMatchesLegacy()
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

void CliParsingTest::missingAndTypedArgumentValidation()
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

void CliParsingTest::unknownCommandsAndOptions()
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

void CliParsingTest::rejectsUnknownAndCrossCommandArgs()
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

QTEST_GUILESS_MAIN(CliParsingTest)

#include "tst_cliparsing.moc"
