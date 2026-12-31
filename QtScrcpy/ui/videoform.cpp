#include <QDesktopWidget>
#include <QFileInfo>
#include <QLabel>
#include <QMessageBox>
#include <QMimeData>
#include <QMouseEvent>
#include <QPainter>
#include <QScreen>
#include <QShortcut>
#include <QStyle>
#include <QStyleOption>
#include <QThread>
#include <QTimer>
#include <QWindow>

#include "config.h"
#include "iconhelper.h"
#include "keymapeditor.h"
#include "maskwidget.h"
#include "mousetap/mousetap.h"
#include "qyuvopenglwidget.h"
#include "toolform.h"
#include "ui_videoform.h"
#include "videoform.h"
#include "../cli/deviceruntime.h"

VideoForm::VideoForm(bool framelessWindow, bool skin, QWidget *parent) : QWidget(parent), ui(new Ui::videoForm), m_skin(skin)
{
    ui->setupUi(this);
    initUI();
    installShortcut();
    updateShowSize(size());
    bool vertical = size().height() > size().width();
    if (m_skin) {
        updateStyleSheet(vertical);
    }
    if (framelessWindow) {
        setWindowFlags(windowFlags() | Qt::FramelessWindowHint);
    }
#if defined(Q_OS_WIN32)
    QThread *guiThread = QThread::currentThread();
    guiThread->setPriority(QThread::TimeCriticalPriority);
    setAttribute(Qt::WA_NativeWindow);                 // 确保窗口句柄有效
    m_rawInputBuffer.resize(static_cast<int>(sizeof(RAWINPUT)));
    registerRawInput(reinterpret_cast<HWND>(winId())); // 注册
#endif
}

VideoForm::~VideoForm()
{
    if (m_maskWidget) {
        m_maskWidget->hide();
        delete m_maskWidget.data();
        m_maskWidget = nullptr;
    }
    auto device = qsc::IDeviceManage::getInstance().getDevice(m_serial);
    if (device) {
        device->deRegisterDeviceObserver(this);
        if (device->getUserData() == static_cast<void *>(this)) {
            device->setUserData(Q_NULLPTR);
        }
    }
    delete ui;
}

void VideoForm::initUI()
{
    if (m_skin) {
        QPixmap phone;
        if (phone.load(":/res/phone.png")) {
            m_widthHeightRatio = 1.0f * phone.width() / phone.height();
        }

#ifndef Q_OS_OSX
        // mac下去掉标题栏影响showfullscreen
        // 去掉标题栏
        setWindowFlags(windowFlags() | Qt::FramelessWindowHint);
        // 根据图片构造异形窗口
        setAttribute(Qt::WA_TranslucentBackground);
#endif
    }

    m_videoWidget = new QYUVOpenGLWidget();
    m_videoWidget->hide();
    ui->keepRatioWidget->setWidget(m_videoWidget);
    ui->keepRatioWidget->setWidthHeightRatio(m_widthHeightRatio);

    m_fpsLabel = new QLabel(m_videoWidget);
    QFont ft;
    ft.setPointSize(15);
    ft.setWeight(QFont::Light);
    ft.setBold(true);
    m_fpsLabel->setFont(ft);
    m_fpsLabel->move(5, 15);
    m_fpsLabel->setMinimumWidth(100);
    m_fpsLabel->setStyleSheet(R"(QLabel {color: #00FF00;})");

    setMouseTracking(true);
    m_videoWidget->setMouseTracking(true);
    ui->keepRatioWidget->setMouseTracking(true);
}

bool VideoForm::nativeEvent(const QByteArray &eventType, void *message, long *result)
{
    // 编辑键位期间截获鼠标，不让原始鼠标输入继续驱动游戏映射
    if (m_keyMapEditor && m_keyMapEditor->isVisible()) {
        return false;
    }
    const auto device = qsc::IDeviceManage::getInstance().getDevice(m_serial);
    if (!device) {
        return false;
    }
    MSG *msg = static_cast<MSG *>(message);
    if (msg->message == WM_INPUT) {
        // 非“游戏视角鼠标移动映射”场景不需要原始鼠标输入：
        // 直接交回默认窗口过程完成 WM_INPUT 清理，跳过 GetRawInputData 与缓冲分配
        if (!device->needsRawMouseInput()) {
            return false;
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
            return true; // 已处理消息
        }

        // 回退保护：返回大小超过固定缓冲区（异常/HID 等）时查询所需大小并临时读取
        UINT requiredSize = 0;
        if (GetRawInputData(hRawInput, RID_INPUT, nullptr, &requiredSize, sizeof(RAWINPUTHEADER)) != 0 || requiredSize == 0) {
            return false;
        }
        QByteArray fallbackBuffer(static_cast<int>(requiredSize), 0);
        if (GetRawInputData(hRawInput, RID_INPUT, fallbackBuffer.data(), &requiredSize, sizeof(RAWINPUTHEADER)) == requiredSize) {
            handleRawInput(reinterpret_cast<const RAWINPUT *>(fallbackBuffer.data()));
        }
        return true; // 已处理消息
    }
    if (msg->message == WM_ACTIVATEAPP) {
        if (msg->wParam == TRUE) {
            //            qDebug() << "WM_ACTIVATEAPP activated";
            emit device->activated(true);
        } else {
            //            qDebug() << "WM_ACTIVATEAPP deactivated";
            emit device->activated(false);
        }
        return true; // 已处理消息
    }
    return QWidget::nativeEvent(eventType, message, result);
}

