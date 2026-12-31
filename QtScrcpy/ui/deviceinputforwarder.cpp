#include "deviceinputforwarder.h"

#include <QDebug>
#include <QKeyEvent>
#include <QMouseEvent>
#include <QWheelEvent>
#include <utility>

#include "mousetap/mousetap.h"
#include "qyuvopenglwidget.h"
#include "../QtScrcpyCore/include/QtScrcpyCore.h"

DeviceInputForwarder::DeviceInputForwarder(QWidget *host, QWidget *keepRatioWidget, Callbacks callbacks)
    : m_host(host), m_keepRatioWidget(keepRatioWidget), m_callbacks(std::move(callbacks))
{
}

void DeviceInputForwarder::enableRawInput()
{
    m_rawInputBuffer.resize(static_cast<int>(sizeof(RAWINPUT)));
    registerRawInput(reinterpret_cast<HWND>(m_host->winId()));
}

void DeviceInputForwarder::registerRawInput(void *hwnd)
{
    RAWINPUTDEVICE rid[1];
    rid[0].usUsagePage = 0x01;        // 0x01
    rid[0].usUsage = 0x02;            // 0x02
    rid[0].dwFlags = RIDEV_INPUTSINK; // 后台接收数据
    rid[0].hwndTarget = static_cast<HWND>(hwnd); // 目标窗口句柄
    if (!RegisterRawInputDevices(rid, 1, sizeof(rid[0]))) {
        qDebug() << "注册失败: " << GetLastError();
    }
}

int DeviceInputForwarder::nativeEvent(const QByteArray &eventType, void *message, long *result)
{
    Q_UNUSED(eventType)
    Q_UNUSED(result)
    // 编辑键位期间截获鼠标，不让原始鼠标输入继续驱动游戏映射
    if (m_callbacks.editingKeyMap && m_callbacks.editingKeyMap()) {
        return 0;
    }
    const auto device = qsc::IDeviceManage::getInstance().getDevice(m_callbacks.serial ? m_callbacks.serial() : QString());
    if (!device) {
        return 0;
    }
    MSG *msg = static_cast<MSG *>(message);
    if (msg->message == WM_INPUT) {
        // 非“游戏视角鼠标移动映射”场景不需要原始鼠标输入：
        // 直接交回默认窗口过程完成 WM_INPUT 清理，跳过 GetRawInputData 与缓冲分配
        if (!device->needsRawMouseInput()) {
            return 0;
        }

        const HRAWINPUT hRawInput = reinterpret_cast<HRAWINPUT>(msg->lParam);
        qsc::IDevice *devicePtr = device.data();
        auto handleRawInput = [devicePtr](const RAWINPUT *raw) {
            if (raw->header.dwType != RIM_TYPEMOUSE) {
                return;
            }
            // 解析鼠标数据
            const int dx = raw->data.mouse.lLastX; // X 方向相对位移
            const int dy = raw->data.mouse.lLastY; // Y 方向相对位移
            const DWORD buttons = raw->data.mouse.ulButtons;
            // 处理按钮状态（如 RI_MOUSE_LEFT_BUTTON_DOWN）
            emit devicePtr->rawMouseEvent(dx, dy, buttons);
        };

        // 快路径：复用成员缓冲区，正常鼠标输入只调用一次 GetRawInputData
        UINT dwSize = static_cast<UINT>(m_rawInputBuffer.size());
        const UINT ret = GetRawInputData(hRawInput, RID_INPUT, m_rawInputBuffer.data(), &dwSize, sizeof(RAWINPUTHEADER));
        if (ret == dwSize && dwSize >= sizeof(RAWINPUTHEADER) && dwSize <= static_cast<UINT>(m_rawInputBuffer.size())) {
            handleRawInput(reinterpret_cast<const RAWINPUT *>(m_rawInputBuffer.constData()));
            return 1; // 已处理消息
        }

        // 回退保护：返回大小超过固定缓冲区（异常/HID 等）时查询所需大小并临时读取
        UINT requiredSize = 0;
        if (GetRawInputData(hRawInput, RID_INPUT, nullptr, &requiredSize, sizeof(RAWINPUTHEADER)) != 0 || requiredSize == 0) {
            return 0;
        }
        QByteArray fallbackBuffer(static_cast<int>(requiredSize), 0);
        if (GetRawInputData(hRawInput, RID_INPUT, fallbackBuffer.data(), &requiredSize, sizeof(RAWINPUTHEADER)) == requiredSize) {
            handleRawInput(reinterpret_cast<const RAWINPUT *>(fallbackBuffer.data()));
        }
        return 1; // 已处理消息
    }
    if (msg->message == WM_ACTIVATEAPP) {
        if (msg->wParam == TRUE) {
            emit device->activated(true);
        } else {
            emit device->activated(false);
        }
        return 1; // 已处理消息
    }
    return -1;
}

