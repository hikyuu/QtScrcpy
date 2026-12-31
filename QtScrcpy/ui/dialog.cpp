#include <QDebug>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QKeyEvent>
#include <QMutexLocker>
#include <QRandomGenerator>
#include <QSignalBlocker>
#include <QTime>
#include <QTimer>

#include "config.h"
#include "dialog.h"
#include "ui_dialog.h"
#include "videoform.h"
#include "windowgeometry.h"
#include "keymap.h"
#include "../cli/clicontroller.h"
#include "../groupcontroller/groupcontroller.h"
#include "history.h"

QString s_keyMapPath = "";

namespace {
const int kMaxConnectAttempts = 5;
const int kConnectRetryDelayMs = 1000;
}

const QString &getKeyMapPath()
{
    if (s_keyMapPath.isEmpty()) {
        s_keyMapPath = QString::fromLocal8Bit(qgetenv("QTSCRCPY_KEYMAP_PATH"));
        QFileInfo fileInfo(s_keyMapPath);
        if (s_keyMapPath.isEmpty() || !fileInfo.isDir()) {
            s_keyMapPath = QCoreApplication::applicationDirPath() + "/keymap";
        }
    }
    return s_keyMapPath;
}

Dialog::Dialog(QWidget *parent)
    : QWidget(parent),
      ui(new Ui::Widget),
      m_autoScriptCoordinator(
          // 生产防抖：以 Dialog 为 context，Dialog 销毁时未到期回调自动丢弃
          [this](int ms, std::function<void()> callback) { QTimer::singleShot(ms, this, [callback]() { callback(); }); },
          // 每次判定前重扫 keymap 目录（按文件名排序 + KeyMap 顶层元数据）
          [this]() { return AutoScriptCoordinator::scanScripts(getKeyMapPath()); },
          AutoScriptCoordinator::Callbacks{
              [this](const QString &serial) { return !qsc::IDeviceManage::getInstance().getDevice(serial).isNull(); },
              [this](const QString &, const QString &scriptFile) { return getGameScript(scriptFile); },
              [this](const QString &serial, const QString &, const QString &scriptText, const QString &) {
                  auto device = qsc::IDeviceManage::getInstance().getDevice(serial);
                  if (device) {
                      device->updateScript(scriptText);
                  }
                  applyScriptWindowUi(serial, scriptText);
              },
              [this](const QString &serial) {
                  auto device = qsc::IDeviceManage::getInstance().getDevice(serial);
                  return device && device->isCurrentCustomKeymap();
              },
              [this](const QString &serial, bool enabled) {
                  auto device = qsc::IDeviceManage::getInstance().getDevice(serial);
                  if (device) {
                      device->setGameMapEnabled(enabled);
                  }
              },
              [this](const QString &serial, const QString &scriptFile) { syncGameScriptUi(serial, scriptFile); },
              [this](const QString &message) {
                  qInfo() << message;
                  outLog(message);
              },
          })
{
    ui->setupUi(this);
    initUI();
    reloadGameScriptList(false);

    updateBootConfig(true);

    History::getInstance().loadHistoryAddress();
    ui->historyAddressList->clear();
    for (auto &item : History::getInstance().getHistories()) {
        ui->historyAddressList->addItem(item.ip + ":" + QString::number(item.port));
    }

    on_useSingleModeCheck_clicked();

    // 传输接口探测（USB / 有线 eth0 / Wi-Fi wlan0）与列表排序
    m_transportProbeTimer.setSingleShot(true);
    connect(&m_transportProbeTimer, &QTimer::timeout, this, [this]() {
        if (!m_transportProbeRunning) {
            return;
        }
        m_transportAdb.kill();
        finishTransportProbe(qsc::AdbProcess::AER_ERROR_EXEC);
    });
    connect(&m_transportAdb, &qsc::AdbProcess::adbProcessResult, this,
            [this](qsc::AdbProcess::ADB_EXEC_RESULT result) { finishTransportProbe(result); });
    connect(ui->serialBox, static_cast<void (QComboBox::*)(int)>(&QComboBox::activated), this,
            [this](int index) {
                if (index >= 0) {
                    m_selectedSerial = ui->serialBox->itemText(index);
                    m_userSelectedSerial = true;
                }
            });

    on_updateDevice_clicked();

    connect(&m_autoUpdatetimer, &QTimer::timeout, this, &Dialog::on_updateDevice_clicked);
    if (ui->autoUpdatecheckBox->isChecked()) {
        m_autoUpdatetimer.start(5000);
    }

    connect(&m_adb, &qsc::AdbProcess::adbProcessResult, this, &Dialog::handleAdbResult);

    m_hideIcon = new QSystemTrayIcon(this);
    m_hideIcon->setIcon(QIcon(":/image/tray/logo.png"));
    m_menu = new QMenu(this);
    m_quit = new QAction(this);
    m_showWindow = new QAction(this);
    m_showWindow->setText(tr("show"));
    m_quit->setText(tr("quit"));
    m_menu->addAction(m_showWindow);
    m_menu->addAction(m_quit);
    m_hideIcon->setContextMenu(m_menu);
    m_hideIcon->show();
    connect(m_showWindow, &QAction::triggered, this, &Dialog::show);
    connect(m_quit, &QAction::triggered, this, [this]() {
        m_hideIcon->hide();
        qApp->quit();
    });
    connect(m_hideIcon, &QSystemTrayIcon::activated, this, &Dialog::slotActivated);

    connect(&qsc::IDeviceManage::getInstance(), &qsc::IDeviceManage::deviceConnected, this, &Dialog::onDeviceConnected);
    connect(&qsc::IDeviceManage::getInstance(), &qsc::IDeviceManage::deviceDisconnected, this, &Dialog::onDeviceDisconnected);

    // 本地 CLI 服务：必须在 deviceConnected 之后创建，保证 Dialog 先拿到连接事件
    m_cliController = new CliController(static_cast<CliUiAdapter *>(this), this);
    m_cliController->start();
}

Dialog::~Dialog()
{
    qDebug() << "~Dialog()";
    updateBootConfig(false);
    qsc::IDeviceManage::getInstance().disconnectAllDevice();
    delete ui;
}