void VideoForm::registerRawInput(const HWND hwnd)
{
    RAWINPUTDEVICE rid[1];
    rid[0].usUsagePage = 0x01;        // 0x01
    rid[0].usUsage = 0x02;            // 0x02
    rid[0].dwFlags = RIDEV_INPUTSINK; // 后台接收数据
    rid[0].hwndTarget = hwnd;         // 目标窗口句柄
    if (!RegisterRawInputDevices(rid, 1, sizeof(rid[0]))) {
        qDebug() << "注册失败: " << GetLastError();
    }
}

QRect VideoForm::getGrabCursorRect()
{
    QRect rc;
#if defined(Q_OS_WIN32)
    rc = QRect(ui->keepRatioWidget->mapToGlobal(m_videoWidget->pos()), m_videoWidget->size());
    // high dpi support
    rc.setTopLeft(rc.topLeft() * m_videoWidget->devicePixelRatioF());
    rc.setBottomRight(rc.bottomRight() * m_videoWidget->devicePixelRatioF());

    rc.setX(rc.x() + 10);
    rc.setY(rc.y() + 10);
    rc.setWidth(rc.width() - 20);
    rc.setHeight(rc.height() - 20);
#elif defined(Q_OS_OSX)
    rc = m_videoWidget->geometry();
    rc.setTopLeft(ui->keepRatioWidget->mapToGlobal(rc.topLeft()));
    rc.setBottomRight(ui->keepRatioWidget->mapToGlobal(rc.bottomRight()));

    rc.setX(rc.x() + 10);
    rc.setY(rc.y() + 10);
    rc.setWidth(rc.width() - 20);
    rc.setHeight(rc.height() - 20);
#elif defined(Q_OS_LINUX)
    rc = QRect(ui->keepRatioWidget->mapToGlobal(m_videoWidget->pos()), m_videoWidget->size());
    // high dpi support -- taken from the WIN32 section and untested
    rc.setTopLeft(rc.topLeft() * m_videoWidget->devicePixelRatioF());
    rc.setBottomRight(rc.bottomRight() * m_videoWidget->devicePixelRatioF());

    rc.setX(rc.x() + 10);
    rc.setY(rc.y() + 10);
    rc.setWidth(rc.width() - 20);
    rc.setHeight(rc.height() - 20);
#endif
    return rc;
}

const QSize &VideoForm::frameSize()
{
    return m_frameSize;
}

void VideoForm::resizeSquare()
{
    QRect screenRect = getScreenRect();
    if (screenRect.isEmpty()) {
        qWarning() << "getScreenRect is empty";
        return;
    }
    resize(screenRect.height(), screenRect.height());
}

void VideoForm::removeBlackRect()
{
    resize(ui->keepRatioWidget->goodSize());
}

void VideoForm::showFPS(bool show)
{
    if (!m_fpsLabel) {
        return;
    }
    m_fpsLabel->setVisible(show);
}

void VideoForm::updateRender(const qsc::VideoFrame &frame)
{
    if (m_videoWidget->isHidden()) {
        if (m_loadingWidget) {
            m_loadingWidget->close();
        }
        m_videoWidget->show();
    }

    updateShowSize(QSize(frame.width, frame.height));
    m_videoWidget->setFrameSize(QSize(frame.width, frame.height));
    m_videoWidget->updateTextures(frame.dataY, frame.dataU, frame.dataV, frame.linesizeY, frame.linesizeU, frame.linesizeV, frame.owner);
}

void VideoForm::setSerial(const QString &serial)
{
    m_serial = serial;
    auto device = qsc::IDeviceManage::getInstance().getDevice(m_serial);
    if (device) {
        connect(device.data(), &qsc::IDevice::keyMapChanged, this, &VideoForm::invalidateMask, Qt::UniqueConnection);
        // 设备销毁时转换器/keymap 随之失效，兜底丢弃遮罩层
        connect(device.data(), &QObject::destroyed, this, &VideoForm::invalidateMask, Qt::UniqueConnection);
    }
}