QRect DeviceInputForwarder::getGrabCursorRect()
{
    QRect rc;
    QYUVOpenGLWidget *videoWidget = m_callbacks.videoWidget ? m_callbacks.videoWidget() : nullptr;
    if (!videoWidget) {
        return rc;
    }
#if defined(Q_OS_WIN32)
    rc = QRect(m_keepRatioWidget->mapToGlobal(videoWidget->pos()), videoWidget->size());
    // high dpi support
    rc.setTopLeft(rc.topLeft() * videoWidget->devicePixelRatioF());
    rc.setBottomRight(rc.bottomRight() * videoWidget->devicePixelRatioF());

    rc.setX(rc.x() + 10);
    rc.setY(rc.y() + 10);
    rc.setWidth(rc.width() - 20);
    rc.setHeight(rc.height() - 20);
#elif defined(Q_OS_OSX)
    rc = videoWidget->geometry();
    rc.setTopLeft(m_keepRatioWidget->mapToGlobal(rc.topLeft()));
    rc.setBottomRight(m_keepRatioWidget->mapToGlobal(rc.bottomRight()));

    rc.setX(rc.x() + 10);
    rc.setY(rc.y() + 10);
    rc.setWidth(rc.width() - 20);
    rc.setHeight(rc.height() - 20);
#elif defined(Q_OS_LINUX)
    rc = QRect(m_keepRatioWidget->mapToGlobal(videoWidget->pos()), videoWidget->size());
    // high dpi support -- taken from the WIN32 section and untested
    rc.setTopLeft(rc.topLeft() * videoWidget->devicePixelRatioF());
    rc.setBottomRight(rc.bottomRight() * videoWidget->devicePixelRatioF());

    rc.setX(rc.x() + 10);
    rc.setY(rc.y() + 10);
    rc.setWidth(rc.width() - 20);
    rc.setHeight(rc.height() - 20);
#endif
    return rc;
}

void DeviceInputForwarder::grabCursor(bool grab)
{
    QRect rc = getGrabCursorRect();
    MouseTap::getInstance()->enableMouseEventTap(rc, grab);
}

void DeviceInputForwarder::mousePressEvent(QMouseEvent *event)
{
    QYUVOpenGLWidget *videoWidget = m_callbacks.videoWidget ? m_callbacks.videoWidget() : nullptr;
    if (!videoWidget) {
        return;
    }
    auto device = qsc::IDeviceManage::getInstance().getDevice(m_callbacks.serial ? m_callbacks.serial() : QString());
    if (event->button() == Qt::MiddleButton) {
        if (device && !device->isCurrentCustomKeymap()) {
            device->postGoHome();
            return;
        }
    }

    if (event->button() == Qt::RightButton) {
        if (device && !device->isCurrentCustomKeymap()) {
            device->postGoBack();
            return;
        }
    }

    if (videoWidget->geometry().contains(event->pos())) {
        if (!device) {
            return;
        }
        event->setLocalPos(videoWidget->mapFrom(m_host, event->localPos().toPoint()));
        emit device->mouseEvent(event, videoWidget->frameSize(), videoWidget->size());

        // debug keymap pos
        if (event->button() == Qt::LeftButton) {
            qreal x = event->localPos().x() / videoWidget->size().width();
            qreal y = event->localPos().y() / videoWidget->size().height();
            QString posTip = QString(R"("pos": {"x": %1, "y": %2})").arg(x).arg(y);
            qInfo() << posTip.toStdString().c_str();
        }
    } else {
        if (event->button() == Qt::LeftButton) {
            m_dragPosition = event->globalPos() - m_host->frameGeometry().topLeft();
            event->accept();
        }
    }
}

void DeviceInputForwarder::mouseReleaseEvent(QMouseEvent *event)
{
    QYUVOpenGLWidget *videoWidget = m_callbacks.videoWidget ? m_callbacks.videoWidget() : nullptr;
    if (!videoWidget) {
        return;
    }
    auto device = qsc::IDeviceManage::getInstance().getDevice(m_callbacks.serial ? m_callbacks.serial() : QString());
    if (m_dragPosition.isNull()) {
        if (!device) {
            return;
        }
        event->setLocalPos(videoWidget->mapFrom(m_host, event->localPos().toPoint()));
        // local check
        QPointF local = event->localPos();
        if (local.x() < 0) {
            local.setX(0);
        }
        if (local.x() > videoWidget->width()) {
            local.setX(videoWidget->width());
        }
        if (local.y() < 0) {
            local.setY(0);
        }
        if (local.y() > videoWidget->height()) {
            local.setY(videoWidget->height());
        }
        event->setLocalPos(local);
        emit device->mouseEvent(event, videoWidget->frameSize(), videoWidget->size());
    } else {
        m_dragPosition = QPoint(0, 0);
    }
}

