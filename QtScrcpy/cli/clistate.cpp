#include "clistate.h"

#include <QMutexLocker>

CliStateCache &CliStateCache::instance()
{
    static CliStateCache s_instance;
    return s_instance;
}

CliStateCache::CliStateCache() {}

void CliStateCache::setFps(const QString &serial, quint32 fps)
{
    QMutexLocker locker(&m_mutex);
    m_fps.insert(serial, fps);
}

quint32 CliStateCache::fps(const QString &serial) const
{
    QMutexLocker locker(&m_mutex);
    return m_fps.value(serial, 0);
}

void CliStateCache::removeDevice(const QString &serial)
{
    QMutexLocker locker(&m_mutex);
    m_fps.remove(serial);
}

void CliStateCache::clear()
{
    QMutexLocker locker(&m_mutex);
    m_fps.clear();
}
