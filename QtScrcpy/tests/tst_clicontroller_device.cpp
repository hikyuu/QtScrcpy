#include <QtTest/QtTest>

#include <QJsonArray>
#include <QJsonObject>
#include <QMap>
#include <QPair>
#include <QSet>
#include <QSize>
#include <QStringList>
#include <QVector>

#include "clicommands.h"
#include "clicontroller.h"
#include "cliseams.h"
#include "cliuiadapter.h"
#include "deviceruntime.h"
#include "tst_clicontroller_fixtures.h"

class CliControllerDeviceTest : public QObject
{
    Q_OBJECT

private slots:
    void init();
    void cleanup();

    void deviceRuntimeAggregatesAndClears();
    void parseAdbDevicesAndCollectDevicesMerge();
    void streamStateInference();
    void adbDevicesMergeAndFailureResponses();
};

void CliControllerDeviceTest::init()
{
    CliDeviceRuntime::instance().clearAll();
}

void CliControllerDeviceTest::cleanup()
{
    CliDeviceRuntime::instance().clearAll();
}

void CliControllerDeviceTest::deviceRuntimeAggregatesAndClears()
{
    CliDeviceRuntime &runtime = CliDeviceRuntime::instance();
    runtime.setStreamState("a", cli::value::Streaming);
    runtime.setStreamSize("a", QSize(1080, 1920));
    runtime.setBitRate("a", static_cast<quint32>(8000000));
    runtime.setFps("a", static_cast<quint32>(60));
    runtime.setStreamState("b", cli::value::Connecting);
    runtime.setFps("b", static_cast<quint32>(30));

    const CliDeviceRuntimeState stateA = runtime.state("a");
    QCOMPARE(stateA.streamState, QString(cli::value::Streaming));
    QVERIFY(stateA.size == QSize(1080, 1920));
    QCOMPARE(stateA.bitRate, static_cast<quint32>(8000000));
    QCOMPARE(stateA.fps, static_cast<quint32>(60));
    QCOMPARE(runtime.streamState("a"), QString(cli::value::Streaming));
    QVERIFY(runtime.streamSize("a") == QSize(1080, 1920));
    QCOMPARE(runtime.bitRate("a"), static_cast<quint32>(8000000));
    QCOMPARE(runtime.fps("a"), static_cast<quint32>(60));

    // 单入口清理：一个 serial 的全部运行态一起清掉，不影响其它设备
    runtime.clear("a");
    const CliDeviceRuntimeState cleared = runtime.state("a");
    QVERIFY(cleared.streamState.isEmpty());
    QVERIFY(!cleared.size.isValid());
    QCOMPARE(cleared.bitRate, static_cast<quint32>(0));
    QCOMPARE(cleared.fps, static_cast<quint32>(0));
    QCOMPARE(runtime.streamState("b"), QString(cli::value::Connecting));
    QCOMPARE(runtime.fps("b"), static_cast<quint32>(30));

    runtime.clearAll();
    QVERIFY(runtime.state("b").streamState.isEmpty());
}