void VideoForm::invalidateMask()
{
    if (!m_maskWidget) {
        return;
    }
    m_maskWidget->hide();
    m_maskWidget->deleteLater();
    m_maskWidget = nullptr;
}

void VideoForm::toggleMask()
{
    auto device = qsc::IDeviceManage::getInstance().getDevice(m_serial);
    if (!device) {
        return;
    }
    // setSerial 时设备可能尚未注册，这里再兜底建立一次唯一连接
    connect(device.data(), &qsc::IDevice::keyMapChanged, this, &VideoForm::invalidateMask, Qt::UniqueConnection);
    connect(device.data(), &QObject::destroyed, this, &VideoForm::invalidateMask, Qt::UniqueConnection);

    const KeyMap *keyMap = device->keyMap();
    if (!keyMap) {
        // 当前不是带键位脚本的转换器（普通模式），保持旧行为：不创建/不切换遮罩
        return;
    }
    if (!m_maskWidget) {
        m_maskWidget = new MaskWidget(this, keyMap);
    } else {
        m_maskWidget->setKeyMap(keyMap);
    }
    m_maskWidget->setGeometry(rect());
    if (m_maskWidget->isVisible()) {
        m_maskWidget->hide();
    } else {
        m_maskWidget->show();
        m_maskWidget->updateMask();
    }
}

void VideoForm::toggleKeyMapEditor()
{
    if (m_keyMapEditor) {
        m_keyMapEditor->requestClose();
        return;
    }
    emit editKeyMapRequested(m_serial);
}

void VideoForm::openKeyMapEditor(const QString &filePath, const QString &scriptText)
{
    if (m_keyMapEditor) {
        return;
    }
    if (m_maskWidget && m_maskWidget->isVisible()) {
        m_maskWidget->hide();
    }
    m_keyMapEditor = new KeyMapEditorOverlay(this, filePath, scriptText);
    connect(m_keyMapEditor.data(), &KeyMapEditorOverlay::scriptSaved, this, &VideoForm::onKeyMapEditorSaved);
    connect(m_keyMapEditor.data(), &KeyMapEditorOverlay::closed, this, &VideoForm::closeKeyMapEditor);
    m_keyMapEditor->setGeometry(rect());
    updateKeyMapEditorGeometry();
    m_keyMapEditor->show();
    m_keyMapEditor->raise();
    m_keyMapEditor->setFocus(Qt::OtherFocusReason);
}

void VideoForm::closeKeyMapEditor()
{
    if (!m_keyMapEditor) {
        return;
    }
    m_keyMapEditor->hide();
    m_keyMapEditor->deleteLater();
    m_keyMapEditor = nullptr;
}

void VideoForm::updateKeyMapEditorGeometry()
{
    if (!m_keyMapEditor) {
        return;
    }
    m_keyMapEditor->setGeometry(rect());
    if (!m_videoWidget) {
        m_keyMapEditor->setVideoRect(QRect());
        return;
    }
    const QRect videoRect(m_videoWidget->mapTo(this, QPoint(0, 0)), m_videoWidget->size());
    m_keyMapEditor->setVideoRect(videoRect);
}

void VideoForm::onKeyMapEditorSaved(const QString &filePath, const QString &scriptText)
{
    emit keyMapScriptSaved(m_serial, filePath, scriptText);
}

void VideoForm::showToolForm(bool show)
{
    if (!m_toolForm) {
        m_toolForm = new ToolForm(this, ToolForm::AP_OUTSIDE_RIGHT);
        m_toolForm->setSerial(m_serial);
    }
    m_toolForm->move(pos().x() + geometry().width(), pos().y() + 30);
    m_toolForm->setVisible(show);
}

void VideoForm::moveCenter()
{
    QRect screenRect = getScreenRect();
    if (screenRect.isEmpty()) {
        qWarning() << "getScreenRect is empty";
        return;
    }
    // 窗口居中
    move(screenRect.center() - QRect(0, 0, size().width(), size().height()).center());
}

