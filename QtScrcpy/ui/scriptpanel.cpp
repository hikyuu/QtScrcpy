#include "scriptpanel.h"

#include <QComboBox>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSignalBlocker>

namespace {
QString s_keyMapPath = "";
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

KeyMapPanel::KeyMapPanel(QComboBox *scriptBox, QObject *parent)
    : QObject(parent), m_scriptBox(scriptBox)
{
}

void KeyMapPanel::setCurrentSerialProvider(const std::function<QString()> &provider)
{
    m_currentSerialProvider = provider;
}

void KeyMapPanel::reloadGameScriptList(bool preserveSelection)
{
    if (!m_scriptBox) {
        return;
    }
    const QString currentScript = m_scriptBox->currentText();
    m_scriptBox->blockSignals(true);
    m_scriptBox->clear();
    QDir dir(getKeyMapPath());
    if (!dir.exists()) {
        emit logMessage("keymap directory not find", true);
        m_scriptBox->setCurrentIndex(-1);
        m_scriptBox->blockSignals(false);
        return;
    }
    dir.setFilter(QDir::Files | QDir::NoSymLinks);
    QFileInfoList list = dir.entryInfoList();
    for (int i = 0; i < list.size(); ++i) {
        m_scriptBox->addItem(list.at(i).fileName());
    }
    if (preserveSelection) {
        const int index = m_scriptBox->findText(currentScript);
        if (index >= 0) {
            m_scriptBox->setCurrentIndex(index);
        }
    } else {
        // 启动时先不默认选中脚本，避免未进入游戏就按第一个脚本初始化窗口尺寸/映射
        m_scriptBox->setCurrentIndex(-1);
    }
    m_scriptBox->blockSignals(false);
}

void KeyMapPanel::syncGameScriptUi(const QString &serial, const QString &scriptFile)
{
    if (!scriptFile.isEmpty()) {
        m_deviceScriptFile.insert(serial, scriptFile);
    }
    const QString currentSerial = m_currentSerialProvider ? m_currentSerialProvider() : QString();
    if (!m_scriptBox || scriptFile.isEmpty() || serial != currentSerial) {
        return;
    }
    if (m_scriptBox->findText(scriptFile) < 0) {
        reloadGameScriptList(true);
    }
    const int index = m_scriptBox->findText(scriptFile);
    if (index >= 0 && m_scriptBox->currentIndex() != index) {
        QSignalBlocker blocker(m_scriptBox);
        m_scriptBox->setCurrentIndex(index);
    }
}

QString KeyMapPanel::getGameScript(const QString &fileName)
{
    if (fileName.isEmpty()) {
        return "";
    }

    QFile loadFile(getKeyMapPath() + "/" + fileName);
    if (!loadFile.open(QIODevice::ReadOnly)) {
        emit logMessage("open file failed:" + fileName, true);
        return "";
    }

    QString ret = loadFile.readAll();
    loadFile.close();
    return ret;
}

QString KeyMapPanel::currentScriptFile() const
{
    return m_scriptBox ? m_scriptBox->currentText().trimmed() : QString();
}

QString KeyMapPanel::scriptFileFor(const QString &serial) const
{
    QString fileName = m_deviceScriptFile.value(serial);
    if (fileName.isEmpty()) {
        fileName = currentScriptFile();
    }
    return fileName;
}

void KeyMapPanel::rememberDeviceScript(const QString &serial, const QString &fileName)
{
    if (!fileName.isEmpty()) {
        m_deviceScriptFile.insert(serial, fileName);
    }
}

void KeyMapPanel::removeDevice(const QString &serial)
{
    m_deviceScriptFile.remove(serial);
}

QString KeyMapPanel::applyCurrentScript(const QString &serial)
{
    const QString fileName = currentScriptFile();
    if (!serial.isEmpty() && !fileName.isEmpty()) {
        m_deviceScriptFile.insert(serial, fileName);
    }
    return getGameScript(fileName);
}

void KeyMapPanel::onKeyMapScriptSaved(const QString &serial, const QString &filePath, const QString &scriptText)
{
    const QString fileName = QFileInfo(filePath).fileName();
    m_deviceScriptFile.insert(serial, fileName);
    emit scriptSaved(serial, fileName, scriptText);
    emit logMessage(QString("keymap script saved: %1").arg(fileName), true);
}
