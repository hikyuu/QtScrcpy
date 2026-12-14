#ifndef LOGBUS_H
#define LOGBUS_H

#include <QFile>
#include <QMutex>
#include <QObject>
#include <QString>
#include <QVector>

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

    static int levelWeight(const QString &level);

signals:
    void logAdded(const QString &time, const QString &level, const QString &msg);

private:
    LogBus();
    ~LogBus();

    bool ensureLogFile(); // 需要持有 m_mutex 时调用

    mutable QMutex m_mutex;
    QVector<LogEntry> m_entries;
    QFile m_logFile;
    QString m_logFilePath;
    QString m_logFileDate;
    int m_maxEntries;
};

#endif // LOGBUS_H