void Dialog::initUI()
{
    setAttribute(Qt::WA_DeleteOnClose);
    //setWindowFlags(windowFlags() | Qt::WindowMinimizeButtonHint | Qt::WindowCloseButtonHint | Qt::CustomizeWindowHint);

    setWindowTitle(Config::getInstance().getTitle());

#ifdef Q_OS_WIN32
    WinUtils::setDarkBorderToWindow((HWND)this->winId(), true);
#endif

    ui->bitRateEdit->setValidator(new QIntValidator(1, 99999, this));

    ui->maxSizeBox->addItem("640");
    ui->maxSizeBox->addItem("720");
    ui->maxSizeBox->addItem("1080");
    ui->maxSizeBox->addItem("1280");
    ui->maxSizeBox->addItem("1920");
    ui->maxSizeBox->addItem(tr("original"));

    ui->formatBox->addItem("mp4");
    ui->formatBox->addItem("mkv");

    ui->lockOrientationBox->addItem(tr("no lock"));
    ui->lockOrientationBox->addItem("0");
    ui->lockOrientationBox->addItem("90");
    ui->lockOrientationBox->addItem("180");
    ui->lockOrientationBox->addItem("270");
    ui->lockOrientationBox->setCurrentIndex(0);
}

void Dialog::updateBootConfig(bool toView)
{
    if (toView) {
        UserBootConfig config = Config::getInstance().getUserBootConfig();

        if (config.bitRate == 0) {
            ui->bitRateBox->setCurrentText("Mbps");
        } else if (config.bitRate % 1000000 == 0) {
            ui->bitRateEdit->setText(QString::number(config.bitRate / 1000000));
            ui->bitRateBox->setCurrentText("Mbps");
        } else {
            ui->bitRateEdit->setText(QString::number(config.bitRate / 1000));
            ui->bitRateBox->setCurrentText("Kbps");
        }

        ui->maxSizeBox->setCurrentIndex(config.maxSizeIndex);
        ui->formatBox->setCurrentIndex(config.recordFormatIndex);
        ui->recordPathEdt->setText(config.recordPath);
        ui->lockOrientationBox->setCurrentIndex(config.lockOrientationIndex);
        ui->framelessCheck->setChecked(config.framelessWindow);
        ui->recordScreenCheck->setChecked(config.recordScreen);
        ui->notDisplayCheck->setChecked(config.recordBackground);
        ui->useReverseCheck->setChecked(config.reverseConnect);
        ui->fpsCheck->setChecked(config.showFPS);
        ui->alwaysTopCheck->setChecked(config.windowOnTop);
        ui->closeScreenCheck->setChecked(config.autoOffScreen);
        ui->stayAwakeCheck->setChecked(config.keepAlive);
        ui->useSingleModeCheck->setChecked(config.simpleMode);
        ui->autoUpdatecheckBox->setChecked(config.autoUpdateDevice);
    } else {
        UserBootConfig config;

        config.bitRate = getBitRate();
        config.maxSizeIndex = ui->maxSizeBox->currentIndex();
        config.recordFormatIndex = ui->formatBox->currentIndex();
        config.recordPath = ui->recordPathEdt->text();
        config.lockOrientationIndex = ui->lockOrientationBox->currentIndex();
        config.recordScreen = ui->recordScreenCheck->isChecked();
        config.recordBackground = ui->notDisplayCheck->isChecked();
        config.reverseConnect = ui->useReverseCheck->isChecked();
        config.showFPS = ui->fpsCheck->isChecked();
        config.windowOnTop = ui->alwaysTopCheck->isChecked();
        config.autoOffScreen = ui->closeScreenCheck->isChecked();
        config.framelessWindow = ui->framelessCheck->isChecked();
        config.keepAlive = ui->stayAwakeCheck->isChecked();
        config.simpleMode = ui->useSingleModeCheck->isChecked();
        config.autoUpdateDevice = ui->autoUpdatecheckBox->isChecked();
        Config::getInstance().setUserBootConfig(config);
    }
}

void Dialog::execAdbCmd()
{
    if (checkAdbRun()) {
        return;
    }
    QString cmd = ui->adbCommandEdt->text().trimmed();
    outLog("adb " + cmd, false);
#if QT_VERSION >= QT_VERSION_CHECK(5, 15, 0)
    m_adb.execute(ui->serialBox->currentText().trimmed(), cmd.split(" ", Qt::SkipEmptyParts));
#else
    m_adb.execute(ui->serialBox->currentText().trimmed(), cmd.split(" ", QString::SkipEmptyParts));
#endif
}

QString Dialog::getGameScript(const QString &fileName)
{
    if (fileName.isEmpty()) {
        return "";
    }

    QFile loadFile(getKeyMapPath() + "/" + fileName);
    if (!loadFile.open(QIODevice::ReadOnly)) {
        outLog("open file failed:" + fileName, true);
        return "";
    }

    QString ret = loadFile.readAll();
    loadFile.close();
    return ret;
}

bool Dialog::isMobaScript(const QString &script)
{
    if (script.trimmed().isEmpty()) {
        return false;
    }
    return KeyMap::parse(script).keyMap.moba();
}

void Dialog::slotActivated(QSystemTrayIcon::ActivationReason reason)
{
    switch (reason) {
    case QSystemTrayIcon::Trigger:
#ifdef Q_OS_WIN32
        this->show();
#endif
        break;
    default:
        break;
    }
}

void Dialog::closeEvent(QCloseEvent *event)
{
    this->hide();
    if (!Config::getInstance().getTrayMessageShown()) {
        Config::getInstance().setTrayMessageShown(true);
        m_hideIcon->showMessage(tr("Notice"),
                                tr("Hidden here!"),
                                QSystemTrayIcon::Information,
                                3000);
    }
    event->ignore();
}

bool Dialog::isWirelessSerial(const QString &serial)
{
    static const QRegExp regIP(QStringLiteral("\\b(?:(?:25[0-5]|2[0-4][0-9]|[01]?[0-9][0-9]?)\\.){3}(?:25[0-5]|2[0-4][0-9]|[01]?[0-9][0-9]?)\\:([0-9]|[1-9]\\d|[1-9]\\d{2}|[1-9]\\d{3}|[1-5]\\d{4}|6[0-4]\\d{3}|65[0-4]\\d{2}|655[0-2]\\d|6553[0-5])\\b"));
    if (regIP.exactMatch(serial)) {
        return true;
    }
    // Android 11+ 无线调试可能以 mDNS 服务名作为 adb 序列号
    return serial.contains(QStringLiteral("_adb-tls-connect._tcp"), Qt::CaseInsensitive)
            || serial.contains(QStringLiteral("_adb-tls-pairing._tcp"), Qt::CaseInsensitive);
}

bool Dialog::isAdbConnectSuccess(qsc::AdbProcess::ADB_EXEC_RESULT processResult, const QString &stdOut)
{
    if (qsc::AdbProcess::AER_SUCCESS_EXEC != processResult) {
        return false;
    }
    const QString out = stdOut.trimmed();
    if (out.contains(QStringLiteral("failed"), Qt::CaseInsensitive)
        || out.contains(QStringLiteral("cannot"), Qt::CaseInsensitive)
        || out.contains(QStringLiteral("unable"), Qt::CaseInsensitive)
        || out.contains(QStringLiteral("error"), Qt::CaseInsensitive)) {
        return false;
    }
    return out.contains(QStringLiteral("connected to"), Qt::CaseInsensitive);
}

