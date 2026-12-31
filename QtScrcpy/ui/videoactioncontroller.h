#ifndef VIDEOACTIONCONTROLLER_H
#define VIDEOACTIONCONTROLLER_H

#include <QString>

#include <functional>

class QWidget;
class QDropEvent;

// 承接 VideoForm 的全局快捷键（窗口/导航/音量/剪贴板）与 apk/push 拖放：
// QShortcut 以宿主控件为父对象，设备操作按 serial 现取设备，窗口动作由宿主回调提供。
class VideoActionController
{
public:
    struct WindowActions
    {
        std::function<void()> switchFullScreen;
        std::function<void()> switchMaximumWindow;
        std::function<void()> resizeSquare;
        std::function<void()> removeBlackRect;
    };

    VideoActionController(QWidget *host, WindowActions actions);

    void setSerial(const QString &serial);
    void installShortcut();
    void handleDrop(QDropEvent *event);

private:
    QWidget *m_host = nullptr;
    WindowActions m_actions;
    QString m_serial;
};

#endif // VIDEOACTIONCONTROLLER_H
