#include "videoactioncontroller.h"

#include <QCoreApplication>
#include <QDropEvent>
#include <QFileInfo>
#include <QMessageBox>
#include <QMimeData>
#include <QShortcut>
#include <QUrl>
#include <utility>

#include "config.h"
#include "../QtScrcpyCore/include/QtScrcpyCore.h"

VideoActionController::VideoActionController(QWidget *host, WindowActions actions)
    : m_host(host), m_actions(std::move(actions))
{
}

void VideoActionController::setSerial(const QString &serial)
{
    m_serial = serial;
}

void VideoActionController::installShortcut()
{
    QShortcut *shortcut = nullptr;

    // switchFullScreen
    shortcut = new QShortcut(QKeySequence("Ctrl+Alt+f"), m_host);
    shortcut->setAutoRepeat(false);
    QObject::connect(shortcut, &QShortcut::activated, m_host, [this]() {
        auto device = qsc::IDeviceManage::getInstance().getDevice(m_serial);
        if (!device) {
            return;
        }
        if (m_actions.switchFullScreen) {
            m_actions.switchFullScreen();
        }
    });

    // resizeSquare
    shortcut = new QShortcut(QKeySequence("Ctrl+g"), m_host);
    shortcut->setAutoRepeat(false);
    QObject::connect(shortcut, &QShortcut::activated, m_host, [this]() {
        if (m_actions.resizeSquare) {
            m_actions.resizeSquare();
        }
    });

    // removeBlackRect
    shortcut = new QShortcut(QKeySequence("Ctrl+w"), m_host);
    shortcut->setAutoRepeat(false);
    QObject::connect(shortcut, &QShortcut::activated, m_host, [this]() {
        if (m_actions.removeBlackRect) {
            m_actions.removeBlackRect();
        }
    });

    // postGoHome
    shortcut = new QShortcut(QKeySequence("Ctrl+h"), m_host);
    shortcut->setAutoRepeat(false);
    QObject::connect(shortcut, &QShortcut::activated, m_host, [this]() {
        auto device = qsc::IDeviceManage::getInstance().getDevice(m_serial);
        if (!device) {
            return;
        }
        device->postGoHome();
    });

    // postGoBack
    shortcut = new QShortcut(QKeySequence("Ctrl+b"), m_host);
    shortcut->setAutoRepeat(false);
    QObject::connect(shortcut, &QShortcut::activated, m_host, [this]() {
        auto device = qsc::IDeviceManage::getInstance().getDevice(m_serial);
        if (!device) {
            return;
        }
        device->postGoBack();
    });

    // postAppSwitch
    shortcut = new QShortcut(QKeySequence("Ctrl+s"), m_host);
    shortcut->setAutoRepeat(false);
    QObject::connect(shortcut, &QShortcut::activated, m_host, [this]() {
        auto device = qsc::IDeviceManage::getInstance().getDevice(m_serial);
        if (!device) {
            return;
        }
        emit device->postAppSwitch();
    });

    // postGoMenu
    shortcut = new QShortcut(QKeySequence("Ctrl+m"), m_host);
    shortcut->setAutoRepeat(false);
    QObject::connect(shortcut, &QShortcut::activated, m_host, [this]() {
        auto device = qsc::IDeviceManage::getInstance().getDevice(m_serial);
        if (!device) {
            return;
        }
        device->postGoMenu();
    });

    // postVolumeUp
    shortcut = new QShortcut(QKeySequence("Ctrl+up"), m_host);
    QObject::connect(shortcut, &QShortcut::activated, m_host, [this]() {
        auto device = qsc::IDeviceManage::getInstance().getDevice(m_serial);
        if (!device) {
            return;
        }
        emit device->postVolumeUp();
    });

    // postVolumeDown
    shortcut = new QShortcut(QKeySequence("Ctrl+down"), m_host);
    QObject::connect(shortcut, &QShortcut::activated, m_host, [this]() {
        auto device = qsc::IDeviceManage::getInstance().getDevice(m_serial);
        if (!device) {
            return;
        }
        emit device->postVolumeDown();
    });

    // postPower
    shortcut = new QShortcut(QKeySequence("Ctrl+p"), m_host);
    shortcut->setAutoRepeat(false);
    QObject::connect(shortcut, &QShortcut::activated, m_host, [this]() {
        auto device = qsc::IDeviceManage::getInstance().getDevice(m_serial);
        if (!device) {
            return;
        }
        emit device->postPower();
    });

    shortcut = new QShortcut(QKeySequence("Ctrl+o"), m_host);
    shortcut->setAutoRepeat(false);
    QObject::connect(shortcut, &QShortcut::activated, m_host, [this]() {
        auto device = qsc::IDeviceManage::getInstance().getDevice(m_serial);
        if (!device) {
            return;
        }
        emit device->setScreenPowerMode(false);
    });

    // expandNotificationPanel
    shortcut = new QShortcut(QKeySequence("Ctrl+n"), m_host);
    shortcut->setAutoRepeat(false);
    QObject::connect(shortcut, &QShortcut::activated, m_host, [this]() {
        auto device = qsc::IDeviceManage::getInstance().getDevice(m_serial);
        if (!device) {
            return;
        }
        emit device->expandNotificationPanel();
    });

    // collapsePanel
    shortcut = new QShortcut(QKeySequence("Ctrl+Shift+n"), m_host);
    shortcut->setAutoRepeat(false);
    QObject::connect(shortcut, &QShortcut::activated, m_host, [this]() {
        auto device = qsc::IDeviceManage::getInstance().getDevice(m_serial);
        if (!device) {
            return;
        }
        emit device->collapsePanel();
    });

    // copy
    shortcut = new QShortcut(QKeySequence("Ctrl+c"), m_host);
    shortcut->setAutoRepeat(false);
    QObject::connect(shortcut, &QShortcut::activated, m_host, [this]() {
        auto device = qsc::IDeviceManage::getInstance().getDevice(m_serial);
        if (!device) {
            return;
        }
        emit device->postCopy();
    });

    // cut
    shortcut = new QShortcut(QKeySequence("Ctrl+x"), m_host);
    shortcut->setAutoRepeat(false);
    QObject::connect(shortcut, &QShortcut::activated, m_host, [this]() {
        auto device = qsc::IDeviceManage::getInstance().getDevice(m_serial);
        if (!device) {
            return;
        }
        emit device->postCut();
    });

    // clipboardPaste
    shortcut = new QShortcut(QKeySequence("Ctrl+v"), m_host);
    shortcut->setAutoRepeat(false);
    QObject::connect(shortcut, &QShortcut::activated, m_host, [this]() {
        auto device = qsc::IDeviceManage::getInstance().getDevice(m_serial);
        if (!device) {
            return;
        }
        emit device->setDeviceClipboard();
    });

    // setDeviceClipboard
    shortcut = new QShortcut(QKeySequence("Ctrl+Shift+v"), m_host);
    shortcut->setAutoRepeat(false);
    QObject::connect(shortcut, &QShortcut::activated, m_host, [this]() {
        auto device = qsc::IDeviceManage::getInstance().getDevice(m_serial);
        if (!device) {
            return;
        }
        emit device->clipboardPaste();
    });
}

void VideoActionController::handleDrop(QDropEvent *event)
{
    auto device = qsc::IDeviceManage::getInstance().getDevice(m_serial);
    if (!device) {
        return;
    }
    const QMimeData *qm = event->mimeData();
    QList<QUrl> urls = qm->urls();

    for (const QUrl &url : urls) {
        QString file = url.toLocalFile();
        QFileInfo fileInfo(file);

        if (!fileInfo.exists()) {
            QMessageBox::warning(m_host, "QtScrcpy",
                                 QCoreApplication::translate("VideoForm", "file does not exist"), QMessageBox::Ok);
            continue;
        }

        if (fileInfo.isFile() && fileInfo.suffix() == "apk") {
            emit device->installApkRequest(file);
            continue;
        }
        emit device->pushFileRequest(file, Config::getInstance().getPushFilePath() + fileInfo.fileName());
    }
}