void Dialog::updateDeviceListFromStdOut()
{
    m_deviceSerials = m_adb.getDevicesSerialFromStdOut();
    // 清理已下线设备的缓存与探测状态，重新出现时允许再次探测
    const QStringList oldKeys = m_transportKinds.keys();
    for (const QString &serial : oldKeys) {
        if (!m_deviceSerials.contains(serial)) {
            m_transportKinds.remove(serial);
            m_transportInterfaces.remove(serial);
        }
    }
    const QStringList oldProbed = m_transportProbed.values();
    for (const QString &serial : oldProbed) {
        if (!m_deviceSerials.contains(serial)) {
            m_transportProbed.remove(serial);
        }
    }
    const QStringList oldQueued = m_transportProbeQueue;
    for (const QString &serial : oldQueued) {
        if (!m_deviceSerials.contains(serial)) {
            m_transportProbeQueue.removeAll(serial);
        }
    }

    for (const QString &serial : m_deviceSerials) {
        if (m_transportProbed.contains(serial)) {
            continue;
        }
        const DeviceTransport initial = initialTransportForSerial(serial);
        if (initial != DeviceTransport::Unknown) {
            m_transportKinds.insert(serial, initial);
            m_transportProbed.insert(serial);
            continue;
        }
        if (!extractSerialIp(serial).isEmpty()) {
            if (!m_transportProbeQueue.contains(serial)) {
                m_transportProbeQueue.append(serial);
            }
            continue;
        }
        // host:port 等无法按 IP 匹配网卡的地址：保留 Unknown，不做无谓探测
        m_transportKinds.insert(serial, DeviceTransport::Unknown);
        m_transportProbed.insert(serial);
    }

    refreshDeviceListDisplay();
    startNextTransportProbe();
}

QString Dialog::deviceDisplayText(const QString &serial) const
{
    QString text = Config::getInstance().getNickName(serial) + "-" + serial;
    const DeviceTransport transport = m_transportKinds.value(serial, initialTransportForSerial(serial));
    text += transportTag(transport, m_transportInterfaces.value(serial));
    return text;
}

void Dialog::refreshDeviceListDisplay()
{
    const QStringList sorted = sortSerialsByTransport(m_deviceSerials, m_transportKinds);
    QString preferred = m_userSelectedSerial ? m_selectedSerial : QString();
    if (!preferred.isEmpty() && !sorted.contains(preferred)) {
        m_selectedSerial.clear();
        m_userSelectedSerial = false;
        preferred.clear();
    }
    {
        QSignalBlocker blocker(ui->serialBox);
        ui->serialBox->clear();
        ui->connectedPhoneList->clear();
        for (const QString &serial : sorted) {
            ui->serialBox->addItem(serial);
            ui->connectedPhoneList->addItem(deviceDisplayText(serial));
        }
        int index = preferred.isEmpty() ? -1 : sorted.indexOf(preferred);
        if (index < 0 && !sorted.isEmpty()) {
            index = 0;
        }
        if (index >= 0) {
            ui->serialBox->setCurrentIndex(index);
        }
    }
    const QString current = ui->serialBox->currentText();
    if (!current.isEmpty()) {
        on_serialBox_currentIndexChanged(current);
    }
}

void Dialog::startNextTransportProbe()
{
    if (m_transportProbeRunning) {
        return;
    }
    if (m_transportAdb.isRunning()) {
        QTimer::singleShot(50, this, [this]() { startNextTransportProbe(); });
        return;
    }
    while (!m_transportProbeQueue.isEmpty()) {
        const QString serial = m_transportProbeQueue.takeFirst();
        if (!m_deviceSerials.contains(serial) || m_transportProbed.contains(serial)) {
            continue;
        }
        m_transportProbeSerial = serial;
        m_transportProbeRunning = true;
        m_transportProbed.insert(serial);
        m_transportProbeTimer.start(2000);
        m_transportAdb.execute(serial, QStringList() << "shell" << "ip" << "-o" << "-4" << "addr" << "show");
        return;
    }
}

void Dialog::finishTransportProbe(qsc::AdbProcess::ADB_EXEC_RESULT processResult)
{
    if (!m_transportProbeRunning) {
        return;
    }
    if (qsc::AdbProcess::AER_SUCCESS_START == processResult) {
        return;
    }
    m_transportProbeTimer.stop();
    m_transportProbeRunning = false;
    const QString serial = m_transportProbeSerial;
    m_transportProbeSerial.clear();

    DeviceTransport transport = DeviceTransport::Unknown;
    QString interfaceName;
    if (qsc::AdbProcess::AER_SUCCESS_EXEC == processResult) {
        interfaceName = parseInterfaceNameForIp(m_transportAdb.getStdOut(), extractSerialIp(serial));
        transport = transportFromInterfaceName(interfaceName);
    }
    if (m_deviceSerials.contains(serial)) {
        m_transportKinds.insert(serial, transport);
        if (interfaceName.isEmpty()) {
            m_transportInterfaces.remove(serial);
        } else {
            m_transportInterfaces.insert(serial, interfaceName);
        }
        qInfo() << "device transport:" << serial << "interface:" << interfaceName
                << "tag:" << transportTag(transport, interfaceName);
        refreshDeviceListDisplay();
    }
    startNextTransportProbe();
}

QString Dialog::buildWirelessAddress(const QString &ip) const
{
    QString addr = ip.trimmed();
    if (!ui->devicePortEdt->text().isEmpty()) {
        addr += ":";
        addr += ui->devicePortEdt->text().trimmed();
    } else if (!ui->devicePortEdt->placeholderText().isEmpty()) {
        addr += ":";
        addr += ui->devicePortEdt->placeholderText().trimmed();
    } else {
        return QString();
    }
    return addr;
}

void Dialog::beginManagedSequence(AdbSequenceKind kind, const QString &serial)
{
    ++m_sequenceId;
    m_sequenceKind = kind;
    m_sequenceStage = AdbSequenceStage::Idle;
    m_sequenceSerial = serial;
    m_sequenceAddress.clear();
    m_connectAttempts = 0;
    if (m_autoUpdatetimer.isActive()) {
        m_autoUpdatetimer.stop();
    }
}

void Dialog::finishManagedSequence()
{
    const bool wasActive = m_sequenceKind != AdbSequenceKind::None;
    m_sequenceKind = AdbSequenceKind::None;
    m_sequenceStage = AdbSequenceStage::Idle;
    m_sequenceSerial.clear();
    m_sequenceAddress.clear();
    m_connectAttempts = 0;
    ++m_sequenceId;
    if (wasActive && ui->autoUpdatecheckBox->isChecked() && !m_autoUpdatetimer.isActive()) {
        m_autoUpdatetimer.start(5000);
    }
}

