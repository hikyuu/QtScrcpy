#ifndef CLITESTHELPERS_H
#define CLITESTHELPERS_H

#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QString>
#include <QStringList>

#include "clicommands.h"
#include "cliuiadapter.h"

namespace clitest
{

inline QString compactJson(const QJsonObject &object)
{
    return QString::fromUtf8(QJsonDocument(object).toJson(QJsonDocument::Compact));
}

inline QString positionalSample(const cli::PositionalSpec &pos)
{
    switch (pos.type) {
    case cli::ArgType::Int:
        return QStringLiteral("42");
    case cli::ArgType::StringList:
        return QStringLiteral("shell");
    case cli::ArgType::String:
    default:
        return QStringLiteral("dev-sample");
    }
}

inline QStringList requiredPositionals(const cli::CommandSpec &spec)
{
    QStringList result;
    for (int i = 0; i < spec.positionals.size(); ++i) {
        const cli::PositionalSpec &pos = spec.positionals.at(i);
        if (!pos.required) {
            continue;
        }
        if (pos.variadic) {
            result << QStringLiteral("shell") << QStringLiteral("ls");
        } else {
            result << positionalSample(pos);
        }
    }
    return result;
}

inline const cli::OptionSpec *findOptionByJsonKey(const cli::CommandSpec &spec, const QString &jsonKey)
{
    for (int i = 0; i < spec.options.size(); ++i) {
        if (spec.options.at(i).jsonKey == jsonKey) {
            return &spec.options.at(i);
        }
    }
    return nullptr;
}

inline bool buildFromCli(const QStringList &argv, QJsonObject &args, QString &error)
{
    cli::ParsedArgs parsed;
    if (!cli::parseArgs(argv, parsed, error)) {
        return false;
    }
    const cli::CommandSpec *spec = cli::findCommand(parsed.command);
    if (!spec) {
        error = QString("unknown command: %1").arg(parsed.command);
        return false;
    }
    if (!cli::buildRequestArgs(*spec, parsed, args, error)) {
        return false;
    }
    return cli::validateRequestArgs(*spec, args, error);
}

inline bool expectRequestArgs(const QStringList &argv, const QJsonObject &expected, QString &message)
{
    QJsonObject actual;
    QString error;
    if (!buildFromCli(argv, actual, error)) {
        message = error;
        return false;
    }
    if (actual != expected) {
        message = QString("argv=[%1]\n actual=%2\n expect=%3")
                      .arg(argv.join(" "), compactJson(actual), compactJson(expected));
        return false;
    }
    return true;
}

inline bool expectMissingArgumentMessage(const QStringList &argv, const QString &expectedError, QString &message)
{
    cli::ParsedArgs parsed;
    QString error;
    if (!cli::parseArgs(argv, parsed, error)) {
        message = error;
        return false;
    }
    const cli::CommandSpec *spec = cli::findCommand(parsed.command);
    if (!spec) {
        message = QString("unknown command: %1").arg(parsed.command);
        return false;
    }
    QJsonObject args;
    if (cli::buildRequestArgs(*spec, parsed, args, error)) {
        message = "buildRequestArgs unexpectedly succeeded";
        return false;
    }
    if (error != expectedError) {
        message = error;
        return false;
    }
    return true;
}

class FakeUiAdapter : public CliUiAdapter
{
public:
    explicit FakeUiAdapter(const qsc::DeviceParams &base) : m_base(base), lastSerial() {}

    qsc::DeviceParams buildDeviceParams(const QString &serial) override
    {
        lastSerial = serial;
        qsc::DeviceParams params = m_base;
        params.serial = serial;
        return params;
    }

    QString lastSerial;

private:
    qsc::DeviceParams m_base;
};

inline QString readCliSource(const QString &relativePath)
{
    QFile file(QString::fromUtf8(QSCRCPY_CLI_DIR) + "/" + relativePath);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return QString();
    }
    return QString::fromUtf8(file.readAll());
}

inline QString stripLineComments(const QString &source)
{
    QStringList lines = source.split('\n');
    for (int i = 0; i < lines.size(); ++i) {
        const int pos = lines.at(i).indexOf("//");
        if (pos >= 0) {
            lines[i] = lines.at(i).left(pos);
        }
    }
    return lines.join('\n');
}

} // namespace clitest

#endif // CLITESTHELPERS_H
