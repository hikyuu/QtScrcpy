#include "videowindowcontroller.h"

#include <QDebug>
#include <QGuiApplication>
#include <QLayout>
#include <QPixmap>
#include <QRect>
#include <QScreen>
#include <QWidget>
#include <QWindow>

#include "config.h"
#include "../QtScrcpyCore/include/QtScrcpyCore.h"

VideoWindowController::VideoWindowController(QWidget *host, KeepRatioWidget *keepRatioWidget, bool skin, QObject *parent)
    : QObject(parent), m_host(host), m_keepRatioWidget(keepRatioWidget), m_skin(skin)
{
    if (m_skin) {
        QPixmap phone;
        if (phone.load(":/res/phone.png")) {
            m_widthHeightRatio = 1.0f * phone.width() / phone.height();
        }
    }
}

void VideoWindowController::setSerial(const QString &serial)
{
    m_serial = serial;
}

void VideoWindowController::applyInitialRatio()
{
    m_keepRatioWidget->setWidthHeightRatio(m_widthHeightRatio);
}

const QSize &VideoWindowController::frameSize() const
{
    return m_frameSize;
}

WindowMode VideoWindowController::windowMode() const
{
    return m_windowMode;
}

float VideoWindowController::widthHeightRatio() const
{
    return m_widthHeightRatio;
}

QRect VideoWindowController::getScreenRect()
{
    QRect screenRect;
    QWidget *win = m_host->window();
    if (!win) {
        return screenRect;
    }

    QWindow *winHandle = win->windowHandle();
    QScreen *screen = QGuiApplication::primaryScreen();
    if (winHandle) {
        screen = winHandle->screen();
    }
    if (!screen) {
        return screenRect;
    }

    screenRect = screen->availableGeometry();
    return screenRect;
}

void VideoWindowController::moveCenter()
{
    QRect screenRect = getScreenRect();
    if (screenRect.isEmpty()) {
        qWarning() << "getScreenRect is empty";
        return;
    }
    // 窗口居中
    m_host->move(screenRect.center() - QRect(0, 0, m_host->size().width(), m_host->size().height()).center());
}

void VideoWindowController::resizeSquare()
{
    QRect screenRect = getScreenRect();
    if (screenRect.isEmpty()) {
        qWarning() << "getScreenRect is empty";
        return;
    }
    m_host->resize(screenRect.height(), screenRect.height());
}

void VideoWindowController::removeBlackRect()
{
    m_host->resize(m_keepRatioWidget->goodSize());
}

void VideoWindowController::updateStyleSheet(bool vertical)
{
    if (vertical) {
        m_host->setStyleSheet(R"(
                 #videoForm {
                     border-image: url(:/image/videoform/phone-v.png) 150px 65px 85px 65px;
                     border-width: 150px 65px 85px 65px;
                 }
                 )");
    } else {
        m_host->setStyleSheet(R"(
                 #videoForm {
                     border-image: url(:/image/videoform/phone-h.png) 65px 85px 65px 150px;
                     border-width: 65px 85px 65px 150px;
                 }
                 )");
    }
    if (m_host->layout()) {
        m_host->layout()->setContentsMargins(getMargins(vertical));
    }
}

QMargins VideoWindowController::getMargins(bool vertical)
{
    QMargins margins;
    if (vertical) {
        margins = QMargins(10, 68, 12, 62);
    } else {
        margins = QMargins(68, 12, 62, 10);
    }
    return margins;
}

void VideoWindowController::updateShowSize(const QSize &newSize)
{
    if (m_frameSize == newSize) {
        return;
    }
    if (newSize.width() <= 0 || newSize.height() <= 0) {
        return;
    }
    m_frameSize = newSize;
    m_widthHeightRatio = 1.0f * newSize.width() / newSize.height();
    m_keepRatioWidget->setWidthHeightRatio(m_widthHeightRatio);

    const bool vertical = m_widthHeightRatio < 1.0f;
    applyDisplaySize(vertical, m_windowMode == WindowMode::ShortSide1080);
}

void VideoWindowController::applyDisplaySize(bool vertical, bool clearSizeConstraints)
{
    QSize showSize = WindowGeometry::displaySize(m_frameSize, m_windowMode, getScreenRect().size());
    if (showSize.isEmpty()) {
        qWarning() << "getScreenRect is empty";
        return;
    }

    if (m_host->isFullScreen() && qsc::IDeviceManage::getInstance().getDevice(m_serial)) {
        switchFullScreen();
    }

    if (m_host->isMaximized()) {
        m_host->showNormal();
    }

    if (m_skin) {
        QMargins m = getMargins(vertical);
        showSize.setWidth(showSize.width() + m.left() + m.right());
        showSize.setHeight(showSize.height() + m.top() + m.bottom());
    }

    if (showSize != m_host->size()) {
        if (clearSizeConstraints) {
            // 清掉 showEvent/resizeEvent 遗留的宽高限制，避免 resize 被夹住
            m_host->setMinimumSize(0, 0);
            m_host->setMaximumSize(QWIDGETSIZE_MAX, QWIDGETSIZE_MAX);
        }
        m_host->resize(showSize);
        if (m_skin) {
            updateStyleSheet(vertical);
        }
        moveCenter();
    }
}