void Dialog::startOneClickConnect(bool wifi)
{
    if (checkAdbRun()) {
        return;
    }
    on_stopAllServerBtn_clicked();
    beginManagedSequence(wifi ? AdbSequenceKind::OneClickWifi : AdbSequenceKind::OneClickUsb);
    m_sequenceStage = AdbSequenceStage::RefreshForUsb;
    outLog("update devices...", false);
    scheduleSequenceStep();
}

void Dialog::startWirelessConnectSequence(const QString &addr, bool forOneClickWifi)
{
    if (!forOneClickWifi) {
        beginManagedSequence(AdbSequenceKind::ManualConnect);
    }
    m_sequenceAddress = addr;
    m_connectAttempts = 0;
    outLog("wireless connect...", false);
    m_sequenceStage = AdbSequenceStage::ConnectProbe;
    scheduleSequenceStep();
}

void Dialog::handleAdbResult(qsc::AdbProcess::ADB_EXEC_RESULT processResult)
{
    const QStringList args = m_adb.arguments();

    switch (processResult) {
    case qsc::AdbProcess::AER_ERROR_START:
        break;
    case qsc::AdbProcess::AER_SUCCESS_START:
        outLog("adb run", false);
        break;
    case qsc::AdbProcess::AER_ERROR_MISSING_BINARY:
        outLog("adb not found");
        break;
    case qsc::AdbProcess::AER_ERROR_EXEC:
        break;
    case qsc::AdbProcess::AER_SUCCESS_EXEC:
        if (args.contains("devices")) {
            updateDeviceListFromStdOut();
        }
        break;
    }

    if (qsc::AdbProcess::AER_SUCCESS_START == processResult) {
        // 进程刚启动，不是命令执行完成，不能推进状态机
        return;
    }

    if (m_sequenceKind != AdbSequenceKind::None) {
        advanceManagedSequence(processResult);
        return;
    }

    // 非状态机命令（刷新按钮、adb 命令透传等）的兼容处理
    const bool success = (qsc::AdbProcess::AER_SUCCESS_EXEC == processResult);
    if (success && args.contains("ip") && args.contains("-4") && args.contains("addr")) {
        const QString ip = m_adb.getDeviceIPByIpFromStdOut();
        if (ip.isEmpty()) {
            outLog("ip not find, connect to wifi?");
        } else {
            ui->deviceIpEdt->setText(ip);
        }
    } else if (success && args.contains("ifconfig") && args.contains("wlan0")) {
        const QString ip = m_adb.getDeviceIPFromStdOut();
        if (ip.isEmpty()) {
            outLog("ip not find, connect to wifi?");
        } else {
            ui->deviceIpEdt->setText(ip);
        }
    } else if (success && args.contains("show") && args.contains("wlan0")) {
        const QString ip = m_adb.getDeviceIPFromStdOut();
        if (ip.isEmpty()) {
            outLog("ip not find, connect to wifi?");
        } else {
            ui->deviceIpEdt->setText(ip);
        }
    } else if (success && (args.contains("connect") || args.contains("disconnect"))) {
        // 连接/断开成功后自动刷新设备列表
        if (!args.contains("connect")
            || isAdbConnectSuccess(processResult, m_adb.getStdOut() + m_adb.getErrorOut())) {
            QTimer::singleShot(0, this, [this]() {
                if (m_sequenceKind == AdbSequenceKind::None && !m_adb.isRunning()) {
                    on_updateDevice_clicked();
                }
            });
        }
    } else if (qsc::AdbProcess::AER_ERROR_EXEC == processResult
               && args.contains("ifconfig") && args.contains("wlan0")) {
        // 旧设备/系统 ifconfig 不可用时尝试 ip -4 addr show wlan0
        const QString serial = ui->serialBox->currentText().trimmed();
        QTimer::singleShot(0, this, [this, serial]() {
            if (m_sequenceKind == AdbSequenceKind::None && !m_adb.isRunning()) {
                m_adb.execute(serial, QStringList() << "shell" << "ip" << "-4" << "addr" << "show" << "wlan0");
            }
        });
    }
}

