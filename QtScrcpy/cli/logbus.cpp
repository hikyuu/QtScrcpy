#include "logbus.h"

#include <QCoreApplication>
#include <QDate>
#include <QDir>
#include <QMutexLocker>
#include <QTextStream>
#include <QTime>

#include <algorithm>
#include <utility>

#include "clicommands.h"

namespace
{
    const int kDefaultMaxEntries = 5000;
    // 待落盘队列上限：极端情况下丢弃最旧条目，并写入一条 warn 标记，避免内存无限增长
    const size_t kMaxPendingWrites = 20000;
    // 单次批量写入的最大条数
    const size_t kMaxBatchItems = 512;
    // 高频日志合并窗口，减少落盘/flush 次数
    const unsigned long kBatchCoalesceMs = 10;
}

LogBus &LogBus::instance()
{
    // 故意不释放：日志可能晚于 QApplication 析构时仍被写入
    static LogBus *s_instance = new LogBus();
    return *s_instance;
}

LogBus::LogBus()
    : QObject(nullptr),
      m_maxEntries(kDefaultMaxEntries),
      m_droppedWrites(0),
      m_workerWaiting(false),
      m_stopWriter(false),
      m_writerStopped(false),
      m_logAddedEnabled(true)
{
    m_writerThread = std::thread(&LogBus::writerLoop, this);
}

LogBus::~LogBus()
{
    shutdown();
}

int LogBus::levelWeight(const QString &level)
{
    return cli::levelWeight(level);
}

QString LogBus::logFilePath() const
{
    QMutexLocker locker(&m_mutex);
    return m_logFilePath;
}

void LogBus::setLogAddedEnabled(bool enabled)
{
    m_logAddedEnabled.store(enabled, std::memory_order_relaxed);
}

bool LogBus::logAddedEnabled() const
{
    return m_logAddedEnabled.load(std::memory_order_relaxed);
}

void LogBus::wakeWorkerLocked()
{
    if (m_workerWaiting) {
        m_writeCond.wakeOne();
    }
}

void LogBus::enqueueTaskLocked(SyncTask *task)
{
    m_syncTasks.push_back(task);
    // 同步请求需要立即唤醒写线程，绕过批量合并等待
    m_writeCond.wakeOne();
}

bool LogBus::ensureWriterFile(const QString &date)
{
    // 仅写线程调用
    QFile *file = m_writerFile;
    if (!file) {
        return false;
    }
    if (file->isOpen() && m_logFileDate == date) {
        return true;
    }

    if (file->isOpen()) {
        file->close();
    }

    QString dirPath;
    {
        QMutexLocker locker(&m_mutex);
        dirPath = m_logDirPath;
    }
    if (dirPath.isEmpty()) {
        return false;
    }

    QDir dir(dirPath);
    if (!dir.exists() && !dir.mkpath(".")) {
        return false;
    }

    const QString path = dirPath + QString("/qtscrcpy-%1.log").arg(date);
    file->setFileName(path);
    if (!file->open(QIODevice::WriteOnly | QIODevice::Append | QIODevice::Text)) {
        QMutexLocker locker(&m_mutex);
        m_logFilePath.clear();
        return false;
    }
    m_logFileDate = date;
    {
        QMutexLocker locker(&m_mutex);
        m_logFilePath = path;
    }
    return true;
}

QString LogBus::openLogFileWriter(const QString &date)
{
    // 仅写线程调用
    if (!ensureWriterFile(date)) {
        return QString();
    }
    QString path;
    {
        QMutexLocker locker(&m_mutex);
        path = m_logFilePath;
    }
    if (path.isEmpty()) {
        return QString();
    }

    QTextStream stream(m_writerFile);
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
    stream.setEncoding(QStringConverter::Utf8);
#else
    stream.setCodec("UTF-8");
#endif
    stream << "---------- log file opened: " << path << " ----------\n";
    stream.flush();
    m_writerFile->flush();
    return path;
}

