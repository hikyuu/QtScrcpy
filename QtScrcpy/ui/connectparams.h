#ifndef CONNECTPARAMS_H
#define CONNECTPARAMS_H

#include <QString>

#include "../QtScrcpyCore/include/QtScrcpyCoreDef.h"
#include "config.h"

// 连接参数组装纯函数（无 UI 依赖，可单测）：
// Dialog 把当前表单/配置收集成 UserBootConfig 与脚本文本后交由这里组装 DeviceParams。
namespace connectparams
{

// 码率输入框文本 + 单位（"Mbps"/"Kbps"）换算成 bps
quint32 bitRate(const QString &valueText, const QString &unitText);

// scrcpy-server 本地路径（QTSCRCPY_SERVER_PATH 覆盖，缺省取应用目录）
const QString &serverPath();

// 按启动配置、最大尺寸文本、录制格式与脚本文本组装 DeviceParams
qsc::DeviceParams buildDeviceParams(const QString &serial,
                                    const UserBootConfig &config,
                                    const QString &maxSizeText,
                                    const QString &recordFileFormat,
                                    const QString &scriptText);

} // namespace connectparams

#endif // CONNECTPARAMS_H
