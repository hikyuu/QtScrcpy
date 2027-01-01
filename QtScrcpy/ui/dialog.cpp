#include <QColor>
#include <QCoreApplication>
#include <QDebug>
#include <QFileDialog>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonParseError>
#include <QKeyEvent>
#include <QLineEdit>
#include <QSignalBlocker>
#include <QTimer>

#include "config.h"
#include "dialog.h"
#include "ui_dialog.h"
#include "adbsequencer.h"
#include "connectparams.h"
#include "devicelistmodel.h"
#include "scriptpanel.h"
#include "theme.h"
#include "videoform.h"
#include "windowgeometry.h"
#include "keymap.h"
#include "widgets/simplemodewidget.h"
#include "widgets/startconfigwidget.h"
#include "widgets/usbconnectwidget.h"
#include "widgets/wirelesswidget.h"
#include "../cli/clicontroller.h"
#include "../groupcontroller/groupcontroller.h"
#include "history.h"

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
              [this](const QString &serial, const QString &scriptFile) {
                  if (m_keyMapPanel) {
                      m_keyMapPanel->syncGameScriptUi(serial, scriptFile);
                  }
              },
              [this](const QString &message) {
                  qInfo() << message;
                  outLog(message);
              },
          })
{
    ui->setupUi(this);
    connect(&m_logBuffer, &LogBuffer::batchReady, this, [this](const QString &batch) {
        ui->outEdit->append(batch);
    });

    // 提升子控件的交互信号统一在 Dialog 显式连接到原有槽（原 on_<objectName>_clicked 自动连接随控件下移失效）
    connect(ui->simpleGroupBox, &SimpleModeWidget::wifiConnectRequested, this, &Dialog::on_wifiConnectBtn_clicked);
    connect(ui->simpleGroupBox, &SimpleModeWidget::usbConnectRequested, this, &Dialog::on_usbConnectBtn_clicked);
    connect(ui->simpleGroupBox, &SimpleModeWidget::autoUpdateToggled, this, &Dialog::on_autoUpdatecheckBox_toggled);
    connect(ui->simpleGroupBox, &SimpleModeWidget::phoneActivated, this, &Dialog::onPhoneActivated);
    connect(ui->configGroupBox, &StartConfigWidget::selectRecordPathRequested, this, &Dialog::on_selectRecordPathBtn_clicked);
    connect(ui->configGroupBox, &StartConfigWidget::recordScreenClicked, this, &Dialog::on_recordScreenCheck_clicked);
    connect(ui->configGroupBox, &StartConfigWidget::scriptRefreshRequested, this, &Dialog::on_refreshGameScriptBtn_clicked);
    connect(ui->configGroupBox, &StartConfigWidget::scriptApplyRequested, this, &Dialog::on_applyScriptBtn_clicked);
    connect(ui->usbGroupBox, &UsbConnectWidget::updateNameRequested, this, &Dialog::on_updateNameBtn_clicked);
    connect(ui->usbGroupBox, &UsbConnectWidget::startServerRequested, this, &Dialog::on_startServerBtn_clicked);
    connect(ui->usbGroupBox, &UsbConnectWidget::stopServerRequested, this, &Dialog::on_stopServerBtn_clicked);
    connect(ui->usbGroupBox, &UsbConnectWidget::stopAllServerRequested, this, &Dialog::on_stopAllServerBtn_clicked);
    connect(ui->usbGroupBox, &UsbConnectWidget::updateDeviceRequested, this, &Dialog::on_updateDevice_clicked);
    connect(ui->usbGroupBox, &UsbConnectWidget::getIpRequested, this, &Dialog::on_getIPBtn_clicked);
    connect(ui->usbGroupBox, &UsbConnectWidget::startAdbdRequested, this, &Dialog::on_startAdbdBtn_clicked);
    connect(ui->usbGroupBox, &UsbConnectWidget::installSndcpyRequested, this, &Dialog::on_installSndcpyBtn_clicked);
    connect(ui->usbGroupBox, &UsbConnectWidget::startAudioRequested, this, &Dialog::on_startAudioBtn_clicked);
    connect(ui->usbGroupBox, &UsbConnectWidget::stopAudioRequested, this, &Dialog::on_stopAudioBtn_clicked);
    connect(ui->usbGroupBox, &UsbConnectWidget::serialChanged, this, &Dialog::on_serialBox_currentIndexChanged);
    connect(ui->usbGroupBox, &UsbConnectWidget::serialActivated, this, [this](const QString &serial) {
        if (m_deviceList) {
            m_deviceList->setSelectedSerial(serial, true);
        }
    });
    connect(ui->wirelessGroupBox, &WirelessWidget::connectRequested, this, &Dialog::on_wirelessConnectBtn_clicked);
    connect(ui->wirelessGroupBox, &WirelessWidget::disconnectRequested, this, &Dialog::on_wirelessDisConnectBtn_clicked);

    initUI();

    // 键位脚本面板：列表刷新/同步与每设备当前脚本记录
    m_keyMapPanel = new KeyMapPanel(ui->configGroupBox->scriptComboBox(), this);
    m_keyMapPanel->setCurrentSerialProvider([this]() { return ui->usbGroupBox->currentSerialTrimmed(); });
    connect(m_keyMapPanel, &KeyMapPanel::logMessage, this, [this](const QString &log, bool newLine) {
        outLog(log, newLine);
    });
    connect(m_keyMapPanel, &KeyMapPanel::scriptSaved, this,
            [this](const QString &serial, const QString &fileName, const QString &scriptText) {
                auto device = qsc::IDeviceManage::getInstance().getDevice(serial);
                if (device) {
                    device->updateScript(scriptText);
                }
                applyScriptWindowUi(serial, scriptText);
                m_autoScriptCoordinator.onScriptAppliedManually(serial, fileName);
            });
    m_keyMapPanel->reloadGameScriptList(false);

    updateBootConfig(true);

    History::getInstance().loadHistoryAddress();
    ui->historyAddressList->clear();
    for (auto &item : History::getInstance().getHistories()) {
        ui->historyAddressList->addItem(item.ip + ":" + QString::number(item.port));
    }
    if (ui->historyAddressList->count() == 0) {
        auto *placeholder = new QListWidgetItem(tr("No recent addresses"), ui->historyAddressList);
        placeholder->setFlags(Qt::NoItemFlags);
        placeholder->setForeground(QColor("#5E6F75"));
        placeholder->setTextAlignment(Qt::AlignCenter);
    }

    on_useSingleModeCheck_clicked();

    // 设备列表控制器：传输类型探测与排序、用户选择状态；列表变化后由 Dialog 重建 UI
    m_deviceList = new DeviceListController(this);
    connect(m_deviceList, &DeviceListController::devicesChanged, this, &Dialog::refreshDeviceListDisplay);

    // adb 异步状态机：不读写 UI，通过 Host 回调读取当前设备/IP/端口，通过信号通知 Dialog
    m_adbSequencer = new AdbSequencer(this);
    AdbSequencer::Host host;
    host.currentSerial = [this]() { return ui->usbGroupBox->currentSerialTrimmed(); };
    host.currentIp = [this]() { return ui->wirelessGroupBox->ip().trimmed(); };
    host.wirelessPort = [this]() { return ui->wirelessGroupBox->effectivePort(); };
    host.findDeviceIndex = [this](bool wifi) { return m_deviceList->findDeviceFromSerialBox(wifi); };
    host.findSerialIndex = [this](const QString &serial) { return ui->usbGroupBox->serialIndex(serial); };
    host.serialAt = [this](int index) { return ui->usbGroupBox->serialAt(index); };
    m_adbSequencer->setHost(host);
    connect(m_adbSequencer, &AdbSequencer::logMessage, this, [this](const QString &log, bool newLine) {
        outLog(log, newLine);
    });
    connect(m_adbSequencer, &AdbSequencer::ipResolved, this, [this](const QString &ip) {
        ui->wirelessGroupBox->setIp(ip);
    });
    connect(m_adbSequencer, &AdbSequencer::devicesUpdated, this, [this](const QStringList &serials) {
        m_deviceList->updateDeviceSerials(serials);
    });
    connect(m_adbSequencer, &AdbSequencer::startServerRequested, this, &Dialog::on_startServerBtn_clicked);
    connect(m_adbSequencer, &AdbSequencer::deviceSelected, this, [this](const QString &serial) {
        const int index = ui->usbGroupBox->serialIndex(serial);
        if (index >= 0) {
            ui->usbGroupBox->setCurrentIndex(index);
        }
        m_deviceList->setSelectedSerial(serial, true);
    });

    on_updateDevice_clicked();
    m_adbSequencer->setAutoUpdateEnabled(ui->simpleGroupBox->isAutoUpdateChecked());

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

QString Dialog::currentSerial() const
{
    return ui->usbGroupBox->currentSerialTrimmed();
}

void Dialog::initUI()
{
    setAttribute(Qt::WA_DeleteOnClose);
    //setWindowFlags(windowFlags() | Qt::WindowMinimizeButtonHint | Qt::WindowCloseButtonHint | Qt::CustomizeWindowHint);

    setWindowTitle(Config::getInstance().getTitle());

    // 品牌标识与版本号（版本信息放在徽标 tooltip 中）
    ui->brandBadge->setToolTip(QStringLiteral("QtScrcpy %1").arg(QCoreApplication::applicationVersion()));

    // 主题开关：回填当前主题（不触发二次应用）
    {
        const QSignalBlocker blocker(ui->lightThemeCheck);
        ui->lightThemeCheck->setChecked(Config::getInstance().getTheme() == QLatin1String("light"));
    }

    // 左侧连接区 : 右侧配置/终端区 = 5 : 6
    if (ui->contentLayout) {
        ui->contentLayout->setStretch(0, 5);
        ui->contentLayout->setStretch(1, 6);
    }

    // 回车直接执行 adb 命令
    connect(ui->adbCommandEdt, &QLineEdit::returnPressed, this, &Dialog::on_adbCommandBtn_clicked);

#ifdef Q_OS_WIN32
    // 预创建原生窗口句柄，使标题栏在首帧显示前就套用当前主题配色
    winId();
#endif
    Theme::applyTitleBar(this);
}

UserBootConfig Dialog::bootConfigFromUi()
{
    UserBootConfig config;
    config.bitRate = getBitRate();
    config.maxSizeIndex = ui->configGroupBox->maxSizeIndex();
    config.recordFormatIndex = ui->configGroupBox->recordFormatIndex();
    config.recordPath = ui->configGroupBox->recordPath();
    config.lockOrientationIndex = ui->configGroupBox->lockOrientationIndex();
    config.recordScreen = ui->configGroupBox->isRecordScreen();
    config.recordBackground = ui->configGroupBox->isBackgroundRecord();
    config.reverseConnect = ui->configGroupBox->isReverseConnect();
    config.showFPS = ui->configGroupBox->isShowFps();
    config.windowOnTop = ui->configGroupBox->isAlwaysOnTop();
    config.autoOffScreen = ui->configGroupBox->isCloseScreen();
    config.framelessWindow = ui->configGroupBox->isFrameless();
    config.keepAlive = ui->configGroupBox->isStayAwake();
    config.simpleMode = ui->useSingleModeCheck->isChecked();
    config.autoUpdateDevice = ui->simpleGroupBox->isAutoUpdateChecked();
    return config;
}

void Dialog::updateBootConfig(bool toView)
{
    if (toView) {
        UserBootConfig config = Config::getInstance().getUserBootConfig();

        ui->configGroupBox->applyBitRate(config.bitRate);
        ui->configGroupBox->setMaxSizeIndex(config.maxSizeIndex);
        ui->configGroupBox->setRecordFormatIndex(config.recordFormatIndex);
        ui->configGroupBox->setRecordPath(config.recordPath);
        ui->configGroupBox->setLockOrientationIndex(config.lockOrientationIndex);
        ui->configGroupBox->setFrameless(config.framelessWindow);
        ui->configGroupBox->setRecordScreen(config.recordScreen);
        ui->configGroupBox->setBackgroundRecord(config.recordBackground);
        ui->configGroupBox->setReverseConnect(config.reverseConnect);
        ui->configGroupBox->setShowFps(config.showFPS);
        ui->configGroupBox->setAlwaysOnTop(config.windowOnTop);
        ui->configGroupBox->setCloseScreen(config.autoOffScreen);
        ui->configGroupBox->setStayAwake(config.keepAlive);
        ui->useSingleModeCheck->setChecked(config.simpleMode);
        ui->simpleGroupBox->setAutoUpdateChecked(config.autoUpdateDevice);
    } else {
        Config::getInstance().setUserBootConfig(bootConfigFromUi());
    }
}

QString Dialog::getGameScript(const QString &fileName)
{
    return m_keyMapPanel ? m_keyMapPanel->getGameScript(fileName) : QString();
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

void Dialog::refreshDeviceListDisplay()
{
    const QStringList sorted = m_deviceList->sortedSerials();
    const QString preferred = m_deviceList->preferredSerial();
    QStringList displayTexts;
    for (const QString &serial : sorted) {
        displayTexts << m_deviceList->displayText(serial);
    }
    int index = preferred.isEmpty() ? -1 : sorted.indexOf(preferred);
    if (index < 0 && !sorted.isEmpty()) {
        index = 0;
    }
    ui->usbGroupBox->setSerialList(sorted, index);
    ui->simpleGroupBox->setPhoneList(displayTexts);
    const QString current = ui->usbGroupBox->currentSerial();
    if (!current.isEmpty()) {
        on_serialBox_currentIndexChanged(current);
    }
}

void Dialog::on_updateDevice_clicked()
{
    m_adbSequencer->refreshDevices();
}

void Dialog::on_startServerBtn_clicked()
{
    outLog("start server...", false);

    qsc::IDeviceManage::getInstance().connectDevice(buildDeviceParams(currentSerial()));
}

qsc::DeviceParams Dialog::buildDeviceParams(const QString &serial)
{
    return connectparams::buildDeviceParams(serial, bootConfigFromUi(),
                                            ui->configGroupBox->maxSizeText(),
                                            ui->configGroupBox->recordFormatText(),
                                            getGameScript(ui->configGroupBox->currentScriptText()));
}

void Dialog::on_stopServerBtn_clicked()
{
    if (qsc::IDeviceManage::getInstance().disconnectDevice(ui->usbGroupBox->currentSerialTrimmed())) {
        outLog("stop server");
    }
}

void Dialog::on_wirelessConnectBtn_clicked()
{
    m_adbSequencer->connectWireless();
}

void Dialog::on_startAdbdBtn_clicked()
{
    m_adbSequencer->startAdbd();
}

void Dialog::outLog(const QString &log, bool newLine)
{
    m_logBuffer.append(log, newLine);
}

bool Dialog::filterLog(const QString &log)
{
    return LogBuffer::filterLog(log);
}

void Dialog::on_getIPBtn_clicked()
{
    m_adbSequencer->getDeviceIp();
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

    auto videoForm = new VideoForm(ui->configGroupBox->isFrameless(), Config::getInstance().getSkin());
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
    connect(videoForm, &VideoForm::keyMapScriptSaved, m_keyMapPanel, &KeyMapPanel::onKeyMapScriptSaved);
    const QString initialScript = ui->configGroupBox->currentScriptText().trimmed();
    if (!initialScript.isEmpty()) {
        m_keyMapPanel->rememberDeviceScript(serial, initialScript);
    }

    videoForm->showFPS(ui->configGroupBox->isShowFps());
    if (ui->configGroupBox->isAlwaysOnTop()) {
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
    const WindowMode windowMode = isMobaScript(getGameScript(ui->configGroupBox->currentScriptText())) ? WindowMode::ShortSide1080 : WindowMode::Normal;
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
    m_keyMapPanel->removeDevice(serial);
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
    m_adbSequencer->disconnectWireless();
}

void Dialog::on_selectRecordPathBtn_clicked()
{
    QFileDialog::Options options = QFileDialog::DontResolveSymlinks | QFileDialog::ShowDirsOnly;
    QString directory = QFileDialog::getExistingDirectory(this, tr("select path"), "", options);
    ui->configGroupBox->setRecordPath(directory);
}

void Dialog::on_adbCommandBtn_clicked()
{
    m_adbSequencer->execAdbCommand(ui->adbCommandEdt->text().trimmed());
}

void Dialog::on_stopAdbBtn_clicked()
{
    m_adbSequencer->killAdb();
}

void Dialog::on_clearOut_clicked()
{
    ui->outEdit->clear();
}

void Dialog::on_stopAllServerBtn_clicked()
{
    qsc::IDeviceManage::getInstance().disconnectAllDevice();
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
    const QString fileName = m_keyMapPanel->scriptFileFor(serial);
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

void Dialog::on_refreshGameScriptBtn_clicked()
{
    m_keyMapPanel->reloadGameScriptList(true);
}

void Dialog::on_applyScriptBtn_clicked()
{
    const QString curSerial = ui->usbGroupBox->currentSerialTrimmed();
    auto device = qsc::IDeviceManage::getInstance().getDevice(curSerial);

    if (!device) {
        // 尚未连接：连接时 onDeviceConnected 会按当前脚本设置窗口短边 1080
        return;
    }

    const QString fileName = m_keyMapPanel->currentScriptFile();
    m_autoScriptCoordinator.onScriptAppliedManually(curSerial, fileName);
    const QString script = m_keyMapPanel->applyCurrentScript(curSerial);
    device->updateScript(script);
    applyScriptWindowUi(curSerial, script);
}

void Dialog::on_recordScreenCheck_clicked(bool checked)
{
    if (!checked) {
        return;
    }

    QString fileDir(ui->configGroupBox->recordPath().trimmed());
    if (fileDir.isEmpty()) {
        qWarning() << "please select record save path!!!";
        ui->configGroupBox->setRecordScreen(false);
    }
}

void Dialog::on_usbConnectBtn_clicked()
{
    m_adbSequencer->startOneClickConnect(false);
}

void Dialog::on_wifiConnectBtn_clicked()
{
    m_adbSequencer->startOneClickConnect(true);
}

void Dialog::onPhoneActivated(int row)
{
    if (row < 0 || row >= ui->usbGroupBox->serialCount()) {
        return;
    }
    ui->usbGroupBox->setCurrentIndex(row);
    m_deviceList->setSelectedSerial(ui->usbGroupBox->currentSerial(), true);
    on_startServerBtn_clicked();
}

void Dialog::on_historyAddressList_itemDoubleClicked(QListWidgetItem *item)
{
    int row = ui->historyAddressList->row(item);  // 获取行下标
    const auto &histories = History::getInstance().getHistories();
    if (row < 0 || row >= histories.size()) {
        return;
    }
    History::Address address = histories[row];
    ui->wirelessGroupBox->setIp(address.ip);
    ui->wirelessGroupBox->setPort(QString::number(address.port));
    on_wirelessConnectBtn_clicked();
    // 连接成功后会自动更新设备列表
}

void Dialog::on_updateNameBtn_clicked()
{
    if (ui->usbGroupBox->serialCount() != 0) {
        const QString serial = ui->usbGroupBox->currentSerial();
        if (ui->usbGroupBox->userNameText().isEmpty()) {
            Config::getInstance().setNickName(serial, "Phone");
        } else {
            Config::getInstance().setNickName(serial, ui->usbGroupBox->userNameText());
        }

        on_updateDevice_clicked();

        qDebug() << "Update OK!";
    } else {
        qWarning() << "No device is connected!";
    }
}

void Dialog::on_useSingleModeCheck_clicked()
{
    const bool simple = ui->useSingleModeCheck->isChecked();
    // 精简模式：左侧仅保留一键连接面板；右侧保留终端，隐藏启动配置
    ui->simpleGroupBox->setVisible(simple);
    ui->usbGroupBox->setVisible(!simple);
    ui->wirelessGroupBox->setVisible(!simple);
    ui->historyGroupBox->setVisible(!simple);
    ui->configGroupBox->setVisible(!simple);
}

void Dialog::on_lightThemeCheck_toggled(bool checked)
{
    const QString themeName = checked ? QStringLiteral("light") : QStringLiteral("dark");
    Config::getInstance().setTheme(themeName);
    Theme::apply(themeName);
}

void Dialog::on_serialBox_currentIndexChanged(const QString &arg1)
{
    ui->usbGroupBox->setUserNameText(Config::getInstance().getNickName(arg1));
    const QString currentScript = m_autoScriptCoordinator.currentScript(arg1);
    if (!currentScript.isEmpty()) {
        m_keyMapPanel->syncGameScriptUi(arg1, currentScript);
    }
}

quint32 Dialog::getBitRate()
{
    return ui->configGroupBox->bitRate();
}

void Dialog::on_startAudioBtn_clicked()
{
    if (ui->usbGroupBox->serialCount() == 0) {
        qWarning() << "No device is connected!";
        return;
    }

    m_audioOutput.start(ui->usbGroupBox->currentSerial(), 28200);
}

void Dialog::on_stopAudioBtn_clicked()
{
    m_audioOutput.stop();
}

void Dialog::on_installSndcpyBtn_clicked()
{
    if (ui->usbGroupBox->serialCount() == 0) {
        qWarning() << "No device is connected!";
        return;
    }
    m_audioOutput.installonly(ui->usbGroupBox->currentSerial(), 28200);
}

void Dialog::on_autoUpdatecheckBox_toggled(bool checked)
{
    if (m_adbSequencer) {
        m_adbSequencer->setAutoUpdateEnabled(checked);
    }
}

void Dialog::onForegroundPackageChanged(const QString &serial, const QString &packageName)
{
    m_autoScriptCoordinator.onForegroundPackageChanged(serial, packageName);
}