void CliControllerDeviceTest::parseAdbDevicesAndCollectDevicesMerge()
{
    const QString stdOut = QStringLiteral(
        "List of devices attached\r\n"
        "SER1\tdevice model:Pixel_7 transport_id:1\r\n"
        "SER2\toffline\r\n"
        "\r\n"
        "badline\r\n");
    const QJsonArray parsed = CliController::parseAdbDevices(stdOut);
    QCOMPARE(parsed.size(), 2);
    const QJsonObject first = parsed.at(0).toObject();
    QCOMPARE(first.value(cli::key::Serial).toString(), QString("SER1"));
    QCOMPARE(first.value(cli::key::State).toString(), QString("device"));
    QCOMPARE(first.value("model").toString(), QString("Pixel_7"));
    // -l 的附加信息按旧 wire 契约保持字符串原样
    QCOMPARE(first.value("transport_id").toString(), QString("1"));
    const QJsonObject second = parsed.at(1).toObject();
    QCOMPARE(second.value(cli::key::Serial).toString(), QString("SER2"));
    QCOMPARE(second.value(cli::key::State).toString(), QString("offline"));

    TestRig rig;
    rig.devices.registered << "WIFI1";
    rig.devices.serials << "WIFI1";
    rig.config.nicknames.insert("SER1", QString("MyPhone"));
    rig.create();

    CliDeviceRuntime &runtime = CliDeviceRuntime::instance();
    runtime.setStreamState("WIFI1", cli::value::Streaming);
    runtime.setStreamSize("WIFI1", QSize(720, 1280));
    runtime.setBitRate("WIFI1", static_cast<quint32>(4000000));
    runtime.setFps("WIFI1", static_cast<quint32>(45));

    // adb 列表保留 offline 设备（legacy 行为）；这里只用在线设备 SER1 验证与连接中设备的合并
    QCOMPARE(rig.controller->collectDevices(parsed).size(), 3);
    const QJsonArray merged = rig.controller->collectDevices(QJsonArray() << parsed.at(0));
    QCOMPARE(merged.size(), 2);

    const QJsonObject usb = merged.at(0).toObject();
    QCOMPARE(usb.value(cli::key::Serial).toString(), QString("SER1"));
    QCOMPARE(usb.value(cli::key::AdbState).toString(), QString("device"));
    QCOMPARE(usb.value(cli::key::Nickname).toString(), QString("MyPhone"));
    const QJsonObject usbStream = usb.value(cli::key::Stream).toObject();
    QCOMPARE(usbStream.value(cli::key::State).toString(), QString(cli::value::Idle));
    QVERIFY(!usbStream.value(cli::key::Streaming).toBool());

    const QJsonObject wifi = merged.at(1).toObject();
    QCOMPARE(wifi.value(cli::key::Serial).toString(), QString("WIFI1"));
    QCOMPARE(wifi.value(cli::key::AdbState).toString(), QString(cli::value::Unknown));
    const QJsonObject wifiStream = wifi.value(cli::key::Stream).toObject();
    QCOMPARE(wifiStream.value(cli::key::State).toString(), QString(cli::value::Streaming));
    QVERIFY(wifiStream.value(cli::key::Streaming).toBool());
    QCOMPARE(wifiStream.value(cli::key::Size).toString(), QString("720x1280"));
    QCOMPARE(wifiStream.value(cli::key::Fps).toInt(), 45);
    QCOMPARE(wifiStream.value(cli::key::BitRate).toDouble(), 4000000.0);

    // filter 只保留指定 serial
    const QJsonArray filtered = rig.controller->collectDevices(parsed, QString("WIFI1"));
    QCOMPARE(filtered.size(), 1);
    QCOMPARE(filtered.at(0).toObject().value(cli::key::Serial).toString(), QString("WIFI1"));
}

void CliControllerDeviceTest::streamStateInference()
{
    TestRig rig;
    rig.create();

    // 未注册且运行态为空：idle
    QJsonObject stream = rig.controller->buildStreamObject("dev");
    QCOMPARE(stream.value(cli::key::State).toString(), QString(cli::value::Idle));
    QVERIFY(!stream.value(cli::key::Streaming).toBool());

    // 已发起连接但还没收到结果：connecting
    rig.devices.registered << "dev";
    stream = rig.controller->buildStreamObject("dev");
    QCOMPARE(stream.value(cli::key::State).toString(), QString(cli::value::Connecting));
    QVERIFY(!stream.value(cli::key::Streaming).toBool());
    QVERIFY(!stream.contains(cli::key::Size));
    QVERIFY(!stream.contains(cli::key::Fps));
    QVERIFY(!stream.contains(cli::key::BitRate));

    // 运行态明确为 streaming：输出尺寸 / fps / 码率
    CliDeviceRuntime &runtime = CliDeviceRuntime::instance();
    runtime.setStreamState("dev", cli::value::Streaming);
    runtime.setStreamSize("dev", QSize(1080, 1920));
    runtime.setFps("dev", static_cast<quint32>(60));
    runtime.setBitRate("dev", static_cast<quint32>(8000000));
    stream = rig.controller->buildStreamObject("dev");
    QCOMPARE(stream.value(cli::key::State).toString(), QString(cli::value::Streaming));
    QVERIFY(stream.value(cli::key::Streaming).toBool());
    QCOMPARE(stream.value(cli::key::Size).toString(), QString("1080x1920"));
    QCOMPARE(stream.value(cli::key::Fps).toInt(), 60);
    QCOMPARE(stream.value(cli::key::BitRate).toDouble(), 8000000.0);
}

