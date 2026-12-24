#include "autoscriptcoordinator.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QTimer>

#include "keymap.h"

AutoScriptCoordinator::AutoScriptCoordinator(const Scheduler &scheduler, const CatalogLoader &catalogLoader, const Callbacks &callbacks)
    : m_scheduler(scheduler), m_catalogLoader(catalogLoader), m_callbacks(callbacks)
{
}

QList<AutoScriptCoordinator::ScriptEntry> AutoScriptCoordinator::scanScripts(const QString &keyMapPath)
{
    QList<ScriptEntry> catalog;
    QDir dir(keyMapPath);
    if (!dir.exists()) {
        return catalog;
    }
    dir.setFilter(QDir::Files | QDir::NoSymLinks);
    dir.setSorting(QDir::Name);
    const QFileInfoList list = dir.entryInfoList();
    for (const QFileInfo &fileInfo : list) {
        QFile file(fileInfo.absoluteFilePath());
        if (!file.open(QIODevice::ReadOnly)) {
            continue;
        }
        const QByteArray data = file.readAll();
        file.close();
        // 只读顶层元数据（moba / packages），不再裸解析 JSON
        const KeyMap::ScriptMetadata metadata = KeyMap::parseMetadata(QString::fromUtf8(data));
        if (metadata.packages.isEmpty()) {
            continue;
        }
        ScriptEntry entry;
        entry.fileName = fileInfo.fileName();
        entry.packages = metadata.packages;
        catalog.append(entry);
    }
    return catalog;
}

void AutoScriptCoordinator::onForegroundPackageChanged(const QString &serial, const QString &packageName)
{
    DeviceState &state = m_states[serial];
    state.foregroundPackage = packageName;
    const quint64 generation = ++state.foregroundGeneration;
    // 值捕获，避免 QHash 重哈希使 state 引用失效
    scheduleDebounce([this, serial, packageName, generation]() { onDebounceElapsed(serial, packageName, generation); });
}

void AutoScriptCoordinator::onDebounceElapsed(const QString &serial, const QString &packageName, quint64 generation)
{
    const auto it = m_states.constFind(serial);
    if (it == m_states.constEnd() || it->foregroundGeneration != generation) {
        return;
    }
    applyAutoScript(serial, packageName);
}

void AutoScriptCoordinator::onScriptAppliedManually(const QString &serial, const QString &scriptFile)
{
    DeviceState &state = m_states[serial];
    state.scriptFile = scriptFile;
    state.autoEnabledGameMap = false;
    ++state.foregroundGeneration;
}

void AutoScriptCoordinator::removeDevice(const QString &serial)
{
    m_states.remove(serial);
}

QString AutoScriptCoordinator::currentScript(const QString &serial) const
{
    return m_states.value(serial).scriptFile;
}

bool AutoScriptCoordinator::isAutoEnabledMap(const QString &serial) const
{
    return m_states.value(serial).autoEnabledGameMap;
}

QString AutoScriptCoordinator::foregroundPackage(const QString &serial) const
{
    return m_states.value(serial).foregroundPackage;
}

quint64 AutoScriptCoordinator::foregroundGeneration(const QString &serial) const
{
    return m_states.value(serial).foregroundGeneration;
}

QStringList AutoScriptCoordinator::candidatesForPackage(const QList<ScriptEntry> &catalog, const QString &packageName)
{
    QStringList result;
    if (packageName.isEmpty()) {
        return result;
    }
    for (const ScriptEntry &entry : catalog) {
        if (entry.packages.contains(packageName)) {
            result.append(entry.fileName);
        }
    }
    return result;
}

void AutoScriptCoordinator::scheduleDebounce(const std::function<void()> &callback)
{
    if (m_scheduler) {
        m_scheduler(kDebounceMs, callback);
        return;
    }
    QTimer::singleShot(kDebounceMs, [callback]() { callback(); });
}

void AutoScriptCoordinator::applyAutoScript(const QString &serial, const QString &packageName)
{
    if (!m_callbacks.deviceAvailable || !m_callbacks.deviceAvailable(serial)) {
        return;
    }

    DeviceState &state = m_states[serial];
    const QList<ScriptEntry> catalog = m_catalogLoader ? m_catalogLoader() : QList<ScriptEntry>();
    const QStringList candidates = candidatesForPackage(catalog, packageName);
    QString scriptFile;
    if (!candidates.isEmpty()) {
        if (!state.scriptFile.isEmpty() && candidates.contains(state.scriptFile)) {
            // 当前脚本仍在候选内则保持，避免来回切换
            scriptFile = state.scriptFile;
        } else {
            scriptFile = candidates.first();
        }
    }

    if (!scriptFile.isEmpty()) {
        if (state.scriptFile != scriptFile) {
            const QString script = m_callbacks.loadScript ? m_callbacks.loadScript(serial, scriptFile) : QString();
            if (script.isEmpty()) {
                return;
            }
            if (m_callbacks.updateScript) {
                m_callbacks.updateScript(serial, scriptFile, script, packageName);
            }
            state.scriptFile = scriptFile;
            state.autoEnabledGameMap = false;
            if (m_callbacks.log) {
                m_callbacks.log(QString("auto switch script: %1 (foreground: %2)").arg(scriptFile, packageName));
            }
        }
        const bool mapEnabled = m_callbacks.isMapEnabled ? m_callbacks.isMapEnabled(serial) : false;
        if (!mapEnabled) {
            if (m_callbacks.setMapEnabled) {
                m_callbacks.setMapEnabled(serial, true);
            }
            if (m_callbacks.log) {
                m_callbacks.log(QString("auto enable custom keymap: %1").arg(scriptFile));
            }
        }
        state.autoEnabledGameMap = true;
        if (m_callbacks.syncSelection) {
            m_callbacks.syncSelection(serial, scriptFile);
        }
        return;
    }

    // 未匹配到映射脚本：离开游戏时关闭自动开启的自定义映射，保留已加载脚本以便回到游戏时直接启用
    if (state.autoEnabledGameMap) {
        const bool mapEnabled = m_callbacks.isMapEnabled ? m_callbacks.isMapEnabled(serial) : false;
        if (mapEnabled) {
            if (m_callbacks.setMapEnabled) {
                m_callbacks.setMapEnabled(serial, false);
            }
            if (m_callbacks.log) {
                m_callbacks.log(QString("auto disable custom keymap (foreground: %1)").arg(packageName));
            }
        }
        state.autoEnabledGameMap = false;
    }
}
