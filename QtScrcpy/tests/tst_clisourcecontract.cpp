#include <QtTest/QtTest>

#include <QJsonObject>
#include <QString>
#include <QStringList>

#include "clicommands.h"
#include "clitesthelpers.h"

using namespace clitest;

class CliSourceContractTest : public QObject
{
    Q_OBJECT

private slots:
    void protocolVersionValidation();
    void defaultsComeFromTable();
    void logLevelVocabularyShared();
    void sourcesConsumeSharedTable();
};

void CliSourceContractTest::protocolVersionValidation()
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

void CliSourceContractTest::defaultsComeFromTable()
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

void CliSourceContractTest::logLevelVocabularyShared()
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

void CliSourceContractTest::sourcesConsumeSharedTable()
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

QTEST_GUILESS_MAIN(CliSourceContractTest)

#include "tst_clisourcecontract.moc"
