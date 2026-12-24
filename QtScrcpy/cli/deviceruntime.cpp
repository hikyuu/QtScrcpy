#include "deviceruntime.h"

#include <QMutexLocker>

CliDeviceRuntime &CliDeviceRuntime::instance()
{
    static CliDeviceRuntime s_instance;
    return s_instance;
}

CliDeviceRuntime::CliDeviceRuntime()
{
}

CliDeviceRuntimeState CliDeviceRuntime::state(const QString &serial) const
{
    QMutexLocker locker(&m_mutex);
    return m_devices.value(serial);
}

void CliDeviceRuntime::setStreamState(const QString &serial, const QString &state)
{
    QMutexLocker locker(&m_mutex);
    m_devices[serial].streamState = state;
}

QString CliDeviceRuntime::streamState(const QString &serial) const
{
    QMutexLocker locker(&m_mutex);
    return m_devices.value(serial).streamState;
}

void CliDeviceRuntime::setStreamSize(const QString &serial, const QSize &size)
{
    QMutexLocker locker(&m_mutex);
    m_devices[serial].size = size;
}

QSize CliDeviceRuntime::streamSize(const QString &serial) const
{
    QMutexLocker locker(&m_mutex);
    return m_devices.value(serial).size;
}

void CliDeviceRuntime::setBitRate(const QString &serial, quint32 bitRate)
{
    QMutexLocker locker(&m_mutex);
    m_devices[serial].bitRate = bitRate;
}

quint32 CliDeviceRuntime::bitRate(const QString &serial) const
{
    QMutexLocker locker(&m_mutex);
    return m_devices.value(serial).bitRate;
}

void CliDeviceRuntime::setFps(const QString &serial, quint32 fps)
{
    QMutexLocker locker(&m_mutex);
    m_devices[serial].fps = fps;
}

quint32 CliDeviceRuntime::fps(const QString &serial) const
{
    QMutexLocker locker(&m_mutex);
    return m_devices.value(serial).fps;
}

void CliDeviceRuntime::clear(const QString &serial)
{
    QMutexLocker locker(&m_mutex);
    m_devices.remove(serial);
}

void CliDeviceRuntime::clearAll()
{
    QMutexLocker locker(&m_mutex);
    m_devices.clear();
}