void VideoWindowController::applyStartupGeometry(const QSize &frameSize, WindowMode mode)
{
    if (frameSize.width() <= 0 || frameSize.height() <= 0) {
        return;
    }
    m_windowMode = mode;
    m_frameSize = frameSize;
    m_widthHeightRatio = 1.0f * frameSize.width() / frameSize.height();
    m_keepRatioWidget->setWidthHeightRatio(m_widthHeightRatio);

    const bool vertical = m_widthHeightRatio < 1.0f;
    const QRect savedRect = Config::getInstance().getRect(m_serial);
    const bool frameVertical = frameSize.height() > frameSize.width();
    const bool savedRectVertical = savedRect.height() > savedRect.width();
    if (mode == WindowMode::Normal && savedRect.isValid() && frameVertical == savedRectVertical) {
        // 普通模式恢复上次保存的窗口矩形（mark: resize is for fix setGeometry magneticwidget bug）
        if (m_skin) {
            updateStyleSheet(vertical);
        }
        m_host->resize(savedRect.size());
        m_host->setGeometry(savedRect);
        return;
    }
    applyDisplaySize(vertical, mode == WindowMode::ShortSide1080);
}

void VideoWindowController::setWindowMode(WindowMode mode)
{
    if (m_windowMode == mode) {
        return;
    }
    m_windowMode = mode;
    if (m_frameSize.width() <= 0 || m_frameSize.height() <= 0) {
        return;
    }
    m_widthHeightRatio = 1.0f * m_frameSize.width() / m_frameSize.height();
    m_keepRatioWidget->setWidthHeightRatio(m_widthHeightRatio);
    applyDisplaySize(m_widthHeightRatio < 1.0f, true);
    saveWindowRect();
}

void VideoWindowController::saveWindowRect()
{
    if (m_serial.isEmpty()) {
        return;
    }
    Config::getInstance().setRect(m_serial, m_host->geometry());
}

void VideoWindowController::switchFullScreen()
{
    if (m_host->isFullScreen()) {
        // 横屏全屏铺满全屏，恢复时，恢复保持宽高比
        if (m_widthHeightRatio > 1.0f) {
            m_keepRatioWidget->setWidthHeightRatio(m_widthHeightRatio);
        }

        m_host->showNormal();
        // back to normal size.
        m_host->resize(m_normalSize);
        // fullscreen window will move (0,0). qt bug?
        m_host->move(m_fullScreenBeforePos);

        if (m_skin) {
            updateStyleSheet(m_frameSize.height() > m_frameSize.width());
        }
        emit toolFormVisibilityRequested(true);
    } else {
        // 横屏全屏铺满全屏，不保持宽高比
        if (m_widthHeightRatio > 1.0f) {
            m_keepRatioWidget->setWidthHeightRatio(-1.0f);
        }

        // record current size before fullscreen, it will be used to rollback size after exit fullscreen.
        m_normalSize = m_host->size();

        m_fullScreenBeforePos = m_host->pos();
        // 这种临时增加标题栏再全屏的方案会导致收不到mousemove事件，导致setmousetrack失效
        emit toolFormVisibilityRequested(false);
        if (m_skin && m_host->layout()) {
            m_host->layout()->setContentsMargins(0, 0, 0, 0);
        }
        m_host->showFullScreen();
    }
}

void VideoWindowController::switchMaximumWindow()
{
    if (m_host->isFullScreen()) {
        // 横屏全屏铺满全屏，恢复时，恢复保持宽高比
        if (m_widthHeightRatio > 1.0f) {
            m_keepRatioWidget->setWidthHeightRatio(m_widthHeightRatio);
        }
        m_host->showNormal();
        // back to normal size.
        m_host->resize(m_normalSize);
        // fullscreen window will move (0,0). qt bug?
        m_host->move(m_fullScreenBeforePos);

        if (m_skin) {
            updateStyleSheet(m_frameSize.height() > m_frameSize.width());
        }
        emit toolFormVisibilityRequested(true);
#ifdef Q_OS_WIN32
        ClipCursor(nullptr); // 解除锁定
#endif
    } else {
        if (m_widthHeightRatio > 1.0f) {
            m_keepRatioWidget->setWidthHeightRatio(m_widthHeightRatio);
        }
        QScreen *screen = QGuiApplication::primaryScreen();
        if (!screen) {
            return;
        }
        double deviceRatio = (float)screen->size().width() / (float)screen->size().height();

        // record current size before fullscreen, it will be used to rollback size after exit fullscreen.
        m_normalSize = m_host->size();

        m_fullScreenBeforePos = m_host->pos();

        // 这种临时增加标题栏再全屏的方案会导致收不到mousemove事件，导致setmousetrack失效
        emit toolFormVisibilityRequested(false);
        if (m_skin && m_host->layout()) {
            m_host->layout()->setContentsMargins(0, 0, 0, 0);
        }
        m_host->showFullScreen();
        RECT rect; // 定义一个 RECT 结构体，表示锁定的范围
        // 设置 rect 的坐标，例如 (x, y, x + width, y + height)
        rect.left = 0;
        rect.top = 0;
        rect.right = 2560;
        rect.bottom = 1440;
#ifdef Q_OS_WIN32
        ClipCursor(&rect);
#endif
        if (deviceRatio > m_widthHeightRatio) {
            m_keepRatioWidget->resize(screen->size().height() * m_widthHeightRatio, screen->size().height());
        } else {
            m_keepRatioWidget->resize(screen->size().width(), screen->size().width() * m_widthHeightRatio);
        }
        // 全屏状态禁止电脑休眠、息屏
    }
}