void CliControllerDeviceTest::adbDevicesMergeAndFailureResponses()
{
    TestRig rig;
    rig.devices.registered << "SER2";
    rig.devices.serials << "SER2";
    rig.config.nicknames.insert("SER2", QString("Nick2"));
    rig.create();

    const QString devicesOut = QStringLiteral(
        "List of devices attached\n"
        "SER1\tdevice model:Pixel\n"
        "SER2\toffline\n");

    QVERIFY(rig.transport.deliverArgv(2, 30, QStringList() << "devices"));
    QCOMPARE(rig.adb.calls.size(), 1);
    QVERIFY(sameArgs(rig.adb.calls.at(0).args, QStringList() << "devices" << "-l"));
    rig.adb.finish(cli::CliAdbResult::Success, devicesOut, QString());

    QCOMPARE(rig.transport.replies.size(), 1);
    QVERIFY(rig.transport.replies.at(0).ok);
    const QJsonArray devices = rig.transport.replies.at(0).data.value(cli::key::Devices).toArray();
    QCOMPARE(devices.size(), 2);
    QCOMPARE(devices.at(0).toObject().value(cli::key::Serial).toString(), QString("SER1"));
    QCOMPARE(devices.at(0).toObject().value(cli::key::Stream).toObject()
                 .value(cli::key::State).toString(),
             QString(cli::value::Idle));
    QCOMPARE(devices.at(1).toObject().value(cli::key::Serial).toString(), QString("SER2"));
    QCOMPARE(devices.at(1).toObject().value(cli::key::Nickname).toString(), QString("Nick2"));
    QCOMPARE(devices.at(1).toObject().value(cli::key::AdbState).toString(), QString("offline"));
    QCOMPARE(devices.at(1).toObject().value(cli::key::Stream).toObject()
                 .value(cli::key::State).toString(),
             QString(cli::value::Connecting));

    // status <serial>：过滤单台
    QVERIFY(rig.transport.deliverArgv(2, 31, QStringList() << "status" << "SER1"));
    QCOMPARE(rig.adb.calls.size(), 2);
    rig.adb.finish(cli::CliAdbResult::Success, devicesOut, QString());
    QCOMPARE(rig.transport.replies.size(), 2);
    QVERIFY(rig.transport.replies.at(1).ok);
    const QJsonArray single = rig.transport.replies.at(1).data.value(cli::key::Devices).toArray();
    QCOMPARE(single.size(), 1);
    QCOMPARE(single.at(0).toObject().value(cli::key::Serial).toString(), QString("SER1"));

    // adb devices 失败
    QVERIFY(rig.transport.deliverArgv(2, 32, QStringList() << "devices"));
    rig.adb.finish(cli::CliAdbResult::Error, QString(), QString("device list broken"));
    QCOMPARE(rig.transport.replies.size(), 3);
    QVERIFY(!rig.transport.replies.at(2).ok);
    QCOMPARE(rig.transport.replies.at(2).error, QString("adb devices failed: device list broken"));

    // adb 透传失败
    QVERIFY(rig.transport.deliverArgv(2, 33, QStringList() << "adb" << "--" << "shell" << "false"));
    rig.adb.finish(cli::CliAdbResult::Error, QString("partial"), QString("boom"));
    QCOMPARE(rig.transport.replies.size(), 4);
    QVERIFY(!rig.transport.replies.at(3).ok);
    QCOMPARE(rig.transport.replies.at(3).error, QString("adb shell false failed: boom"));

    // tcpip 默认端口来自命令表（5555）
    QVERIFY(rig.transport.deliverArgv(2, 34, QStringList() << "tcpip" << "SER1"));
    QCOMPARE(rig.adb.calls.size(), 5);
    QCOMPARE(rig.adb.calls.at(4).serial, QString("SER1"));
    QVERIFY(sameArgs(rig.adb.calls.at(4).args, QStringList() << "tcpip" << "5555"));
    rig.adb.finish(cli::CliAdbResult::Success, QString("restarting"), QString());
    QCOMPARE(rig.transport.replies.size(), 5);
    QVERIFY(rig.transport.replies.at(4).ok);
}

QTEST_GUILESS_MAIN(CliControllerDeviceTest)

#include "tst_clicontroller_device.moc"
