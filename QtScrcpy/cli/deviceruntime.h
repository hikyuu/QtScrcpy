#ifndef CLIDEVICERUNTIME_H
#define CLIDEVICERUNTIME_H

#include <QMap>
#include <QMutex>
#include <QSize>
#include <QString>

// 单个设备在 CLI 视图里的运行态快照
struct CliDeviceRuntimeState
{
    QString streamState; // connecting / streaming；空表示 idle
    QSize size;
    quint32 bitRate = 0;
    quint32 fps = 0;
};

// CLI 查询用的设备运行态唯一所有者（按 serial 聚合 streamState / size / bitRate / fps）。
// 写方：CliController（连接状态、码率、尺寸）、VideoForm（帧率）。
// 断开/失败清理只走 clear(serial) 一个入口，不再散落多个 QMap / 浅单例。
// 读写都在主线程，加锁只是防御性编程。
class CliDeviceRuntime
{
public:
    static CliDeviceRuntime &instance();

    CliDeviceRuntimeState state(const QString &serial) const;

    void setStreamState(const QString &serial, const QString &state);
    QString streamState(const QString &serial) const;

    void setStreamSize(const QString &serial, const QSize &size);
    QSize streamSize(const QString &serial) const;

    void setBitRate(const QString &serial, quint32 bitRate);
    quint32 bitRate(const QString &serial) const;

    void setFps(const QString &serial, quint32 fps);
    quint32 fps(const QString &serial) const;

    // 设备断开 / 连接失败时唯一的清理入口：一次性清掉该 serial 的全部运行态
    void clear(const QString &serial);
    void clearAll();

private:
    CliDeviceRuntime();

    mutable QMutex m_mutex;
    QMap<QString, CliDeviceRuntimeState> m_devices;
};

#endif // CLIDEVICERUNTIME_H