void LogBus::writeBatch(std::deque<WriteItem> &batch, qint64 dropped)
{
    // 仅写线程调用
    if (dropped > 0 && !batch.empty()) {
        WriteItem marker;
        marker.time = QTime::currentTime().toString("HH:mm:ss.zzz");
        marker.level = QString::fromLatin1(cli::level::Warn);
        marker.msg = QStringLiteral("log write queue overflow, dropped %1 entries").arg(dropped);
        marker.date = batch.front().date;
        batch.push_front(std::move(marker));
    }

    size_t i = 0;
    while (i < batch.size()) {
        const QString date = batch.at(i).date;
        if (!ensureWriterFile(date)) {
            // 打不开文件时跳过该日期条目，内存环形缓存仍保留日志
            while (i < batch.size() && batch.at(i).date == date) {
                ++i;
            }
            continue;
        }

        QTextStream stream(m_writerFile);
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
        stream.setEncoding(QStringConverter::Utf8);
#else
        stream.setCodec("UTF-8");
#endif
        while (i < batch.size() && batch.at(i).date == date) {
            const WriteItem &item = batch.at(i);
            stream << item.time << " [" << item.level << "] " << item.msg << "\n";
            ++i;
        }
        // 每批只 flush 一次，而不是每条日志一次
        stream.flush();
        m_writerFile->flush();
    }
}

void LogBus::writerLoop()
{
    QFile logFile;
    m_writerFile = &logFile;

    for (;;) {
        std::deque<WriteItem> batch;
        qint64 dropped = 0;
        SyncTask *task = nullptr;

        {
            QMutexLocker locker(&m_mutex);
            for (;;) {
                const bool canWrite = !m_writeQueue.empty() && !m_logDirPath.isEmpty();
                const bool hasTask = !m_syncTasks.empty();
                if (canWrite || (hasTask && (m_writeQueue.empty() || m_logDirPath.isEmpty()))) {
                    break;
                }
                if (m_stopWriter) {
                    // 唤醒可能还在等待的同步调用方，避免析构阶段卡死
                    while (!m_syncTasks.empty()) {
                        SyncTask *pending = m_syncTasks.front();
                        m_syncTasks.pop_front();
                        pending->result.clear();
                        pending->done = true;
                    }
                    m_writerStopped = true;
                    m_workerWaiting = false;
                    m_doneCond.wakeAll();
                    m_writeCond.wakeAll();
                    m_writerFile = nullptr;
                    return;
                }
                m_workerWaiting = true;
                m_writeCond.wait(&m_mutex);
                m_workerWaiting = false;
            }

            // 少量日志时稍等片刻合并高频写入；有同步任务（open/flush）或积压较多时立即处理
            if (!m_writeQueue.empty() && !m_logDirPath.isEmpty() && m_syncTasks.empty()
                && !m_stopWriter && m_writeQueue.size() < kMaxBatchItems) {
                m_workerWaiting = false;
                m_writeCond.wait(&m_mutex, kBatchCoalesceMs);
            }

            if (!m_writeQueue.empty() && !m_logDirPath.isEmpty()) {
                const size_t count = std::min<size_t>(m_writeQueue.size(), kMaxBatchItems);
                for (size_t i = 0; i < count; ++i) {
                    batch.push_back(std::move(m_writeQueue.front()));
                    m_writeQueue.pop_front();
                }
                dropped = m_droppedWrites;
                m_droppedWrites = 0;
            } else if (!m_syncTasks.empty()) {
                task = m_syncTasks.front();
                m_syncTasks.pop_front();
            }
        }

        if (!batch.empty()) {
            writeBatch(batch, dropped);
        } else if (task) {
            if (SyncTask::TaskFlush == task->type) {
                task->result.clear();
            } else {
                task->result = openLogFileWriter(task->date);
            }
            QMutexLocker locker(&m_mutex);
            task->done = true;
            m_doneCond.wakeAll();
        }
    }
}

QString LogBus::openLogFile()
{
    if (!QCoreApplication::instance()) {
        return QString();
    }
    const QString dirPath = QCoreApplication::applicationDirPath() + "/logs";
    if (dirPath.isEmpty()) {
        return QString();
    }
    const QString date = QDate::currentDate().toString("yyyyMMdd");

    SyncTask task;
    task.type = SyncTask::TaskOpenLogFile;
    task.date = date;

    {
        QMutexLocker locker(&m_mutex);
        if (m_stopWriter || m_writerStopped) {
            return m_logFilePath;
        }
        if (m_logDirPath.isEmpty()) {
            m_logDirPath = dirPath;
        }
        // 写线程会先写完队列里启动前缓存的日志，再写打开文件分隔行
        enqueueTaskLocked(&task);
        while (!task.done) {
            m_doneCond.wait(&m_mutex);
        }
    }
    return task.result;
}