void Dialog::advanceManagedSequence(qsc::AdbProcess::ADB_EXEC_RESULT processResult)
{
    if (qsc::AdbProcess::AER_ERROR_MISSING_BINARY == processResult) {
        finishManagedSequence();
        return;
    }
    const bool ok = (qsc::AdbProcess::AER_SUCCESS_EXEC == processResult);

    switch (m_sequenceStage) {
    case AdbSequenceStage::RefreshForUsb: {
        if (!ok) {
            qWarning() << "update devices failed";
            finishManagedSequence();
            return;
        }
        const int firstUsbDevice = findDeviceFromeSerialBox(false);
        if (-1 == firstUsbDevice) {
            qWarning() << "No use device is found!";
            finishManagedSequence();
            return;
        }
        ui->serialBox->setCurrentIndex(firstUsbDevice);
        m_selectedSerial = ui->serialBox->itemText(firstUsbDevice);
        m_userSelectedSerial = true;
        m_sequenceSerial = ui->serialBox->itemText(firstUsbDevice);
        if (m_sequenceKind == AdbSequenceKind::OneClickUsb) {
            finishManagedSequence();
            on_startServerBtn_clicked();
            return;
        }
        m_sequenceStage = AdbSequenceStage::GetIpIfconfig;
        outLog("get ip...", false);
        scheduleSequenceStep();
        return;
    }
    case AdbSequenceStage::GetIpIfconfig: {
        const QString ip = ok ? m_adb.getDeviceIPFromStdOut() : QString();
        if (ip.isEmpty()) {
            // 兼容新版 Android：ifconfig 输出格式不匹配或命令不可用时改用 ip -4 addr show wlan0
            m_sequenceStage = AdbSequenceStage::GetIpIpCommand;
            scheduleSequenceStep();
            return;
        }
        ui->deviceIpEdt->setText(ip);
        if (m_sequenceKind == AdbSequenceKind::ManualGetIp) {
            finishManagedSequence();
            return;
        }
        if (m_sequenceKind == AdbSequenceKind::OneClickWifi) {
            m_sequenceStage = AdbSequenceStage::EnableTcpip;
            outLog("start devices adbd...", false);
            scheduleSequenceStep();
        } else {
            finishManagedSequence();
        }
        return;
    }
    case AdbSequenceStage::GetIpIpCommand: {
        const QString ip = ok ? m_adb.getDeviceIPByIpFromStdOut() : QString();
        if (ip.isEmpty()) {
            outLog("ip not find, connect to wifi?");
            finishManagedSequence();
            return;
        }
        ui->deviceIpEdt->setText(ip);
        if (m_sequenceKind == AdbSequenceKind::ManualGetIp) {
            finishManagedSequence();
            return;
        }
        if (m_sequenceKind == AdbSequenceKind::OneClickWifi) {
            m_sequenceStage = AdbSequenceStage::EnableTcpip;
            outLog("start devices adbd...", false);
            scheduleSequenceStep();
        } else {
            finishManagedSequence();
        }
        return;
    }
    case AdbSequenceStage::EnableTcpip: {
        if (!ok) {
            outLog("start adbd failed");
            finishManagedSequence();
            return;
        }
        const QString ip = ui->deviceIpEdt->text().trimmed();
        const QString addr = buildWirelessAddress(ip);
        if (ip.isEmpty() || addr.isEmpty()) {
            outLog("ip not find, connect to wifi?");
            finishManagedSequence();
            return;
        }
        startWirelessConnectSequence(addr, true);
        return;
    }
    case AdbSequenceStage::ConnectProbe: {
        const QString state = ok ? m_adb.getDeviceStateFromStdOut(m_sequenceAddress) : QString();
        if (0 == state.compare(QStringLiteral("offline"), Qt::CaseInsensitive)) {
            outLog("wireless disconnect...", false);
            m_sequenceStage = AdbSequenceStage::DisconnectOffline;
            scheduleSequenceStep();
            return;
        }
        m_sequenceStage = AdbSequenceStage::ConnectAdb;
        scheduleSequenceStep();
        return;
    }
    case AdbSequenceStage::DisconnectOffline: {
        m_sequenceStage = AdbSequenceStage::ConnectAdb;
        scheduleSequenceStep();
        return;
    }
    case AdbSequenceStage::ConnectAdb: {
        if (isAdbConnectSuccess(processResult, m_adb.getStdOut() + m_adb.getErrorOut())) {
            m_connectAttempts = 0;
            if (m_sequenceKind == AdbSequenceKind::OneClickWifi) {
                m_sequenceStage = AdbSequenceStage::RefreshForWifi;
                scheduleSequenceStep();
            } else if (m_sequenceKind == AdbSequenceKind::ManualConnect) {
                m_sequenceStage = AdbSequenceStage::RefreshAfterConnect;
                scheduleSequenceStep();
            } else {
                finishManagedSequence();
            }
            return;
        }
        ++m_connectAttempts;
        if (m_connectAttempts < kMaxConnectAttempts) {
            // adbd 重启/网络尚未就绪：等待后重新探测状态并重连
            m_sequenceStage = AdbSequenceStage::ConnectProbe;
            scheduleSequenceStep(kConnectRetryDelayMs);
            return;
        }
        const QString detail = (m_adb.getStdOut() + " " + m_adb.getErrorOut()).trimmed();
        outLog(QStringLiteral("wireless connect failed") + (detail.isEmpty() ? QString() : QStringLiteral(": ") + detail));
        finishManagedSequence();
        return;
    }
    case AdbSequenceStage::RefreshForWifi: {
        if (!ok) {
            qWarning() << "No wifi device is found!";
            finishManagedSequence();
            return;
        }
        int firstWifiDevice = m_sequenceAddress.isEmpty() ? -1 : ui->serialBox->findText(m_sequenceAddress);
        if (-1 == firstWifiDevice) {
            firstWifiDevice = findDeviceFromeSerialBox(true);
        }
        if (-1 == firstWifiDevice) {
            qWarning() << "No wifi device is found!";
            finishManagedSequence();
            return;
        }
        ui->serialBox->setCurrentIndex(firstWifiDevice);
        m_selectedSerial = ui->serialBox->itemText(firstWifiDevice);
        m_userSelectedSerial = true;
        finishManagedSequence();
        on_startServerBtn_clicked();
        return;
    }
    case AdbSequenceStage::RefreshAfterConnect: {
        if (m_sequenceKind == AdbSequenceKind::ManualConnect) {
            const int index = ui->serialBox->findText(m_sequenceAddress);
            if (index >= 0) {
                ui->serialBox->setCurrentIndex(index);
                m_selectedSerial = m_sequenceAddress;
                m_userSelectedSerial = true;
            }
        }
        finishManagedSequence();
        return;
    }
    default:
        return;
    }
}

void Dialog::scheduleSequenceStep(int delayMs)
{
    const quint64 token = m_sequenceId;
    QTimer::singleShot(delayMs, this, [this, token]() {
        if (token != m_sequenceId || m_sequenceKind == AdbSequenceKind::None) {
            return;
        }
        executeSequenceStage();
    });
}

void Dialog::executeSequenceStage()
{
    if (m_sequenceKind == AdbSequenceKind::None) {
        return;
    }
    if (m_adb.isRunning()) {
        scheduleSequenceStep(100);
        return;
    }
    switch (m_sequenceStage) {
    case AdbSequenceStage::RefreshForUsb:
    case AdbSequenceStage::ConnectProbe:
    case AdbSequenceStage::RefreshForWifi:
    case AdbSequenceStage::RefreshAfterConnect:
        m_adb.execute("", QStringList() << "devices");
        break;
    case AdbSequenceStage::GetIpIfconfig:
        m_adb.execute(m_sequenceSerial, QStringList() << "shell" << "ifconfig" << "wlan0");
        break;
    case AdbSequenceStage::GetIpIpCommand:
        m_adb.execute(m_sequenceSerial, QStringList() << "shell" << "ip" << "-4" << "addr" << "show" << "wlan0");
        break;
    case AdbSequenceStage::EnableTcpip:
        m_adb.execute(m_sequenceSerial, QStringList() << "tcpip" << "5555");
        break;
    case AdbSequenceStage::DisconnectOffline:
        m_adb.execute("", QStringList() << "disconnect" << m_sequenceAddress);
        break;
    case AdbSequenceStage::ConnectAdb:
        m_adb.execute("", QStringList() << "connect" << m_sequenceAddress);
        break;
    default:
        break;
    }
}

void Dialog::on_updateDevice_clicked()
{
    if (checkAdbRun()) {
        return;
    }
    outLog("update devices...", false);
    m_adb.execute("", QStringList() << "devices");
}

void Dialog::on_startServerBtn_clicked()
{
    outLog("start server...", false);

    qsc::IDeviceManage::getInstance().connectDevice(buildDeviceParams(ui->serialBox->currentText().trimmed()));
}

