#ifndef CLISTATE_H
#define CLISTATE_H

#include <QMap>
#include <QMutex>
#include <QString>

// 供 CLI 查询的运行期状态缓存。
// 写方：VideoForm（帧率）、CliController（连接状态）。
// 读写都在主线程，加锁只是为了防御性编程。
class CliStateCache
{
public:
    static CliStateCache &instance();

    void setFps(const QString &serial, quint32 fps);
    quint32 fps(const QString &serial) const;
    void removeDevice(const QString &serial);
    void clear();

private:
    CliStateCache();

    mutable QMutex m_mutex;
    QMap<QString, quint32> m_fps;
};

#endif // CLISTATE_H