void VideoForm::installShortcut()
{
    QShortcut *shortcut = nullptr;

    // switchFullScreen
    shortcut = new QShortcut(QKeySequence("Ctrl+Alt+f"), this);
    shortcut->setAutoRepeat(false);
    connect(shortcut, &QShortcut::activated, this, [this]() {
        auto device = qsc::IDeviceManage::getInstance().getDevice(m_serial);
        if (!device) {
            return;
        }
        switchFullScreen();
    });

    // resizeSquare
    shortcut = new QShortcut(QKeySequence("Ctrl+g"), this);
    shortcut->setAutoRepeat(false);
    connect(shortcut, &QShortcut::activated, this, [this]() { resizeSquare(); });

    // removeBlackRect
    shortcut = new QShortcut(QKeySequence("Ctrl+w"), this);
    shortcut->setAutoRepeat(false);
    connect(shortcut, &QShortcut::activated, this, [this]() { removeBlackRect(); });

    // postGoHome
    shortcut = new QShortcut(QKeySequence("Ctrl+h"), this);
    shortcut->setAutoRepeat(false);
    connect(shortcut, &QShortcut::activated, this, [this]() {
        auto device = qsc::IDeviceManage::getInstance().getDevice(m_serial);
        if (!device) {
            return;
        }
        device->postGoHome();
    });

    // postGoBack
    shortcut = new QShortcut(QKeySequence("Ctrl+b"), this);
    shortcut->setAutoRepeat(false);
    connect(shortcut, &QShortcut::activated, this, [this]() {
        auto device = qsc::IDeviceManage::getInstance().getDevice(m_serial);
        if (!device) {
            return;
        }
        device->postGoBack();
    });

    // postAppSwitch
    shortcut = new QShortcut(QKeySequence("Ctrl+s"), this);
    shortcut->setAutoRepeat(false);
    connect(shortcut, &QShortcut::activated, this, [this]() {
        auto device = qsc::IDeviceManage::getInstance().getDevice(m_serial);
        if (!device) {
            return;
        }
        emit device->postAppSwitch();
    });

    // postGoMenu
    shortcut = new QShortcut(QKeySequence("Ctrl+m"), this);
    shortcut->setAutoRepeat(false);
    connect(shortcut, &QShortcut::activated, this, [this]() {
        auto device = qsc::IDeviceManage::getInstance().getDevice(m_serial);
        if (!device) {
            return;
        }
        device->postGoMenu();
    });

    // postVolumeUp
    shortcut = new QShortcut(QKeySequence("Ctrl+up"), this);
    connect(shortcut, &QShortcut::activated, this, [this]() {
        auto device = qsc::IDeviceManage::getInstance().getDevice(m_serial);
        if (!device) {
            return;
        }
        emit device->postVolumeUp();
    });

    // postVolumeDown
    shortcut = new QShortcut(QKeySequence("Ctrl+down"), this);
    connect(shortcut, &QShortcut::activated, this, [this]() {
        auto device = qsc::IDeviceManage::getInstance().getDevice(m_serial);
        if (!device) {
            return;
        }
        emit device->postVolumeDown();
    });

    // postPower
    shortcut = new QShortcut(QKeySequence("Ctrl+p"), this);
    shortcut->setAutoRepeat(false);
    connect(shortcut, &QShortcut::activated, this, [this]() {
        auto device = qsc::IDeviceManage::getInstance().getDevice(m_serial);
        if (!device) {
            return;
        }
        emit device->postPower();
    });

    shortcut = new QShortcut(QKeySequence("Ctrl+o"), this);
    shortcut->setAutoRepeat(false);
    connect(shortcut, &QShortcut::activated, this, [this]() {
        auto device = qsc::IDeviceManage::getInstance().getDevice(m_serial);
        if (!device) {
            return;
        }
        emit device->setScreenPowerMode(false);
    });

    // expandNotificationPanel
    shortcut = new QShortcut(QKeySequence("Ctrl+n"), this);
    shortcut->setAutoRepeat(false);
    connect(shortcut, &QShortcut::activated, this, [this]() {
        auto device = qsc::IDeviceManage::getInstance().getDevice(m_serial);
        if (!device) {
            return;
        }
        emit device->expandNotificationPanel();
    });

    // collapsePanel
    shortcut = new QShortcut(QKeySequence("Ctrl+Shift+n"), this);
    shortcut->setAutoRepeat(false);
    connect(shortcut, &QShortcut::activated, this, [this]() {
        auto device = qsc::IDeviceManage::getInstance().getDevice(m_serial);
        if (!device) {
            return;
        }
        emit device->collapsePanel();
    });

    // copy
    shortcut = new QShortcut(QKeySequence("Ctrl+c"), this);
    shortcut->setAutoRepeat(false);
    connect(shortcut, &QShortcut::activated, this, [this]() {
        auto device = qsc::IDeviceManage::getInstance().getDevice(m_serial);
        if (!device) {
            return;
        }
        emit device->postCopy();
    });

    // cut
    shortcut = new QShortcut(QKeySequence("Ctrl+x"), this);
    shortcut->setAutoRepeat(false);
    connect(shortcut, &QShortcut::activated, this, [this]() {
        auto device = qsc::IDeviceManage::getInstance().getDevice(m_serial);
        if (!device) {
            return;
        }
        emit device->postCut();
    });

    // clipboardPaste
    shortcut = new QShortcut(QKeySequence("Ctrl+v"), this);
    shortcut->setAutoRepeat(false);
    connect(shortcut, &QShortcut::activated, this, [this]() {
        auto device = qsc::IDeviceManage::getInstance().getDevice(m_serial);
        if (!device) {
            return;
        }
        emit device->setDeviceClipboard();
    });

    // setDeviceClipboard
    shortcut = new QShortcut(QKeySequence("Ctrl+Shift+v"), this);
    shortcut->setAutoRepeat(false);
    connect(shortcut, &QShortcut::activated, this, [this]() {
        auto device = qsc::IDeviceManage::getInstance().getDevice(m_serial);
        if (!device) {
            return;
        }
        emit device->clipboardPaste();
    });
}