qsc::DeviceParams Dialog::buildDeviceParams(const QString &serial)
{
    // this is ok that "original" toUshort is 0
    quint16 videoSize = ui->maxSizeBox->currentText().trimmed().toUShort();
    qsc::DeviceParams params;
    params.serial = serial;
    params.maxSize = videoSize;
    params.bitRate = getBitRate();
    // on devices with Android >= 10, the capture frame rate can be limited
    params.maxFps = static_cast<quint32>(Config::getInstance().getMaxFps());
    params.closeScreen = ui->closeScreenCheck->isChecked();
    params.useReverse = ui->useReverseCheck->isChecked();
    params.display = !ui->notDisplayCheck->isChecked();
    params.renderExpiredFrames = Config::getInstance().getRenderExpiredFrames();
    params.lockVideoOrientation = ui->lockOrientationBox->currentIndex() - 1;
    params.stayAwake = ui->stayAwakeCheck->isChecked();
    params.recordFile = ui->recordScreenCheck->isChecked();
    params.recordPath = ui->recordPathEdt->text().trimmed();
    params.recordFileFormat = ui->formatBox->currentText().trimmed();
    params.serverLocalPath = getServerPath();
    params.serverRemotePath = Config::getInstance().getServerPath();
    params.pushFilePath = Config::getInstance().getPushFilePath();
    params.gameScript = getGameScript(ui->gameBox->currentText());
    params.serverVersion = Config::getInstance().getServerVersion();
    params.logLevel = Config::getInstance().getLogLevel();
    params.codecOptions = Config::getInstance().getCodecOptions();
    params.codecName = Config::getInstance().getCodecName();
    params.scid = QRandomGenerator::global()->bounded(1, 10000) & 0x7FFFFFFF;

    return params;
}

void Dialog::on_stopServerBtn_clicked()
{
    if (qsc::IDeviceManage::getInstance().disconnectDevice(ui->serialBox->currentText().trimmed())) {
        outLog("stop server");
    }
}

void Dialog::on_wirelessConnectBtn_clicked()
{
    if (checkAdbRun()) {
        return;
    }
    const QString ip = ui->deviceIpEdt->text().trimmed();
    if (ip.isEmpty()) {
        outLog("error: device ip is null", false);
        return;
    }
    const QString addr = buildWirelessAddress(ip);
    if (addr.isEmpty()) {
        outLog("error: device port is null", false);
        return;
    }
    startWirelessConnectSequence(addr, false);
}

void Dialog::on_startAdbdBtn_clicked()
{
    if (checkAdbRun()) {
        return;
    }
    outLog("start devices adbd...", false);
    // adb tcpip 5555
    QStringList adbArgs;
    adbArgs << "tcpip";
    adbArgs << "5555";
    m_adb.execute(ui->serialBox->currentText().trimmed(), adbArgs);
}

void Dialog::outLog(const QString &log, bool newLine)
{
    // 单批缓冲上限：正常使用不会触达；极端刷屏时丢弃新日志并提示，避免内存无限增长
    const int kMaxPendingOutLogChars = 1024 * 1024;
    bool needSchedule = false;
    {
        QMutexLocker locker(&m_outLogMutex);
        const int extra = (m_pendingOutLogHasPart ? 1 : 0) + log.size() + (newLine ? 1 : 0);
        if (m_pendingOutLogText.size() + extra > kMaxPendingOutLogChars) {
            ++m_outLogDropped;
        } else {
            // 合并多次 append 调用为一次：不同调用之间用换行分隔；
            // newLine 对应原先再 append 一次 "<br/>"，用额外空行表示
            if (m_pendingOutLogHasPart) {
                m_pendingOutLogText += QLatin1Char('\n');
            }
            m_pendingOutLogText += log;
            m_pendingOutLogHasPart = true;
            if (newLine) {
                m_pendingOutLogText += QLatin1Char('\n');
            }
        }
        if (!m_outLogFlushScheduled) {
            m_outLogFlushScheduled = true;
            needSchedule = true;
        }
    }
    if (needSchedule) {
        // 任意线程调用都安全：统一投递一次事件到 GUI 线程批量刷新
        QMetaObject::invokeMethod(this, "flushPendingOutLogs", Qt::QueuedConnection);
    }
}

void Dialog::flushPendingOutLogs()
{
    QString batch;
    bool hasBatch = false;
    int dropped = 0;
    {
        QMutexLocker locker(&m_outLogMutex);
        m_outLogFlushScheduled = false;
        batch.swap(m_pendingOutLogText);
        hasBatch = m_pendingOutLogHasPart;
        m_pendingOutLogHasPart = false;
        dropped = m_outLogDropped;
        m_outLogDropped = 0;
    }

    if (dropped > 0) {
        const QString marker = QStringLiteral("[outLog] %1 messages dropped (UI log buffer overflow)").arg(dropped);
        if (!batch.isEmpty()) {
            batch.prepend(marker + QLatin1Char('\n'));
        } else {
            batch = marker;
            hasBatch = true;
        }
    }
    if (hasBatch) {
        ui->outEdit->append(batch);
    }
}

bool Dialog::filterLog(const QString &log)
{
    if (log.contains("app_proces")) {
        return true;
    }
    if (log.contains("Unable to set geometry")) {
        return true;
    }
    return false;
}

bool Dialog::checkAdbRun()
{
    if (m_adb.isRunning() || m_sequenceKind != AdbSequenceKind::None) {
        outLog("wait for the end of the current command to run");
        return true;
    }
    return false;
}

void Dialog::on_getIPBtn_clicked()
{
    if (checkAdbRun()) {
        return;
    }

    outLog("get ip...", false);
    beginManagedSequence(AdbSequenceKind::ManualGetIp, ui->serialBox->currentText().trimmed());
    m_sequenceStage = AdbSequenceStage::GetIpIfconfig;
    scheduleSequenceStep();
}

