#ifndef LOGBUS_H
#define LOGBUS_H

#include <QDate>
#include <QFile>
#include <QMutex>
#include <QObject>
#include <QString>
#include <QVector>
#include <QWaitCondition>

#include <atomic>
#include <deque>
#include <thread>

struct LogEntry
{
    QString time;  // HH:mm:ss.zzz
    QString level; // debug / info / warn / error / fatal
    QString msg;
};

// 全局日志总线。
// - 环形缓存最近 N 条日志，供 qtscrcpy-cli log 查询
// - 可选把日志落盘，供 tail -f 和事后排查
// - append() 可能被任意线程（含解码线程）调用，内部已加锁
// - 落盘由独立写线程批量完成，append() 所在的 GUI/工作线程不做磁盘 I/O
class LogBus : public QObject
{
    Q_OBJECT
public:
    static LogBus &instance();

    void append(const QString &level, const QString &msg);

    // minLevel 为空表示不过滤
    QVector<LogEntry> tail(int count, const QString &minLevel = QString()) const;
    void clear();

    // 打开（或首次创建）当天的日志文件，返回文件路径；失败返回空
    QString openLogFile();
    QString logFilePath() const;

    // 等待队列中的日志写完（正常退出前调用，避免丢日志）
    void flush();
    // 刷盘并停止后台写线程（进程退出前调用；之后日志仅保留内存缓存）
    void shutdown();

    // 控制 logAdded 信号是否发射（无 CLI 订阅者时关闭，避免无效的跨线程事件投递）
    void setLogAddedEnabled(bool enabled);
    bool logAddedEnabled() const;

    static int levelWeight(const QString &level);

signals:
    void logAdded(const QString &time, const QString &level, const QString &msg);

private:
    struct WriteItem
    {
        QString time;
        QString level;
        QString msg;
        QString date; // yyyyMMdd，按写入时刻归属日志文件
    };

    struct SyncTask
    {
        enum Type
        {
            TaskFlush,
            TaskOpenLogFile
        };
        Type type = TaskFlush;
        QString date;
        QString result;
        bool done = false;
    };

    LogBus();
    ~LogBus();

    // 以下仅后台写线程调用
    void writerLoop();
    void writeBatch(std::deque<WriteItem> &batch, qint64 dropped);
    bool ensureWriterFile(const QString &date);
    QString openLogFileWriter(const QString &date);

    // 调用方需持有 m_mutex
    void wakeWorkerLocked();
    void enqueueTaskLocked(SyncTask *task);

    mutable QMutex m_mutex;
    std::deque<LogEntry> m_entries;
    QString m_logFilePath; // m_mutex 保护
    QString m_logDirPath;  // m_mutex 保护
    QDate m_cachedDate;
    QString m_cachedDateString;
    int m_maxEntries;

    // 写线程专用状态
    QFile *m_writerFile = nullptr; // 在写线程内创建/销毁，避免 QFile 跨线程使用
    QString m_logFileDate;

    // 待落盘队列与同步任务，均由 m_mutex 保护
    std::deque<WriteItem> m_writeQueue;
    qint64 m_droppedWrites;
    std::deque<SyncTask *> m_syncTasks;
    QWaitCondition m_writeCond; // 写线程等待队列/停止
    QWaitCondition m_doneCond;  // 同步任务调用方等待完成
    bool m_workerWaiting;
    bool m_stopWriter;
    bool m_writerStopped;
    std::thread m_writerThread;

    std::atomic<bool> m_logAddedEnabled;
};

#endif // LOGBUS_H
