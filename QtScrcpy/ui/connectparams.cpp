#include "connectparams.h"

#include <QCoreApplication>
#include <QFileInfo>
#include <QRandomGenerator>

namespace connectparams
{

quint32 bitRate(const QString &valueText, const QString &unitText)
{
    return valueText.trimmed().toUInt() * (unitText == QString("Mbps") ? 1000000 : 1000);
}

const QString &serverPath()
{
    static QString serverPath;
    if (serverPath.isEmpty()) {
        serverPath = QString::fromLocal8Bit(qgetenv("QTSCRCPY_SERVER_PATH"));
        QFileInfo fileInfo(serverPath);
        if (serverPath.isEmpty() || !fileInfo.isFile()) {
            serverPath = QCoreApplication::applicationDirPath() + "/scrcpy-server";
        }
    }
    return serverPath;
}

qsc::DeviceParams buildDeviceParams(const QString &serial,
                                    const UserBootConfig &config,
                                    const QString &maxSizeText,
                                    const QString &recordFileFormat,
                                    const QString &scriptText)
{
    // this is ok that "original" toUshort is 0
    const quint16 videoSize = maxSizeText.trimmed().toUShort();
    qsc::DeviceParams params;
    params.serial = serial;
    params.maxSize = videoSize;
    params.bitRate = config.bitRate;
    // on devices with Android >= 10, the capture frame rate can be limited
    params.maxFps = static_cast<quint32>(Config::getInstance().getMaxFps());
    params.closeScreen = config.autoOffScreen;
    params.useReverse = config.reverseConnect;
    params.display = !config.recordBackground;
    params.renderExpiredFrames = Config::getInstance().getRenderExpiredFrames();
    params.lockVideoOrientation = config.lockOrientationIndex - 1;
    params.stayAwake = config.keepAlive;
    params.recordFile = config.recordScreen;
    params.recordPath = config.recordPath.trimmed();
    params.recordFileFormat = recordFileFormat.trimmed();
    params.serverLocalPath = serverPath();
    params.serverRemotePath = Config::getInstance().getServerPath();
    params.pushFilePath = Config::getInstance().getPushFilePath();
    params.gameScript = scriptText;
    params.serverVersion = Config::getInstance().getServerVersion();
    params.logLevel = Config::getInstance().getLogLevel();
    params.codecOptions = Config::getInstance().getCodecOptions();
    params.codecName = Config::getInstance().getCodecName();
    params.scid = QRandomGenerator::global()->bounded(1, 10000) & 0x7FFFFFFF;
    return params;
}

} // namespace connectparams