void Dialog::onDeviceConnected(bool success, const QString &serial, const QString &deviceName, const QSize &size)
{
    Q_UNUSED(deviceName);
    if (!success) {
        // 已存在窗口时收到失败（例如服务端二次启动失败），按断开流程清理
        if (m_videoForms.contains(serial)) {
            onDeviceDisconnected(serial);
        }
        return;
    }

    auto videoForm = new VideoForm(ui->framelessCheck->isChecked(), Config::getInstance().getSkin());
    videoForm->setSerial(serial);

    auto device = qsc::IDeviceManage::getInstance().getDevice(serial);
    if (!device) {
        delete videoForm;
        return;
    }
    connect(device.data(), &qsc::IDevice::foregroundPackageChanged, this, &Dialog::onForegroundPackageChanged, Qt::UniqueConnection);
    const QString foregroundPackage = device->getForegroundPackage();
    if (!foregroundPackage.isEmpty()) {
        onForegroundPackageChanged(serial, foregroundPackage);
    }
    device->setUserData(static_cast<void*>(videoForm));
    device->registerDeviceObserver(videoForm);
    m_videoForms.insert(serial, videoForm);
    connect(videoForm, &VideoForm::editKeyMapRequested, this,
            [this](const QString &s) { openKeyMapEditorFor(s); });
    connect(videoForm, &VideoForm::keyMapScriptSaved, this, &Dialog::onKeyMapScriptSaved);
    const QString initialScript = ui->gameBox->currentText().trimmed();
    if (!initialScript.isEmpty()) {
        m_deviceScriptFile.insert(serial, initialScript);
    }

    videoForm->showFPS(ui->fpsCheck->isChecked());
    if (ui->alwaysTopCheck->isChecked()) {
        videoForm->staysOnTop();
    }

#ifndef Q_OS_WIN32
    // must be show before updateShowSize
    videoForm->show();
#endif
    QString name = Config::getInstance().getNickName(serial);
    if (name.isEmpty()) {
        name = Config::getInstance().getTitle();
    }
    videoForm->setWindowTitle(name + "-" + serial);
    const WindowMode windowMode = isMobaScript(getGameScript(ui->gameBox->currentText())) ? WindowMode::ShortSide1080 : WindowMode::Normal;
    videoForm->applyStartupGeometry(size, windowMode);

#ifdef Q_OS_WIN32
    // windows是show太早可以看到resize的过程
    QTimer::singleShot(200, videoForm, [videoForm](){videoForm->show();});
#endif

    GroupController::instance().addDevice(serial);
}

void Dialog::onDeviceDisconnected(QString serial)
{
    m_autoScriptCoordinator.removeDevice(serial);
    m_deviceScriptFile.remove(serial);
    GroupController::instance().removeDevice(serial);
    auto device = qsc::IDeviceManage::getInstance().getDevice(serial);
    QPointer<VideoForm> vf;
    if (m_videoForms.contains(serial)) {
        vf = m_videoForms.take(serial);
    }
    if (!vf && device) {
        vf = static_cast<VideoForm *>(device->getUserData());
    }
    if (device) {
        if (vf) {
            device->deRegisterDeviceObserver(vf);
        }
        if (device->getUserData() == static_cast<void *>(vf.data())) {
            device->setUserData(Q_NULLPTR);
        }
    }
    if (vf) {
        vf->close();
        vf->deleteLater();
    }
}

void Dialog::on_wirelessDisConnectBtn_clicked()
{
    if (checkAdbRun()) {
        return;
    }
    QString addr = ui->deviceIpEdt->text().trimmed();
    outLog("wireless disconnect...", false);
    QStringList adbArgs;
    adbArgs << "disconnect";
    adbArgs << addr;
    m_adb.execute("", adbArgs);
}

void Dialog::on_selectRecordPathBtn_clicked()
{
    QFileDialog::Options options = QFileDialog::DontResolveSymlinks | QFileDialog::ShowDirsOnly;
    QString directory = QFileDialog::getExistingDirectory(this, tr("select path"), "", options);
    ui->recordPathEdt->setText(directory);
}

void Dialog::on_recordPathEdt_textChanged(const QString &arg1)
{
    ui->recordPathEdt->setToolTip(arg1.trimmed());
    ui->notDisplayCheck->setCheckable(!arg1.trimmed().isEmpty());
}

void Dialog::on_adbCommandBtn_clicked()
{
    execAdbCmd();
}

void Dialog::on_stopAdbBtn_clicked()
{
    m_adb.kill();
}

void Dialog::on_clearOut_clicked()
{
    ui->outEdit->clear();
}

void Dialog::on_stopAllServerBtn_clicked()
{
    qsc::IDeviceManage::getInstance().disconnectAllDevice();
}

void Dialog::reloadGameScriptList(bool preserveSelection)
{
    const QString currentScript = ui->gameBox->currentText();
    ui->gameBox->blockSignals(true);
    ui->gameBox->clear();
    QDir dir(getKeyMapPath());
    if (!dir.exists()) {
        outLog("keymap directory not find", true);
        ui->gameBox->setCurrentIndex(-1);
        ui->gameBox->blockSignals(false);
        return;
    }
    dir.setFilter(QDir::Files | QDir::NoSymLinks);
    QFileInfoList list = dir.entryInfoList();
    for (int i = 0; i < list.size(); ++i) {
        ui->gameBox->addItem(list.at(i).fileName());
    }
    if (preserveSelection) {
        const int index = ui->gameBox->findText(currentScript);
        if (index >= 0) {
            ui->gameBox->setCurrentIndex(index);
        }
    } else {
        // 启动时先不默认选中脚本，避免未进入游戏就按第一个脚本初始化窗口尺寸/映射
        ui->gameBox->setCurrentIndex(-1);
    }
    ui->gameBox->blockSignals(false);
}

void Dialog::syncGameScriptUi(const QString &serial, const QString &scriptFile)
{
    if (!scriptFile.isEmpty()) {
        m_deviceScriptFile.insert(serial, scriptFile);
    }
    if (scriptFile.isEmpty() || serial != ui->serialBox->currentText().trimmed()) {
        return;
    }
    if (ui->gameBox->findText(scriptFile) < 0) {
        reloadGameScriptList(true);
    }
    const int index = ui->gameBox->findText(scriptFile);
    if (index >= 0 && ui->gameBox->currentIndex() != index) {
        ui->gameBox->blockSignals(true);
        ui->gameBox->setCurrentIndex(index);
        ui->gameBox->blockSignals(false);
    }
}

void Dialog::applyScriptWindowUi(const QString &serial, const QString &script)
{
    if (!m_videoForms.contains(serial)) {
        return;
    }
    VideoForm *vf = m_videoForms.value(serial);
    if (!vf) {
        return;
    }
    // 只通知窗口模式：MOBA 脚本短边 1080，其它脚本恢复普通模式；几何与 rect 保存归 VideoForm
    vf->setWindowMode(isMobaScript(script) ? WindowMode::ShortSide1080 : WindowMode::Normal);
}

void Dialog::openKeyMapEditorFor(const QString &serial)
{
    VideoForm *videoForm = m_videoForms.value(serial);
    if (!videoForm) {
        return;
    }
    QString fileName = m_deviceScriptFile.value(serial);
    if (fileName.isEmpty()) {
        fileName = ui->gameBox->currentText().trimmed();
    }
    if (fileName.isEmpty()) {
        QMessageBox::information(this, tr("Edit KeyMap"), tr("请先选择要编辑的键位脚本"));
        return;
    }
    const QString script = getGameScript(fileName);
    QJsonParseError jsonError;
    const QJsonDocument doc = QJsonDocument::fromJson(script.toUtf8(), &jsonError);
    if (script.isEmpty() || jsonError.error != QJsonParseError::NoError || !doc.isObject()) {
        QMessageBox::warning(this, tr("Edit KeyMap"),
                             tr("键位脚本不是有效的 JSON：%1").arg(fileName));
        return;
    }
    videoForm->openKeyMapEditor(getKeyMapPath() + "/" + fileName, script);
}

