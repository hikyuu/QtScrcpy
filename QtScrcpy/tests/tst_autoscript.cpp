#include <QtTest/QtTest>

#include <QDir>
#include <QFile>
#include <QHash>
#include <QList>
#include <QTemporaryDir>

#include "autoscriptcoordinator.h"

namespace
{

class Harness
{
public:
    explicit Harness(const QString &serial = QStringLiteral("s1"))
        : coordinator(
              [this](int, std::function<void()> callback) { pending.append(callback); },
              [this]() { return catalog; },
              AutoScriptCoordinator::Callbacks{
                  [this](const QString &) { return deviceExists; },
                  [this](const QString &, const QString &scriptFile) { return scripts.value(scriptFile); },
                  [this](const QString &serial, const QString &scriptFile, const QString &scriptText, const QString &packageName) {
                      ++updateScriptCount;
                      calls.append(QString("update:%1:%2:%3:%4").arg(serial, scriptFile, scriptText, packageName));
                  },
                  [this](const QString &) { return mapEnabled; },
                  [this](const QString &, bool enabled) {
                      mapEnabled = enabled;
                      calls.append(QString("map:%1").arg(enabled ? "on" : "off"));
                  },
                  [this](const QString &serial, const QString &scriptFile) { calls.append(QString("sync:%1:%2").arg(serial, scriptFile)); },
                  [this](const QString &message) { logs.append(message); },
              })
    {
        defaultSerial = serial;
    }

    void addScript(const QString &fileName, const QStringList &packages, const QString &text)
    {
        AutoScriptCoordinator::ScriptEntry entry;
        entry.fileName = fileName;
        entry.packages = packages;
        catalog.append(entry);
        scripts.insert(fileName, text);
    }

    void foreground(const QString &packageName, const QString &serial = QString())
    {
        coordinator.onForegroundPackageChanged(serial.isEmpty() ? defaultSerial : serial, packageName);
        flush();
    }

    // 按入队顺序执行全部已调度的防抖回调
    void flush()
    {
        const QList<std::function<void()> > queued = pending;
        pending.clear();
        for (const auto &callback : queued) {
            callback();
        }
    }

    QList<AutoScriptCoordinator::ScriptEntry> catalog;
    QHash<QString, QString> scripts;
    bool deviceExists = true;
    bool mapEnabled = false;
    QString defaultSerial;
    QList<std::function<void()> > pending;
    QStringList calls;
    QStringList logs;
    int updateScriptCount = 0;

    AutoScriptCoordinator coordinator;
};

} // namespace

class AutoScriptCoordinatorTest : public QObject
{
    Q_OBJECT
private slots:
    void debounceGenerationInvalidatesOldCallback();
    void currentScriptKeptWhenStillCandidate();
    void picksFirstCandidateByFileNameOtherwise();
    void switchesScriptAndAutoEnablesMap();
    void unmappedForegroundDoesNotRetrigger();
    void leavingGameDisablesAutoEnabledMapAndKeepsScript();
    void emptyCatalogOrPackageHasNoEffect();
    void manualApplyInvalidatesPendingAutoSwitch();
    void scanScriptsReadsMetadataSortedByFileName();
};

void AutoScriptCoordinatorTest::debounceGenerationInvalidatesOldCallback()
{
    Harness h;
    h.addScript("game.json", QStringList() << "com.game", "text-game");

    h.coordinator.onForegroundPackageChanged("s1", "com.game"); // generation 1
    h.coordinator.onForegroundPackageChanged("s1", "com.game"); // generation 2
    QCOMPARE(h.coordinator.foregroundGeneration("s1"), quint64(2));
    QCOMPARE(h.pending.size(), 2);

    // 旧 generation 回调已失效
    h.pending.at(0)();
    QVERIFY(h.calls.isEmpty());
    QVERIFY(!h.mapEnabled);
    QCOMPARE(h.updateScriptCount, 0);

    // 新 generation 回调生效
    h.pending.at(1)();
    QCOMPARE(h.updateScriptCount, 1);
    QVERIFY(h.mapEnabled);
    QCOMPARE(h.coordinator.currentScript("s1"), QString("game.json"));
}

