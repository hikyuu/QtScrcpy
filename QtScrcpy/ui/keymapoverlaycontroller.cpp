#include "keymapoverlaycontroller.h"

#include <utility>

#include "keymapeditor.h"
#include "maskwidget.h"
#include "../QtScrcpyCore/include/QtScrcpyCore.h"

KeyMapOverlayController::KeyMapOverlayController(QWidget *host, std::function<QRect()> videoRect, QObject *parent)
    : QObject(parent), m_host(host), m_videoRect(std::move(videoRect))
{
}

KeyMapOverlayController::~KeyMapOverlayController()
{
    if (m_maskWidget) {
        m_maskWidget->hide();
        delete m_maskWidget.data();
        m_maskWidget = nullptr;
    }
    if (m_keyMapEditor) {
        m_keyMapEditor->hide();
        delete m_keyMapEditor.data();
        m_keyMapEditor = nullptr;
    }
}

void KeyMapOverlayController::setSerial(const QString &serial)
{
    m_serial = serial;
    auto device = qsc::IDeviceManage::getInstance().getDevice(m_serial);
    if (device) {
        connect(device.data(), &qsc::IDevice::keyMapChanged, this, &KeyMapOverlayController::invalidateMask, Qt::UniqueConnection);
        // 设备销毁时转换器/keymap 随之失效，兜底丢弃遮罩层
        connect(device.data(), &QObject::destroyed, this, &KeyMapOverlayController::invalidateMask, Qt::UniqueConnection);
    }
}

void KeyMapOverlayController::invalidateMask()
{
    if (!m_maskWidget) {
        return;
    }
    m_maskWidget->hide();
    m_maskWidget->deleteLater();
    m_maskWidget = nullptr;
}

void KeyMapOverlayController::toggleMask()
{
    auto device = qsc::IDeviceManage::getInstance().getDevice(m_serial);
    if (!device) {
        return;
    }
    // setSerial 时设备可能尚未注册，这里再兜底建立一次唯一连接
    connect(device.data(), &qsc::IDevice::keyMapChanged, this, &KeyMapOverlayController::invalidateMask, Qt::UniqueConnection);
    connect(device.data(), &QObject::destroyed, this, &KeyMapOverlayController::invalidateMask, Qt::UniqueConnection);

    const KeyMap *keyMap = device->keyMap();
    if (!keyMap) {
        // 当前不是带键位脚本的转换器（普通模式），保持旧行为：不创建/不切换遮罩
        return;
    }
    if (!m_maskWidget) {
        m_maskWidget = new MaskWidget(m_host, keyMap);
    } else {
        m_maskWidget->setKeyMap(keyMap);
    }
    m_maskWidget->setGeometry(m_host->rect());
    if (m_maskWidget->isVisible()) {
        m_maskWidget->hide();
    } else {
        m_maskWidget->show();
        m_maskWidget->updateMask();
    }
}

void KeyMapOverlayController::toggleKeyMapEditor()
{
    if (m_keyMapEditor) {
        m_keyMapEditor->requestClose();
        return;
    }
    emit editKeyMapRequested(m_serial);
}

void KeyMapOverlayController::openKeyMapEditor(const QString &filePath, const QString &scriptText)
{
    if (m_keyMapEditor) {
        return;
    }
    if (m_maskWidget && m_maskWidget->isVisible()) {
        m_maskWidget->hide();
    }
    m_keyMapEditor = new KeyMapEditorOverlay(m_host, filePath, scriptText);
    connect(m_keyMapEditor.data(), &KeyMapEditorOverlay::scriptSaved, this, &KeyMapOverlayController::onKeyMapEditorSaved);
    connect(m_keyMapEditor.data(), &KeyMapEditorOverlay::closed, this, &KeyMapOverlayController::closeKeyMapEditor);
    m_keyMapEditor->setGeometry(m_host->rect());
    updateKeyMapEditorGeometry();
    m_keyMapEditor->show();
    m_keyMapEditor->raise();
    m_keyMapEditor->setFocus(Qt::OtherFocusReason);
}

void KeyMapOverlayController::closeKeyMapEditor()
{
    if (!m_keyMapEditor) {
        return;
    }
    m_keyMapEditor->hide();
    m_keyMapEditor->deleteLater();
    m_keyMapEditor = nullptr;
}

void KeyMapOverlayController::updateKeyMapEditorGeometry()
{
    if (!m_keyMapEditor) {
        return;
    }
    m_keyMapEditor->setGeometry(m_host->rect());
    m_keyMapEditor->setVideoRect(m_videoRect ? m_videoRect() : QRect());
}

bool KeyMapOverlayController::isEditingKeyMap() const
{
    return m_keyMapEditor && m_keyMapEditor->isVisible();
}

void KeyMapOverlayController::onKeyMapEditorSaved(const QString &filePath, const QString &scriptText)
{
    emit keyMapScriptSaved(m_serial, filePath, scriptText);
}
