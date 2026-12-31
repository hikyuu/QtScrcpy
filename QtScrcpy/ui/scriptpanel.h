#ifndef SCRIPTPANEL_H
#define SCRIPTPANEL_H

#include <QHash>
#include <QObject>
#include <QString>

#include <functional>

class QComboBox;

// 键位脚本路径（QTSCRCPY_KEYMAP_PATH 覆盖，缺省为应用目录/keymap）
const QString &getKeyMapPath();

// 键位脚本面板：管理脚本列表下拉框（刷新/同步选中项）、读取脚本内容与每设备当前脚本文件记录。
// 不直接操作设备或 VideoForm：脚本应用/保存通过信号交给 Dialog 转 device->updateScript 与窗口模式。
class KeyMapPanel : public QObject
{
    Q_OBJECT
public:
    explicit KeyMapPanel(QComboBox *scriptBox, QObject *parent = nullptr);

    // 当前设备序列号提供者（用于 syncGameScriptUi 判断是否同步到可见下拉框）
    void setCurrentSerialProvider(const std::function<QString()> &provider);

    // 重新扫描 keymap 目录填充脚本列表；preserveSelection 为真时保留原选中项
    void reloadGameScriptList(bool preserveSelection);
    // 设备当前脚本变化：记录并在该设备为当前选中设备时同步下拉框
    void syncGameScriptUi(const QString &serial, const QString &scriptFile);

    // 读取脚本文件内容（失败返回空并记日志）
    QString getGameScript(const QString &fileName);
    QString currentScriptFile() const;
    // 图形化键位编辑器定位要编辑的文件：设备当前脚本优先，否则当前下拉选中项
    QString scriptFileFor(const QString &serial) const;
    void rememberDeviceScript(const QString &serial, const QString &fileName);
    void removeDevice(const QString &serial);
    // 应用当前选中的脚本：记录设备脚本文件名并返回脚本文本
    QString applyCurrentScript(const QString &serial);

    // VideoForm::keyMapScriptSaved 回调：更新记录、通知保存并记日志
    void onKeyMapScriptSaved(const QString &serial, const QString &filePath, const QString &scriptText);

signals:
    void logMessage(const QString &log, bool newLine = true);
    void scriptSaved(const QString &serial, const QString &fileName, const QString &scriptText);

private:
    QComboBox *m_scriptBox = nullptr;
    std::function<QString()> m_currentSerialProvider;
    // 各设备当前生效的键位脚本文件名（图形化编辑器据此定位要编辑的文件）
    QHash<QString, QString> m_deviceScriptFile;
};

#endif // SCRIPTPANEL_H