void AutoScriptCoordinatorTest::currentScriptKeptWhenStillCandidate()
{
    Harness h;
    h.addScript("a_1.json", QStringList() << "com.game", "text-a");
    h.addScript("b_2.json", QStringList() << "com.game", "text-b");

    // 当前脚本仍在候选内：保持，不重复切脚本
    h.coordinator.onScriptAppliedManually("s1", "b_2.json");
    h.foreground("com.game");
    QCOMPARE(h.updateScriptCount, 0);
    QCOMPARE(h.coordinator.currentScript("s1"), QString("b_2.json"));
    QVERIFY(h.mapEnabled);
    QCOMPARE(h.calls.last(), QString("sync:s1:b_2.json"));

    // 当前脚本不在候选内：按文件名顺序取第一个
    h.coordinator.onScriptAppliedManually("s1", "z_other.json");
    h.foreground("com.game");
    QCOMPARE(h.updateScriptCount, 1);
    QCOMPARE(h.coordinator.currentScript("s1"), QString("a_1.json"));
}

void AutoScriptCoordinatorTest::picksFirstCandidateByFileNameOtherwise()
{
    Harness h;
    h.addScript("a_first.json", QStringList() << "com.game", "text-first");
    h.addScript("b_second.json", QStringList() << "com.game", "text-second");

    h.foreground("com.game");
    QCOMPARE(h.updateScriptCount, 1);
    QCOMPARE(h.calls.first(), QString("update:s1:a_first.json:text-first:com.game"));
    QCOMPARE(h.coordinator.currentScript("s1"), QString("a_first.json"));
}

void AutoScriptCoordinatorTest::switchesScriptAndAutoEnablesMap()
{
    Harness h;
    h.addScript("game.json", QStringList() << "com.game", "text-game");

    h.foreground("com.game");
    QCOMPARE(h.updateScriptCount, 1);
    QVERIFY(h.calls.contains("update:s1:game.json:text-game:com.game"));
    QVERIFY(h.mapEnabled);
    QVERIFY(h.calls.contains("map:on"));
    QVERIFY(h.calls.contains("sync:s1:game.json"));
    QVERIFY(h.coordinator.isAutoEnabledMap("s1"));
    QCOMPARE(h.coordinator.currentScript("s1"), QString("game.json"));
    QVERIFY(!h.logs.isEmpty());
    QVERIFY(h.logs.first().contains("auto switch script: game.json"));
    QVERIFY(h.logs.contains("auto enable custom keymap: game.json"));
}

void AutoScriptCoordinatorTest::unmappedForegroundDoesNotRetrigger()
{
    Harness h;
    h.addScript("game.json", QStringList() << "com.game", "text-game");

    // 停留在未映射应用：不触发任何动作
    h.foreground("com.launcher");
    h.foreground("com.launcher");
    QVERIFY(h.calls.isEmpty());
    QVERIFY(h.logs.isEmpty());
    QVERIFY(!h.mapEnabled);
    QVERIFY(h.coordinator.currentScript("s1").isEmpty());

    // 手工开启的映射不会被未匹配事件关闭（仅关闭自动开启的映射）
    h.mapEnabled = true;
    h.foreground("com.settings");
    QVERIFY(h.calls.isEmpty());
    QVERIFY(h.mapEnabled);
}

void AutoScriptCoordinatorTest::leavingGameDisablesAutoEnabledMapAndKeepsScript()
{
    Harness h;
    h.addScript("game.json", QStringList() << "com.game", "text-game");

    h.foreground("com.game");
    QCOMPARE(h.updateScriptCount, 1);
    QVERIFY(h.mapEnabled);
    QVERIFY(h.coordinator.isAutoEnabledMap("s1"));

    // 离开游戏：关闭自动开启的映射，保留已加载脚本
    h.foreground("com.launcher");
    QVERIFY(!h.mapEnabled);
    QVERIFY(!h.coordinator.isAutoEnabledMap("s1"));
    QCOMPARE(h.coordinator.currentScript("s1"), QString("game.json"));
    QVERIFY(h.logs.contains("auto disable custom keymap (foreground: com.launcher)"));

    // 继续停留在未映射应用：不重复关闭
    const int callsAfterLeave = h.calls.size();
    h.foreground("com.launcher");
    QCOMPARE(h.calls.size(), callsAfterLeave);

    // 回到游戏：脚本保持，不再切脚本，仅重新自动开启映射
    h.foreground("com.game");
    QCOMPARE(h.updateScriptCount, 1);
    QVERIFY(h.mapEnabled);
    QVERIFY(h.coordinator.isAutoEnabledMap("s1"));
    QCOMPARE(h.coordinator.currentScript("s1"), QString("game.json"));
}