void DeviceInputForwarder::mouseMoveEvent(QMouseEvent *event)
{
    QYUVOpenGLWidget *videoWidget = m_callbacks.videoWidget ? m_callbacks.videoWidget() : nullptr;
    if (!videoWidget) {
        return;
    }
    auto device = qsc::IDeviceManage::getInstance().getDevice(m_callbacks.serial ? m_callbacks.serial() : QString());
    if (videoWidget->geometry().contains(event->pos())) {
        if (!device) {
            return;
        }
        event->setLocalPos(videoWidget->mapFrom(m_host, event->localPos().toPoint()));
        emit device->mouseEvent(event, videoWidget->frameSize(), videoWidget->size());
    } else if (!m_dragPosition.isNull() && !m_host->isFullScreen()) {
        if (event->buttons() & Qt::LeftButton) {
            m_host->move(event->globalPos() - m_dragPosition);
            event->accept();
        }
    }
}

void DeviceInputForwarder::mouseDoubleClickEvent(QMouseEvent *event)
{
    QYUVOpenGLWidget *videoWidget = m_callbacks.videoWidget ? m_callbacks.videoWidget() : nullptr;
    if (!videoWidget) {
        return;
    }
    auto device = qsc::IDeviceManage::getInstance().getDevice(m_callbacks.serial ? m_callbacks.serial() : QString());
    if (event->button() == Qt::LeftButton && !videoWidget->geometry().contains(event->pos())) {
        if (!m_host->isMaximized() && !m_host->isFullScreen()) {
            if (m_callbacks.removeBlackRect) {
                m_callbacks.removeBlackRect();
            }
        }
    }

    if (event->button() == Qt::RightButton && device && !device->isCurrentCustomKeymap()) {
        emit device->postBackOrScreenOn(event->type() == QEvent::MouseButtonPress);
    }

    if (videoWidget->geometry().contains(event->pos())) {
        if (!device) {
            return;
        }
        event->setLocalPos(videoWidget->mapFrom(m_host, event->localPos().toPoint()));
        emit device->mouseEvent(event, videoWidget->frameSize(), videoWidget->size());
    }
}

void DeviceInputForwarder::wheelEvent(QWheelEvent *event)
{
    QYUVOpenGLWidget *videoWidget = m_callbacks.videoWidget ? m_callbacks.videoWidget() : nullptr;
    if (!videoWidget) {
        return;
    }
    auto device = qsc::IDeviceManage::getInstance().getDevice(m_callbacks.serial ? m_callbacks.serial() : QString());
#if QT_VERSION >= QT_VERSION_CHECK(5, 15, 0)
    if (videoWidget->geometry().contains(event->position().toPoint())) {
        if (!device) {
            return;
        }
        QPointF pos = videoWidget->mapFrom(m_host, event->position().toPoint());
        QWheelEvent wheelEvent(
            pos, event->globalPosition(), event->pixelDelta(), event->angleDelta(), event->buttons(), event->modifiers(), event->phase(), event->inverted());
#else
    if (videoWidget->geometry().contains(event->pos())) {
        if (!device) {
            return;
        }
        QPointF pos = videoWidget->mapFrom(m_host, event->pos());

        QWheelEvent wheelEvent(
            pos,
            event->globalPosF(),
            event->pixelDelta(),
            event->angleDelta(),
            event->delta(),
            event->orientation(),
            event->buttons(),
            event->modifiers(),
            event->phase(),
            event->source(),
            event->inverted());
#endif
        emit device->wheelEvent(&wheelEvent, videoWidget->frameSize(), videoWidget->size());
    }
}

void DeviceInputForwarder::keyPressEvent(QKeyEvent *event)
{
    auto device = qsc::IDeviceManage::getInstance().getDevice(m_callbacks.serial ? m_callbacks.serial() : QString());
    if (!device) {
        return;
    }
    QYUVOpenGLWidget *videoWidget = m_callbacks.videoWidget ? m_callbacks.videoWidget() : nullptr;
    if (!videoWidget) {
        return;
    }
    if (Qt::Key_F11 == event->key() && !event->isAutoRepeat()) {
        if (m_callbacks.switchMaximumWindow) {
            m_callbacks.switchMaximumWindow();
        }
    }
    emit device->keyEvent(event, videoWidget->frameSize(), videoWidget->size());
}

void DeviceInputForwarder::keyReleaseEvent(QKeyEvent *event)
{
    auto device = qsc::IDeviceManage::getInstance().getDevice(m_callbacks.serial ? m_callbacks.serial() : QString());
    if (!device) {
        return;
    }
    QYUVOpenGLWidget *videoWidget = m_callbacks.videoWidget ? m_callbacks.videoWidget() : nullptr;
    if (!videoWidget) {
        return;
    }
    emit device->keyEvent(event, videoWidget->frameSize(), videoWidget->size());
}
