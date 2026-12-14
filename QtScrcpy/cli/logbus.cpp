#include "logbus.h"

#include <QCoreApplication>
#include <QDate>
#include <QDir>
#include <QMutexLocker>
#include <QTextStream>
#include <QTime>

#include "clidef.h"

namespace
{
    const int kDefaultMaxEntries = 5000;
}

LogBus &LogBus::instance()
{
    // 故意不释放：日志可能晚于 QApplication 析构时仍被写入
    static LogBus *s_instance = new LogBus();
    return *s_instance;
}

LogBus::LogBus() : QObject(nullptr), m_maxEntries(kDefaultMaxEntries) {}

LogBus::~LogBus() {}

int LogBus::levelWeight(const QString &level)
{
    if ("debug" == level) {
        return 0;
    }
    if ("info" == level) {
        return 1;
    }
    if ("warn" == level) {
        return 2;
    }
    if ("error" == level) {
        return 3;
    }
    if ("fatal" == level) {
        return 4;
    }
    return 1;
}

QString LogBus::logFilePath() const
{
    QMutexLocker locker(&m_mutex);
    return m_logFilePath;
}

bool LogBus::ensureLogFile()
{
    // 调用方需持有 m_mutex
    // QApplication 尚未创建时 applicationDirPath() 会报警告，
    // 而该警告又会回到 append()，必须直接放弃落盘
    if (!QCoreApplication::instance()) {
        return false;
    }

    const QString date = QDate::currentDate().toString("yyyyMMdd");
    if (m_logFile.isOpen() && date == m_logFileDate) {
        return true;
    }

    if (m_logFile.isOpen()) {
        m_logFile.close();
    }

    const QString dirPath = QCoreApplication::applicationDirPath() + "/logs";
    QDir dir(dirPath);
    if (!dir.exists() && !dir.mkpath(".")) {
        return false;
    }

    m_logFilePath = dirPath + QString("/qtscrcpy-%1.log").arg(date);
    m_logFile.setFileName(m_logFilePath);
    if (!m_logFile.open(QIODevice::WriteOnly | QIODevice::Append | QIODevice::Text)) {
        m_logFilePath.clear();
        return false;
    }
    m_logFileDate = date;
    return true;
}

QString LogBus::openLogFile()
{
    QMutexLocker locker(&m_mutex);
    if (!ensureLogFile()) {
        return QString();
    }

    // 把开文件之前缓存的日志补写进去（openLogFile 只调用一次，不会重复）
    QTextStream stream(&m_logFile);
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
    stream.setEncoding(QStringConverter::Utf8);
#else
    stream.setCodec("UTF-8");
#endif
    for (int i = 0; i < m_entries.size(); ++i) {
        const LogEntry &entry = m_entries.at(i);
        stream << entry.time << " [" << entry.level << "] " << entry.msg << "\n";
    }
    stream << "---------- log file opened: " << m_logFilePath << " ----------\n";
    stream.flush();
    m_logFile.flush();
    return m_logFilePath;
}

void LogBus::append(const QString &level, const QString &msg)
{    // 日志处理过程中再次打日志时直接丢弃缓存，仅保留原有的消息处理器输出
    static thread_local bool inAppend = false;
    if (inAppend) {
        return;
    }
    inAppend = true;
    const LogEntry entry{ QTime::currentTime().toString("HH:mm:ss.zzz"), level, msg };

    {
        QMutexLocker locker(&m_mutex);
        m_entries.append(entry);
        if (m_entries.size() > m_maxEntries) {
            m_entries.remove(0, m_entries.size() - m_maxEntries);
        }

        if (ensureLogFile()) {
            QTextStream stream(&m_logFile);
#if QT_VERSION >= QT_VERSION_CHECK(6, 0, 0)
            stream.setEncoding(QStringConverter::Utf8);
#else
            stream.setCodec("UTF-8");
#endif
            stream << entry.time << " [" << entry.level << "] " << entry.msg << "\n";
            stream.flush();
            m_logFile.flush();
        }
    }

    // 防止槽函数里再打日志导致无限递归
    static thread_local bool inEmit = false;
    if (inEmit) {
        inAppend = false;
        return;
    }
    inEmit = true;
    emit logAdded(entry.time, entry.level, entry.msg);
    inEmit = false;
    inAppend = false;
}

QVector<LogEntry> LogBus::tail(int count, const QString &minLevel) const
{
    QMutexLocker locker(&m_mutex);

    QVector<LogEntry> result;
    if (count <= 0) {
        return result;
    }

    const int weight = minLevel.isEmpty() ? -1 : levelWeight(minLevel);
    for (int i = m_entries.size() - 1; i >= 0 && result.size() < count; --i) {
        const LogEntry &entry = m_entries.at(i);
        if (weight >= 0 && levelWeight(entry.level) < weight) {
            continue;
        }
        result.prepend(entry);
    }
    return result;
}

void LogBus::clear()
{
    QMutexLocker locker(&m_mutex);
    m_entries.clear();
}