void AutoScriptCoordinatorTest::emptyCatalogOrPackageHasNoEffect()
{
    Harness h;
    // 空目录 / 无匹配
    h.foreground("com.game");
    QVERIFY(h.calls.isEmpty());
    QVERIFY(h.logs.isEmpty());
    QVERIFY(!h.mapEnabled);

    h.addScript("game.json", QStringList() << "com.game", "text-game");
    // 空包名不匹配任何脚本
    h.foreground("");
    QVERIFY(h.calls.isEmpty());
    QVERIFY(h.logs.isEmpty());
    QCOMPARE(h.coordinator.currentScript("s1"), QString(""));

    // 设备不存在：直接忽略
    h.deviceExists = false;
    h.foreground("com.game");
    QVERIFY(h.calls.isEmpty());
    QVERIFY(h.logs.isEmpty());
    QVERIFY(!h.mapEnabled);
}

void AutoScriptCoordinatorTest::manualApplyInvalidatesPendingAutoSwitch()
{
    Harness h;
    h.addScript("game.json", QStringList() << "com.game", "text-game");

    h.foreground("com.game");
    QCOMPARE(h.updateScriptCount, 1);
    QVERIFY(h.coordinator.isAutoEnabledMap("s1"));

    // 新事件调度后手动应用：本次防抖作废并重置自动开关记录
    h.coordinator.onForegroundPackageChanged("s1", "com.game");
    h.coordinator.onScriptAppliedManually("s1", "manual.json");
    QCOMPARE(h.coordinator.currentScript("s1"), QString("manual.json"));
    QVERIFY(!h.coordinator.isAutoEnabledMap("s1"));
    h.flush();
    QCOMPARE(h.updateScriptCount, 1);
    QCOMPARE(h.coordinator.currentScript("s1"), QString("manual.json"));

    // removeDevice 清理状态
    h.coordinator.removeDevice("s1");
    QVERIFY(h.coordinator.currentScript("s1").isEmpty());
    QCOMPARE(h.coordinator.foregroundGeneration("s1"), quint64(0));
}

void AutoScriptCoordinatorTest::scanScriptsReadsMetadataSortedByFileName()
{
    QTemporaryDir tempDir;
    QVERIFY(tempDir.isValid());

    QFile fileB(tempDir.filePath("b_script.json"));
    QVERIFY(fileB.open(QIODevice::WriteOnly));
    fileB.write(R"({"packages": ["com.b", "com.shared"], "moba": true})");
    fileB.close();

    QFile fileA(tempDir.filePath("a_script.json"));
    QVERIFY(fileA.open(QIODevice::WriteOnly));
    fileA.write(R"({"packages": "com.a", "switchKey": "Key_Return"})");
    fileA.close();

    QFile invalid(tempDir.filePath("c_invalid.json"));
    QVERIFY(invalid.open(QIODevice::WriteOnly));
    invalid.write("not json");
    invalid.close();

    QFile noPackages(tempDir.filePath("d_nopkg.json"));
    QVERIFY(noPackages.open(QIODevice::WriteOnly));
    noPackages.write(R"({"switchKey": "Key_Return", "keyMapNodes": []})");
    noPackages.close();

    const QList<AutoScriptCoordinator::ScriptEntry> catalog = AutoScriptCoordinator::scanScripts(tempDir.path());
    QCOMPARE(catalog.size(), 2);
    QCOMPARE(catalog.at(0).fileName, QString("a_script.json"));
    QCOMPARE(catalog.at(0).packages, QStringList() << "com.a");
    QCOMPARE(catalog.at(1).fileName, QString("b_script.json"));
    QCOMPARE(catalog.at(1).packages, QStringList() << "com.b" << "com.shared");

    QVERIFY(AutoScriptCoordinator::scanScripts(tempDir.filePath("missing_dir")).isEmpty());
}

QTEST_GUILESS_MAIN(AutoScriptCoordinatorTest)
#include "tst_autoscript.moc"
