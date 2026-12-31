#include <QtTest/QtTest>

#include <QJsonObject>
#include <QString>
#include <QStringList>

#include "clicommands.h"
#include "clitesthelpers.h"

using namespace clitest;

class CliStartArgsTest : public QObject
{
    Q_OBJECT

private slots:
    void startOptionsAllBound();
    void startArgsApplyToFakeAdapter();
};

void CliStartArgsTest::startOptionsAllBound()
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

void CliStartArgsTest::startArgsApplyToFakeAdapter()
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

QTEST_GUILESS_MAIN(CliStartArgsTest)

#include "tst_clistartargs.moc"
