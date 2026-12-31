#ifndef VIDEOWINDOWCONTROLLER_H
#define VIDEOWINDOWCONTROLLER_H

#include <QMargins>

#include "keepratiowidget.h"
#include <QObject>
#include <QPoint>
#include <QSize>
#include <QString>

#include "windowgeometry.h"

class QWidget;
class KeepRatioWidget;

// 管理投屏窗口的外观与几何状态：皮肤边框、帧尺寸、窗口模式、窗口矩形持久化、
// 全屏/最大化切换。只操作传入的宿主 QWidget 与 keepRatioWidget，
// 工具条显隐等宿主职责通过信号通知，不反向依赖 VideoForm。
class VideoWindowController : public QObject
{
    Q_OBJECT
public:
    VideoWindowController(QWidget *host, KeepRatioWidget *keepRatioWidget, bool skin, QObject *parent = nullptr);

    void setSerial(const QString &serial);

    // 初次构造皮肤等值后，应用皮肤推导出的宽高比到 keepRatioWidget
    void applyInitialRatio();
    // 皮肤样式表与内容边距
    void updateStyleSheet(bool vertical);

    const QSize &frameSize() const;
    WindowMode windowMode() const;
    float widthHeightRatio() const;

    // 帧尺寸变化入口：更新宽高比并按当前窗口模式重算显示区
    void updateShowSize(const QSize &newSize);
    // 连接时统一入口：应用设备帧尺寸、窗口模式与上次保存的窗口矩形
    void applyStartupGeometry(const QSize &frameSize, WindowMode mode);
    // 切换窗口模式（幂等）：Normal / ShortSide1080，切换时按当前帧尺寸重算窗口
    void setWindowMode(WindowMode mode);
    // 窗口矩形持久化唯一出口
    void saveWindowRect();

    void resizeSquare();
    void removeBlackRect();
    void switchFullScreen();
    void switchMaximumWindow();

signals:
    // 全屏切换时请求宿主显示/隐藏工具条
    void toolFormVisibilityRequested(bool show);

private:
    QRect getScreenRect();
    QMargins getMargins(bool vertical);
    void moveCenter();
    // 按当前帧尺寸与窗口模式重算显示区并应用（含全屏/最大化退出、皮肤边框与最小/最大尺寸约束）
    void applyDisplaySize(bool vertical, bool clearSizeConstraints);

    QWidget *m_host = nullptr;
    KeepRatioWidget *m_keepRatioWidget = nullptr;
    QString m_serial;
    QSize m_frameSize;
    QSize m_normalSize;
    float m_widthHeightRatio = 0.5f;
    bool m_skin = true;
    WindowMode m_windowMode = WindowMode::Normal; // MOBA 模式下窗口短边固定为 1080
    QPoint m_fullScreenBeforePos;
};

#endif // VIDEOWINDOWCONTROLLER_H