void Dialog::onKeyMapScriptSaved(const QString &serial, const QString &filePath, const QString &scriptText)
{
    const QString fileName = QFileInfo(filePath).fileName();
    m_deviceScriptFile.insert(serial, fileName);
    auto device = qsc::IDeviceManage::getInstance().getDevice(serial);
    if (device) {
        device->updateScript(scriptText);
    }
    applyScriptWindowUi(serial, scriptText);
    m_autoScriptCoordinator.onScriptAppliedManually(serial, fileName);
    outLog(QString("keymap script saved: %1").arg(fileName), true);
}

void Dialog::on_refreshGameScriptBtn_clicked()
{
    reloadGameScriptList(true);
}

void Dialog::on_applyScriptBtn_clicked()
{
    const QString curSerial = ui->serialBox->currentText().trimmed();
    auto device = qsc::IDeviceManage::getInstance().getDevice(curSerial);
    const QString script = getGameScript(ui->gameBox->currentText());

    if (!device) {
        // 尚未连接：连接时 onDeviceConnected 会按当前脚本设置窗口短边 1080
        return;
    }

    m_autoScriptCoordinator.onScriptAppliedManually(curSerial, ui->gameBox->currentText().trimmed());
    if (!curSerial.isEmpty() && !ui->gameBox->currentText().trimmed().isEmpty()) {
        m_deviceScriptFile.insert(curSerial, ui->gameBox->currentText().trimmed());
    }

    device->updateScript(script);
    applyScriptWindowUi(curSerial, script);
}

void Dialog::on_recordScreenCheck_clicked(bool checked)
{
    if (!checked) {
        return;
    }

    QString fileDir(ui->recordPathEdt->text().trimmed());
    if (fileDir.isEmpty()) {
        qWarning() << "please select record save path!!!";
        ui->recordScreenCheck->setChecked(false);
    }
}

void Dialog::on_usbConnectBtn_clicked()
{
    startOneClickConnect(false);
}

int Dialog::findDeviceFromeSerialBox(bool wifi)
{
    int fallback = -1;
    for (int i = 0; i < ui->serialBox->count(); ++i) {
        const QString serial = ui->serialBox->itemText(i);
        const DeviceTransport transport = m_transportKinds.value(serial, initialTransportForSerial(serial));
        if (!wifi) {
            // USB（以及未探测成功的非网络序列号）优先
            if (DeviceTransport::Usb == transport || !isNetworkAdbSerial(serial)) {
                return i;
            }
            continue;
        }
        // 无线一键连接的目标应为 wlan0；已识别的有线地址绝不能被选中
        if (DeviceTransport::Wifi == transport) {
            return i;
        }
        if (fallback < 0 && isNetworkAdbSerial(serial) && DeviceTransport::Wired != transport) {
            fallback = i;
        }
    }
    return wifi ? fallback : -1;
}

void Dialog::on_wifiConnectBtn_clicked()
{
    startOneClickConnect(true);
}

void Dialog::on_connectedPhoneList_itemDoubleClicked(QListWidgetItem *item)
{
    const int row = ui->connectedPhoneList->row(item);
    if (row < 0 || row >= ui->serialBox->count()) {
        return;
    }
    ui->serialBox->setCurrentIndex(row);
    m_selectedSerial = ui->serialBox->currentText();
    m_userSelectedSerial = true;
    on_startServerBtn_clicked();
}

void Dialog::on_historyAddressList_itemDoubleClicked(QListWidgetItem *item)
{
    int row = ui->historyAddressList->row(item);  // 获取行下标
    History::Address address = History::getInstance().getHistories()[row];
    ui->deviceIpEdt->setText(address.ip);
    ui->devicePortEdt->setText(QString::number(address.port));
    on_wirelessConnectBtn_clicked();
    // 连接成功后会自动更新设备列表
}

void Dialog::on_updateNameBtn_clicked()
{
    if (ui->serialBox->count() != 0) {
        if (ui->userNameEdt->text().isEmpty()) {
            Config::getInstance().setNickName(ui->serialBox->currentText(), "Phone");
        } else {
            Config::getInstance().setNickName(ui->serialBox->currentText(), ui->userNameEdt->text());
        }

        on_updateDevice_clicked();

        qDebug() << "Update OK!";
    } else {
        qWarning() << "No device is connected!";
    }
}

void Dialog::on_useSingleModeCheck_clicked()
{
    if (ui->useSingleModeCheck->isChecked()) {
        ui->rightWidget->hide();
    } else {
        ui->rightWidget->show();
    }

    adjustSize();
}

void Dialog::on_serialBox_currentIndexChanged(const QString &arg1)
{
    ui->userNameEdt->setText(Config::getInstance().getNickName(arg1));
    const QString currentScript = m_autoScriptCoordinator.currentScript(arg1);
    if (!currentScript.isEmpty()) {
        syncGameScriptUi(arg1, currentScript);
    }
}

quint32 Dialog::getBitRate()
{
    return ui->bitRateEdit->text().trimmed().toUInt() *
            (ui->bitRateBox->currentText() == QString("Mbps") ? 1000000 : 1000);
}

const QString &Dialog::getServerPath()
{
    static QString serverPath;
    if (serverPath.isEmpty()) {
        serverPath = QString::fromLocal8Bit(qgetenv("QTSCRCPY_SERVER_PATH"));
        QFileInfo fileInfo(serverPath);
        if (serverPath.isEmpty() || !fileInfo.isFile()) {
            serverPath = QCoreApplication::applicationDirPath() + "/scrcpy-server";
        }
    }
    return serverPath;
}

void Dialog::on_startAudioBtn_clicked()
{
    if (ui->serialBox->count() == 0) {
        qWarning() << "No device is connected!";
        return;
    }

    m_audioOutput.start(ui->serialBox->currentText(), 28200);
}

void Dialog::on_stopAudioBtn_clicked()
{
    m_audioOutput.stop();
}

void Dialog::on_installSndcpyBtn_clicked()
{
    if (ui->serialBox->count() == 0) {
        qWarning() << "No device is connected!";
        return;
    }
    m_audioOutput.installonly(ui->serialBox->currentText(), 28200);
}

void Dialog::on_autoUpdatecheckBox_toggled(bool checked)
{
    if (checked && m_sequenceKind == AdbSequenceKind::None) {
        m_autoUpdatetimer.start(5000);
    } else {
        m_autoUpdatetimer.stop();
    }
}

void Dialog::onForegroundPackageChanged(const QString &serial, const QString &packageName)
{
    m_autoScriptCoordinator.onForegroundPackageChanged(serial, packageName);
}