QRect VideoForm::getScreenRect()
{
    QRect screenRect;
    QWidget *win = window();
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

void VideoForm::updateStyleSheet(bool vertical)
{
    if (vertical) {
        setStyleSheet(R"(
                 #videoForm {
                     border-image: url(:/image/videoform/phone-v.png) 150px 65px 85px 65px;
                     border-width: 150px 65px 85px 65px;
                 }
                 )");
    } else {
        setStyleSheet(R"(
                 #videoForm {
                     border-image: url(:/image/videoform/phone-h.png) 65px 85px 65px 150px;
                     border-width: 65px 85px 65px 150px;
                 }
                 )");
    }
    layout()->setContentsMargins(getMargins(vertical));
}

QMargins VideoForm::getMargins(bool vertical)
{
    QMargins margins;
    if (vertical) {
        margins = QMargins(10, 68, 12, 62);
    } else {
        margins = QMargins(68, 12, 62, 10);
    }
    return margins;
}

void VideoForm::updateShowSize(const QSize &newSize)
{
    if (m_frameSize == newSize) {
        return;
    }
    if (newSize.width() <= 0 || newSize.height() <= 0) {
        return;
    }
    m_frameSize = newSize;
    m_widthHeightRatio = 1.0f * newSize.width() / newSize.height();
    ui->keepRatioWidget->setWidthHeightRatio(m_widthHeightRatio);

    const bool vertical = m_widthHeightRatio < 1.0f;
    applyDisplaySize(vertical, m_windowMode == WindowMode::ShortSide1080);
}

void VideoForm::applyDisplaySize(bool vertical, bool clearSizeConstraints)
{
    QSize showSize = WindowGeometry::displaySize(m_frameSize, m_windowMode, getScreenRect().size());
    if (showSize.isEmpty()) {
        qWarning() << "getScreenRect is empty";
        return;
    }

    if (isFullScreen() && qsc::IDeviceManage::getInstance().getDevice(m_serial)) {
        switchFullScreen();
    }

    if (isMaximized()) {
        showNormal();
    }

    if (m_skin) {
        QMargins m = getMargins(vertical);
        showSize.setWidth(showSize.width() + m.left() + m.right());
        showSize.setHeight(showSize.height() + m.top() + m.bottom());
    }

    if (showSize != size()) {
        if (clearSizeConstraints) {
            // 清掉 showEvent/resizeEvent 遗留的宽高限制，避免 resize 被夹住
            setMinimumSize(0, 0);
            setMaximumSize(QWIDGETSIZE_MAX, QWIDGETSIZE_MAX);
        }
        resize(showSize);
        if (m_skin) {
            updateStyleSheet(vertical);
        }
        moveCenter();
    }
}

void VideoForm::applyStartupGeometry(const QSize &frameSize, WindowMode mode)
{
    if (frameSize.width() <= 0 || frameSize.height() <= 0) {
        return;
    }
    m_windowMode = mode;
    m_frameSize = frameSize;
    m_widthHeightRatio = 1.0f * frameSize.width() / frameSize.height();
    ui->keepRatioWidget->setWidthHeightRatio(m_widthHeightRatio);

    const bool vertical = m_widthHeightRatio < 1.0f;
    const QRect savedRect = Config::getInstance().getRect(m_serial);
    const bool frameVertical = frameSize.height() > frameSize.width();
    const bool savedRectVertical = savedRect.height() > savedRect.width();
    if (mode == WindowMode::Normal && savedRect.isValid() && frameVertical == savedRectVertical) {
        // 普通模式恢复上次保存的窗口矩形（mark: resize is for fix setGeometry magneticwidget bug）
        if (m_skin) {
            updateStyleSheet(vertical);
        }
        resize(savedRect.size());
        setGeometry(savedRect);
        return;
    }
    applyDisplaySize(vertical, mode == WindowMode::ShortSide1080);
}

void VideoForm::setWindowMode(WindowMode mode)
{
    if (m_windowMode == mode) {
        return;
    }
    m_windowMode = mode;
    if (m_frameSize.width() <= 0 || m_frameSize.height() <= 0) {
        return;
    }
    m_widthHeightRatio = 1.0f * m_frameSize.width() / m_frameSize.height();
    ui->keepRatioWidget->setWidthHeightRatio(m_widthHeightRatio);
    applyDisplaySize(m_widthHeightRatio < 1.0f, true);
    saveWindowRect();
}