void LogBus::append(const QString &level, const QString &msg)
{
    // 日志处理过程中再次打日志时直接丢弃缓存，仅保留原有的消息处理器输出
    static thread_local bool inAppend = false;
    if (inAppend) {
        return;
    }
    inAppend = true;

    const LogEntry entry{ QTime::currentTime().toString("HH:mm:ss.zzz"), level, msg };
    const QDate today = QDate::currentDate();

    {
        QMutexLocker locker(&m_mutex);
        // 环形缓存，O(1) 追加/淘汰，供 tail 查询
        m_entries.push_back(entry);
        while (static_cast<int>(m_entries.size()) > m_maxEntries) {
            m_entries.pop_front();
        }

        // QApplication 创建前不落盘；等 openLogFile 或后续 append 时再设置目录
        if (m_logDirPath.isEmpty() && QCoreApplication::instance()) {
            m_logDirPath = QCoreApplication::applicationDirPath() + "/logs";
        }
        if (today != m_cachedDate) {
            m_cachedDate = today;
            m_cachedDateString = today.toString("yyyyMMdd");
        }

        // 写线程停止后（退出阶段）只保留内存缓存，不再入写队列
        if (!m_stopWriter) {
            WriteItem item;
            item.time = entry.time;
            item.level = entry.level;
            item.msg = entry.msg;
            item.date = m_cachedDateString;
            m_writeQueue.push_back(std::move(item));
            if (m_writeQueue.size() > kMaxPendingWrites) {
                const size_t drop = m_writeQueue.size() - kMaxPendingWrites;
                for (size_t i = 0; i < drop; ++i) {
                    m_writeQueue.pop_front();
                }
                m_droppedWrites += static_cast<qint64>(drop);
            }
            if (!m_logDirPath.isEmpty()) {
                wakeWorkerLocked();
            }
        }
    }

    // 防止槽函数里再打日志导致无限递归
    static thread_local bool inEmit = false;
    if (m_logAddedEnabled.load(std::memory_order_relaxed) && !inEmit) {
        inEmit = true;
        emit logAdded(entry.time, entry.level, entry.msg);
        inEmit = false;
    }
    inAppend = false;
}

QVector<LogEntry> LogBus::tail(int count, const QString &minLevel) const
{
    QMutexLocker locker(&m_mutex);

    QVector<LogEntry> result;
    if (count <= 0) {
        return result;
    }

    result.reserve(std::min<int>(count, static_cast<int>(m_entries.size())));
    const int weight = minLevel.isEmpty() ? -1 : levelWeight(minLevel);
    for (std::deque<LogEntry>::const_reverse_iterator it = m_entries.rbegin();
         it != m_entries.rend() && result.size() < count; ++it) {
        if (weight >= 0 && levelWeight(it->level) < weight) {
            continue;
        }
        result.append(*it);
    }
    std::reverse(result.begin(), result.end());
    return result;
}

void LogBus::clear()
{
    QMutexLocker locker(&m_mutex);
    m_entries.clear();
}

void LogBus::flush()
{
    SyncTask task;
    task.type = SyncTask::TaskFlush;

    QMutexLocker locker(&m_mutex);
    if (m_stopWriter || m_writerStopped) {
        return;
    }
    enqueueTaskLocked(&task);
    while (!task.done) {
        m_doneCond.wait(&m_mutex);
    }
}

void LogBus::shutdown()
{
    {
        QMutexLocker locker(&m_mutex);
        if (m_writerStopped) {
            return;
        }
    }

    flush();

    {
        QMutexLocker locker(&m_mutex);
        if (m_stopWriter) {
            // 另一个线程已请求停止，只等待写线程退出
        } else {
            m_stopWriter = true;
            m_writeCond.wakeAll();
        }
    }
    if (m_writerThread.joinable()) {
        m_writerThread.join();
    }
}
