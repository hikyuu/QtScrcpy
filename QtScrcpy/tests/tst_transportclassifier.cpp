#include <QtTest/QtTest>

#include <QHash>
#include <QStringList>

#include "transportclassifier.h"

class TransportClassifierTest : public QObject
{
    Q_OBJECT
private slots:
    void serialDetectionAndExtraction();
    void interfaceParsing();
    void interfaceTransportMapping();
    void initialTransport();
    void tagsAndRanking();
    void sortByTransportStable();
};

void TransportClassifierTest::serialDetectionAndExtraction()
{
    QVERIFY(isNetworkAdbSerial("192.168.31.88:5555"));
    QVERIFY(isNetworkAdbSerial("adb-XXXX._adb-tls-connect._tcp"));
    QVERIFY(!isNetworkAdbSerial("DPD2329"));
    QCOMPARE(extractSerialIp("192.168.31.88:5555"), QStringLiteral("192.168.31.88"));
    QVERIFY(extractSerialIp("adb-XXXX._adb-tls-connect._tcp").isEmpty());
    QVERIFY(extractSerialIp("hostname:5555").isEmpty());
    QVERIFY(extractSerialIp("999.1.1.1:5555").isEmpty());
}

void TransportClassifierTest::interfaceParsing()
{
    const QString output = QStringLiteral(
        "1: lo    inet 127.0.0.1/8 scope host lo\\       valid_lft forever preferred_lft forever\n"
        "17: wlan0    inet 192.168.31.89/24 brd 192.168.31.255 scope global wlan0\\       valid_lft forever preferred_lft forever\n"
        "32: eth0    inet 192.168.31.88/24 brd 192.168.31.255 scope global eth0\\       valid_lft forever preferred_lft forever\n");
    QCOMPARE(parseInterfaceNameForIp(output, QStringLiteral("192.168.31.88")), QStringLiteral("eth0"));
    QCOMPARE(parseInterfaceNameForIp(output, QStringLiteral("192.168.31.89")), QStringLiteral("wlan0"));
    QCOMPARE(parseInterfaceNameForIp(output, QStringLiteral("127.0.0.1")), QStringLiteral("lo"));
    QVERIFY(parseInterfaceNameForIp(output, QStringLiteral("192.168.31.90")).isEmpty());
    QVERIFY(parseInterfaceNameForIp(QString(), QStringLiteral("192.168.31.88")).isEmpty());
    QVERIFY(parseInterfaceNameForIp(output, QString()).isEmpty());
}

void TransportClassifierTest::interfaceTransportMapping()
{
    QCOMPARE(transportFromInterfaceName(QStringLiteral("eth0")), DeviceTransport::Wired);
    QCOMPARE(transportFromInterfaceName(QStringLiteral("usb0")), DeviceTransport::Wired);
    QCOMPARE(transportFromInterfaceName(QStringLiteral("enp0s20u1")), DeviceTransport::Wired);
    QCOMPARE(transportFromInterfaceName(QStringLiteral("rndis0")), DeviceTransport::Wired);
    QCOMPARE(transportFromInterfaceName(QStringLiteral("wlan0")), DeviceTransport::Wifi);
    QCOMPARE(transportFromInterfaceName(QStringLiteral("P2P0")), DeviceTransport::Wifi);
    QCOMPARE(transportFromInterfaceName(QStringLiteral("rmnet0")), DeviceTransport::Unknown);
    QCOMPARE(transportFromInterfaceName(QString()), DeviceTransport::Unknown);
}

void TransportClassifierTest::initialTransport()
{
    QCOMPARE(initialTransportForSerial(QStringLiteral("DPD2329")), DeviceTransport::Usb);
    QCOMPARE(initialTransportForSerial(QStringLiteral("192.168.31.88:5555")), DeviceTransport::Unknown);
    QCOMPARE(initialTransportForSerial(QStringLiteral("adb-XXXX._adb-tls-connect._tcp")), DeviceTransport::Wifi);
    QCOMPARE(initialTransportForSerial(QStringLiteral("hostname:5555")), DeviceTransport::Unknown);
}

void TransportClassifierTest::tagsAndRanking()
{
    QCOMPARE(transportTag(DeviceTransport::Usb), QStringLiteral(" [USB]"));
    QCOMPARE(transportTag(DeviceTransport::Wired, QStringLiteral("eth0")), QStringLiteral(" [有线]"));
    QCOMPARE(transportTag(DeviceTransport::Wired), QStringLiteral(" [有线]"));
    QCOMPARE(transportTag(DeviceTransport::Wifi, QStringLiteral("wlan0")), QStringLiteral(" [Wi-Fi]"));
    QCOMPARE(transportTag(DeviceTransport::Wifi), QStringLiteral(" [Wi-Fi]"));
    QCOMPARE(transportTag(DeviceTransport::Unknown), QString());

    QVERIFY(transportRank(DeviceTransport::Usb) < transportRank(DeviceTransport::Wired));
    QVERIFY(transportRank(DeviceTransport::Wired) < transportRank(DeviceTransport::Unknown));
    QVERIFY(transportRank(DeviceTransport::Unknown) < transportRank(DeviceTransport::Wifi));
}

void TransportClassifierTest::sortByTransportStable()
{
    const QString full = QStringLiteral("DPD2329");
    const QString wired = QStringLiteral("192.168.31.88:5555");
    const QString wifi = QStringLiteral("192.168.31.89:5555");
    const QString unknownA = QStringLiteral("10.0.0.2:5555");
    const QString unknownB = QStringLiteral("10.0.0.3:5555");

    QHash<QString, DeviceTransport> kinds;
    kinds.insert(full, DeviceTransport::Usb);
    kinds.insert(wired, DeviceTransport::Wired);
    kinds.insert(wifi, DeviceTransport::Wifi);

    // 同级别 Unknown 保持输入顺序
    const QStringList input = QStringList() << wifi << unknownB << wired << unknownA << full;
    const QStringList sorted = sortSerialsByTransport(input, kinds);
    QCOMPARE(sorted, QStringList() << full << wired << unknownB << unknownA << wifi);
}

QTEST_GUILESS_MAIN(TransportClassifierTest)
#include "tst_transportclassifier.moc"
