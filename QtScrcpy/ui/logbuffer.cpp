#include "logbuffer.h"

#include <QMetaObject>
#include <QMutexLocker>

namespace {
// 单批缓冲上限：正常使用不会触达；极端刷屏时丢弃新日志并提示，避免内存无限增长
const int kMaxPendingOutLogChars = 1024 * 1024;
}

LogBuffer::LogBuffer(QObject *parent) : QObject(parent)
{
}

void LogBuffer::append(const QString &log, bool newLine)
{
    bool needSchedule = false;
    {
        QMutexLocker locker(&m_mutex);
        const int extra = (m_pendingHasPart ? 1 : 0) + log.size() + (newLine ? 1 : 0);
        if (m_pendingText.size() + extra > kMaxPendingOutLogChars) {
            ++m_dropped;
        } else {
            // 合并多次 append 调用为一次：不同调用之间用换行分隔；
            // newLine 对应原先再 append 一次 "<br/>"，用额外空行表示
            if (m_pendingHasPart) {
                m_pendingText += QLatin1Char('\n');
            }
            m_pendingText += log;
            m_pendingHasPart = true;
            if (newLine) {
                m_pendingText += QLatin1Char('\n');
            }
        }
        if (!m_flushScheduled) {
            m_flushScheduled = true;
            needSchedule = true;
        }
    }
    if (needSchedule) {
        // 任意线程调用都安全：统一投递一次事件到 GUI 线程批量刷新
        QMetaObject::invokeMethod(this, "flushPending", Qt::QueuedConnection);
    }
}

void LogBuffer::flushPending()
{
    QString batch;
    bool hasBatch = false;
    int dropped = 0;
    {
        QMutexLocker locker(&m_mutex);
        m_flushScheduled = false;
        batch.swap(m_pendingText);
        hasBatch = m_pendingHasPart;
        m_pendingHasPart = false;
        dropped = m_dropped;
        m_dropped = 0;
    }

    if (dropped > 0) {
        const QString marker = QStringLiteral("[outLog] %1 messages dropped (UI log buffer overflow)").arg(dropped);
        if (!batch.isEmpty()) {
            batch.prepend(marker + QLatin1Char('\n'));
        } else {
            batch = marker;
            hasBatch = true;
        }
    }
    if (hasBatch) {
        emit batchReady(batch);
    }
}

bool LogBuffer::filterLog(const QString &log)
{
    if (log.contains("app_proces")) {
        return true;
    }
    if (log.contains("Unable to set geometry")) {
        return true;
    }
    return false;
}
