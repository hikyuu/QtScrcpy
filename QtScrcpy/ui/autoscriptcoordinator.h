#ifndef AUTOSCRIPTCOORDINATOR_H
#define AUTOSCRIPTCOORDINATOR_H

#include <QHash>
#include <QList>
#include <QString>
#include <QStringList>

#include <functional>

// 前台应用 → 键位脚本自动切换的策略模块（QtCore-only，不依赖 QWidget/Device）。
// 拥有：防抖 generation 去重、每设备当前脚本与自动映射开关状态、候选选择、离开游戏时关闭自动开启的映射。
// UI（Dialog）只负责喂前台包名事件、渲染选中项，并在回调里执行 device 操作与 outLog。
class AutoScriptCoordinator
{
public:
    struct ScriptEntry
    {
        QString fileName;
        QStringList packages;
    };

    // 防抖调度器：ms 后执行 callback；生产用 QTimer::singleShot，测试可注入手动驱动实现
    using Scheduler = std::function<void(int ms, std::function<void()> callback)>;
    // 目录扫描入口：按文件名顺序返回脚本及其元数据
    using CatalogLoader = std::function<QList<ScriptEntry>()>;

    struct Callbacks
    {
        // 设备是否仍存在
        std::function<bool(const QString &serial)> deviceAvailable;
        // 读取脚本内容，失败返回空
        std::function<QString(const QString &serial, const QString &scriptFile)> loadScript;
        // 切换脚本：执行 device->updateScript 并通知窗口模式
        std::function<void(const QString &serial, const QString &scriptFile, const QString &scriptText, const QString &packageName)> updateScript;
        // 当前是否已启用自定义映射（device->isCurrentCustomKeymap()）
        std::function<bool(const QString &serial)> isMapEnabled;
        // 启用/禁用自定义映射（device->setGameMapEnabled）
        std::function<void(const QString &serial, bool enabled)> setMapEnabled;
        // 同步 UI 选中项
        std::function<void(const QString &serial, const QString &scriptFile)> syncSelection;
        // 日志文本
        std::function<void(const QString &message)> log;
    };

    enum
    {
        kDebounceMs = 400,
    };

    explicit AutoScriptCoordinator(const Scheduler &scheduler = Scheduler(),
        const CatalogLoader &catalogLoader = CatalogLoader(),
        const Callbacks &callbacks = Callbacks());

    // 扫描 keymap 目录：按文件名排序，顶层元数据经 KeyMap::parseMetadata（packages 数组或单字符串）
    static QList<ScriptEntry> scanScripts(const QString &keyMapPath);

    // 前台包名变化：记录并以 kDebounceMs 防抖，新事件使旧 generation 回调失效
    void onForegroundPackageChanged(const QString &serial, const QString &packageName);
    // 防抖到期入口（由 schedule 回调调用；测试也可直接调用）
    void onDebounceElapsed(const QString &serial, const QString &packageName, quint64 generation);

    // 手动应用脚本：更新当前脚本并作废未到期的自动切换
    void onScriptAppliedManually(const QString &serial, const QString &scriptFile);
    void removeDevice(const QString &serial);

    QString currentScript(const QString &serial) const;
    bool isAutoEnabledMap(const QString &serial) const;
    QString foregroundPackage(const QString &serial) const;
    quint64 foregroundGeneration(const QString &serial) const;

private:
    struct DeviceState
    {
        QString foregroundPackage;
        QString scriptFile;
        bool autoEnabledGameMap = false;
        quint64 foregroundGeneration = 0;
    };

    static QStringList candidatesForPackage(const QList<ScriptEntry> &catalog, const QString &packageName);
    void applyAutoScript(const QString &serial, const QString &packageName);
    void scheduleDebounce(const std::function<void()> &callback);

    Scheduler m_scheduler;
    CatalogLoader m_catalogLoader;
    Callbacks m_callbacks;
    QHash<QString, DeviceState> m_states;
};

#endif // AUTOSCRIPTCOORDINATOR_H
