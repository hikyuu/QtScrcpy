#ifndef LOGBUFFER_H
#define LOGBUFFER_H

#include <QMutex>
#include <QObject>
#include <QString>

// outLog 跨线程缓冲：append 任意线程可调用，只入缓冲并投递一次 flush 事件；
// GUI 线程批量取出后通过 batchReady 一次追加到日志控件。
class LogBuffer : public QObject
{
    Q_OBJECT
public:
    explicit LogBuffer(QObject *parent = nullptr);

    // 线程安全追加一条日志（newLine 为真时条目自带换行）
    void append(const QString &log, bool newLine = true);

    // CLI / 日志过滤：这些噪声日志不显示在主界面
    static bool filterLog(const QString &log);

signals:
    void batchReady(const QString &batch);

private slots:
    void flushPending();

private:
    QMutex m_mutex;
    QString m_pendingText;
    bool m_pendingHasPart = false;
    bool m_flushScheduled = false;
    int m_dropped = 0;
};

#endif // LOGBUFFER_H
