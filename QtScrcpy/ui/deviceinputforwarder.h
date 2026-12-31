#ifndef DEVICEINPUTFORWARDER_H
#define DEVICEINPUTFORWARDER_H

#include <QByteArray>
#include <QPoint>
#include <QRect>
#include <QString>

#include <functional>

class QWidget;
class QYUVOpenGLWidget;
class QMouseEvent;
class QWheelEvent;
class QKeyEvent;

// 把宿主的原始输入与鼠标/滚轮/键盘事件转发给设备：
// nativeEvent(WM_INPUT/WM_ACTIVATEAPP)、原始鼠标输入注册、光标抓取矩形，
// 以及鼠标/滚轮/键盘/拖动/中右键/F11 的处理。宿主仅提供回调和串口，不反向依赖 VideoForm。
class DeviceInputForwarder
{
public:
    struct Callbacks
    {
        std::function<QString()> serial;
        std::function<QYUVOpenGLWidget *()> videoWidget;
        std::function<bool()> editingKeyMap;
        std::function<void()> switchMaximumWindow;
        std::function<void()> removeBlackRect;
    };

    DeviceInputForwarder(QWidget *host, QWidget *keepRatioWidget, Callbacks callbacks);

    // Windows：初始化复用缓冲区并注册原始鼠标输入
    void enableRawInput();
    // 返回值：-1 未处理（交回宿主默认处理）；0 已处理并返回 false；1 已处理并返回 true
    int nativeEvent(const QByteArray &eventType, void *message, long *result);
    QRect getGrabCursorRect();
    void grabCursor(bool grab);

    void mousePressEvent(QMouseEvent *event);
    void mouseReleaseEvent(QMouseEvent *event);
    void mouseMoveEvent(QMouseEvent *event);
    void mouseDoubleClickEvent(QMouseEvent *event);
    void wheelEvent(QWheelEvent *event);
    void keyPressEvent(QKeyEvent *event);
    void keyReleaseEvent(QKeyEvent *event);

private:
    void registerRawInput(void *hwnd);

    QWidget *m_host = nullptr;
    QWidget *m_keepRatioWidget = nullptr;
    Callbacks m_callbacks;

    QPoint m_dragPosition;
    // WM_INPUT 复用固定缓冲区（定时按 sizeof(RAWINPUT) 初始化一次），避免每次鼠标移动分配内存
    QByteArray m_rawInputBuffer;
};

#endif // DEVICEINPUTFORWARDER_H