WindowMode VideoForm::windowMode() const
{
    return m_windowMode;
}

void VideoForm::saveWindowRect()
{
    if (m_serial.isEmpty()) {
        return;
    }
    Config::getInstance().setRect(m_serial, geometry());
}

void VideoForm::switchFullScreen()
{
    if (isFullScreen()) {
        // 横屏全屏铺满全屏，恢复时，恢复保持宽高比
        if (m_widthHeightRatio > 1.0f) {
            ui->keepRatioWidget->setWidthHeightRatio(m_widthHeightRatio);
        }

        showNormal();
        // back to normal size.
        resize(m_normalSize);
        // fullscreen window will move (0,0). qt bug?
        move(m_fullScreenBeforePos);

#ifdef Q_OS_OSX
        //setWindowFlags(windowFlags() | Qt::FramelessWindowHint);
        //show();
#endif
        if (m_skin) {
            updateStyleSheet(m_frameSize.height() > m_frameSize.width());
        }
        showToolForm(true);
        //#ifdef Q_OS_WIN32
        //        ::SetThreadExecutionState(ES_CONTINUOUS);
        //#endif
    } else {
        // 横屏全屏铺满全屏，不保持宽高比
        if (m_widthHeightRatio > 1.0f) {
            ui->keepRatioWidget->setWidthHeightRatio(-1.0f);
        }

        // record current size before fullscreen, it will be used to rollback size after exit fullscreen.
        m_normalSize = size();

        m_fullScreenBeforePos = pos();
        // 这种临时增加标题栏再全屏的方案会导致收不到mousemove事件，导致setmousetrack失效
        // mac fullscreen must show title bar
#ifdef Q_OS_OSX
        //setWindowFlags(windowFlags() & ~Qt::FramelessWindowHint);
#endif
        showToolForm(false);
        if (m_skin) {
            layout()->setContentsMargins(0, 0, 0, 0);
        }
        showFullScreen();

        // 全屏状态禁止电脑休眠、息屏
        //#ifdef Q_OS_WIN32
        //        ::SetThreadExecutionState(ES_CONTINUOUS | ES_SYSTEM_REQUIRED | ES_DISPLAY_REQUIRED);
        //#endif
    }
}

void VideoForm::switchMaximumWindow()
{
    if (isFullScreen()) {
        // 横屏全屏铺满全屏，恢复时，恢复保持宽高比
        if (m_widthHeightRatio > 1.0f) {
            ui->keepRatioWidget->setWidthHeightRatio(m_widthHeightRatio);
        }
        showNormal();
        // back to normal size.
        resize(m_normalSize);
        // fullscreen window will move (0,0). qt bug?
        move(m_fullScreenBeforePos);

        if (m_skin) {
            updateStyleSheet(m_frameSize.height() > m_frameSize.width());
        }
        showToolForm(true);
#ifdef Q_OS_WIN32
        ClipCursor(nullptr); // 解除锁定
#endif
    } else {
        if (m_widthHeightRatio > 1.0f) {
            ui->keepRatioWidget->setWidthHeightRatio(m_widthHeightRatio);
        }
        QScreen *screen = QGuiApplication::primaryScreen();
        double deviceRatio = (float)screen->size().width() / (float)screen->size().height();

        // record current size before fullscreen, it will be used to rollback size after exit fullscreen.
        m_normalSize = size();

        m_fullScreenBeforePos = pos();

        // 这种临时增加标题栏再全屏的方案会导致收不到mousemove事件，导致setmousetrack失效
        // mac fullscreen must show title bar
#ifdef Q_OS_OSX
        //setWindowFlags(windowFlags() & ~Qt::FramelessWindowHint);
#endif
        showToolForm(false);
        if (m_skin) {
            layout()->setContentsMargins(0, 0, 0, 0);
        }
        showFullScreen();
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
            ui->keepRatioWidget->resize(screen->size().height() * m_widthHeightRatio, screen->size().height());
        } else {
            ui->keepRatioWidget->resize(screen->size().width(), screen->size().width() * m_widthHeightRatio);
        }
        // 全屏状态禁止电脑休眠、息屏
    }
}

bool VideoForm::isHost()
{
    if (!m_toolForm) {
        return false;
    }
    return m_toolForm->isHost();
}

void VideoForm::updateFPS(quint32 fps)
{
    //qDebug() << "FPS:" << fps;
    m_fps = fps;
    CliDeviceRuntime::instance().setFps(m_serial, fps);
    if (!m_fpsLabel) {
        return;
    }
    m_fpsLabel->setText(QString("FPS:%1").arg(fps));
}

quint32 VideoForm::fps() const
{
    return m_fps;
}

void VideoForm::grabCursor(bool grab)
{
    QRect rc = getGrabCursorRect();
    MouseTap::getInstance()->enableMouseEventTap(rc, grab);
}

void VideoForm::onFrame(const qsc::VideoFrame &frame)
{
    updateRender(frame);
}

void VideoForm::staysOnTop(bool top)
{
    bool needShow = false;
    if (isVisible()) {
        needShow = true;
    }
    setWindowFlag(Qt::WindowStaysOnTopHint, top);
    if (m_toolForm) {
        m_toolForm->setWindowFlag(Qt::WindowStaysOnTopHint, top);
    }
    if (needShow) {
        show();
    }
}

void VideoForm::mousePressEvent(QMouseEvent *event)
{
    auto device = qsc::IDeviceManage::getInstance().getDevice(m_serial);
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

    if (m_videoWidget->geometry().contains(event->pos())) {
        if (!device) {
            return;
        }
        event->setLocalPos(m_videoWidget->mapFrom(this, event->localPos().toPoint()));
        emit device->mouseEvent(event, m_videoWidget->frameSize(), m_videoWidget->size());

        // debug keymap pos
        if (event->button() == Qt::LeftButton) {
            qreal x = event->localPos().x() / m_videoWidget->size().width();
            qreal y = event->localPos().y() / m_videoWidget->size().height();
            QString posTip = QString(R"("pos": {"x": %1, "y": %2})").arg(x).arg(y);
            qInfo() << posTip.toStdString().c_str();
        }
    } else {
        if (event->button() == Qt::LeftButton) {
            m_dragPosition = event->globalPos() - frameGeometry().topLeft();
            event->accept();
        }
    }
}

void VideoForm::mouseReleaseEvent(QMouseEvent *event)
{
    auto device = qsc::IDeviceManage::getInstance().getDevice(m_serial);
    if (m_dragPosition.isNull()) {
        if (!device) {
            return;
        }
        event->setLocalPos(m_videoWidget->mapFrom(this, event->localPos().toPoint()));
        // local check
        QPointF local = event->localPos();
        if (local.x() < 0) {
            local.setX(0);
        }
        if (local.x() > m_videoWidget->width()) {
            local.setX(m_videoWidget->width());
        }
        if (local.y() < 0) {
            local.setY(0);
        }
        if (local.y() > m_videoWidget->height()) {
            local.setY(m_videoWidget->height());
        }
        event->setLocalPos(local);
        emit device->mouseEvent(event, m_videoWidget->frameSize(), m_videoWidget->size());
    } else {
        m_dragPosition = QPoint(0, 0);
    }
}

void VideoForm::mouseMoveEvent(QMouseEvent *event)
{
    auto device = qsc::IDeviceManage::getInstance().getDevice(m_serial);
    if (m_videoWidget->geometry().contains(event->pos())) {
        if (!device) {
            return;
        }
        event->setLocalPos(m_videoWidget->mapFrom(this, event->localPos().toPoint()));
        emit device->mouseEvent(event, m_videoWidget->frameSize(), m_videoWidget->size());
    } else if (!m_dragPosition.isNull() && !isFullScreen()) {
        if (event->buttons() & Qt::LeftButton) {
            move(event->globalPos() - m_dragPosition);
            event->accept();
        }
    }
}

void VideoForm::mouseDoubleClickEvent(QMouseEvent *event)
{
    auto device = qsc::IDeviceManage::getInstance().getDevice(m_serial);
    if (event->button() == Qt::LeftButton && !m_videoWidget->geometry().contains(event->pos())) {
        if (!isMaximized() && !isFullScreen()) {
            removeBlackRect();
        }
    }

    if (event->button() == Qt::RightButton && device && !device->isCurrentCustomKeymap()) {
        emit device->postBackOrScreenOn(event->type() == QEvent::MouseButtonPress);
    }

    if (m_videoWidget->geometry().contains(event->pos())) {
        if (!device) {
            return;
        }
        event->setLocalPos(m_videoWidget->mapFrom(this, event->localPos().toPoint()));
        emit device->mouseEvent(event, m_videoWidget->frameSize(), m_videoWidget->size());
    }
}

void VideoForm::wheelEvent(QWheelEvent *event)
{
    auto device = qsc::IDeviceManage::getInstance().getDevice(m_serial);
#if QT_VERSION >= QT_VERSION_CHECK(5, 15, 0)
    if (m_videoWidget->geometry().contains(event->position().toPoint())) {
        if (!device) {
            return;
        }
        QPointF pos = m_videoWidget->mapFrom(this, event->position().toPoint());
        QWheelEvent wheelEvent(
            pos, event->globalPosition(), event->pixelDelta(), event->angleDelta(), event->buttons(), event->modifiers(), event->phase(), event->inverted());
#else
    if (m_videoWidget->geometry().contains(event->pos())) {
        if (!device) {
            return;
        }
        QPointF pos = m_videoWidget->mapFrom(this, event->pos());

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
        emit device->wheelEvent(&wheelEvent, m_videoWidget->frameSize(), m_videoWidget->size());
    }
}

void VideoForm::keyPressEvent(QKeyEvent *event)
{
    auto device = qsc::IDeviceManage::getInstance().getDevice(m_serial);
    if (!device) {
        return;
    }
    if (Qt::Key_F11 == event->key() && !event->isAutoRepeat()) {
        switchMaximumWindow();
    }
    emit device->keyEvent(event, m_videoWidget->frameSize(), m_videoWidget->size());
}

void VideoForm::keyReleaseEvent(QKeyEvent *event)
{
    auto device = qsc::IDeviceManage::getInstance().getDevice(m_serial);
    if (!device) {
        return;
    }
    emit device->keyEvent(event, m_videoWidget->frameSize(), m_videoWidget->size());
}

void VideoForm::paintEvent(QPaintEvent *paint)
{
    Q_UNUSED(paint)
    QStyleOption opt;
    opt.init(this);
    QPainter p(this);
    style()->drawPrimitive(QStyle::PE_Widget, &opt, &p, this);
}

void VideoForm::showEvent(QShowEvent *event)
{
    Q_UNUSED(event)
    QSize goodSize = ui->keepRatioWidget->goodSize();
    setMinimumHeight(goodSize.height());
    setMaximumHeight(goodSize.height());
    if (!isFullScreen()) {
        QTimer::singleShot(500, this, [this]() { showToolForm(); });
    }
}

void VideoForm::resizeEvent(QResizeEvent *event)
{
    Q_UNUSED(event)
    updateKeyMapEditorGeometry();
    QSize goodSize = ui->keepRatioWidget->goodSize();
    if (goodSize.isEmpty()) {
        return;
    }
    QSize curSize = size();
    // 限制VideoForm尺寸不能小于keepRatioWidget good size
    if (m_widthHeightRatio > 1.0f) {
        //        qDebug() << "goodSize:" << goodSize << "curSize:" << curSize;
        if (curSize.height() <= goodSize.height()) {
            //            qDebug() << "zoom";
            setMinimumHeight(goodSize.height());
        } else {
            //            qDebug() << "reduce";
            setMinimumHeight(0);
            setMaximumHeight(goodSize.height());
        }
    } else {
        // ver
        if (curSize.width() <= goodSize.width()) {
            setMinimumWidth(goodSize.width());
        } else {
            setMinimumWidth(0);
        }
    }
}

void VideoForm::moveEvent(QMoveEvent *event)
{
    QWidget::moveEvent(event);
    updateKeyMapEditorGeometry();
}

void VideoForm::changeEvent(QEvent *event)
{
    QWidget::changeEvent(event);
    if (event->type() == QEvent::WindowStateChange) {
        updateKeyMapEditorGeometry();
    }
}

void VideoForm::closeEvent(QCloseEvent *event)
{
    Q_UNUSED(event)
    invalidateMask();
    auto device = qsc::IDeviceManage::getInstance().getDevice(m_serial);
    if (!device) {
        return;
    }
    saveWindowRect();
    device->disconnectDevice();
#ifdef Q_OS_WIN32
    ::SetThreadExecutionState(ES_CONTINUOUS);
#endif
}

void VideoForm::dragEnterEvent(QDragEnterEvent *event)
{
    event->acceptProposedAction();
}

void VideoForm::dragMoveEvent(QDragMoveEvent *event)
{
    Q_UNUSED(event)
}

void VideoForm::dragLeaveEvent(QDragLeaveEvent *event)
{
    Q_UNUSED(event)
}

void VideoForm::dropEvent(QDropEvent *event)
{
    auto device = qsc::IDeviceManage::getInstance().getDevice(m_serial);
    if (!device) {
        return;
    }
    const QMimeData *qm = event->mimeData();
    QList<QUrl> urls = qm->urls();

    for (const QUrl &url : urls) {
        QString file = url.toLocalFile();
        QFileInfo fileInfo(file);

        if (!fileInfo.exists()) {
            QMessageBox::warning(this, "QtScrcpy", tr("file does not exist"), QMessageBox::Ok);
            continue;
        }

        if (fileInfo.isFile() && fileInfo.suffix() == "apk") {
            emit device->installApkRequest(file);
            continue;
        }
        emit device->pushFileRequest(file, Config::getInstance().getPushFilePath() + fileInfo.fileName());
    }
}