#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QStyle>
#include <QStyleOption>
#include <QThread>
#include <QTimer>

#include "deviceinputforwarder.h"
#include "keymapoverlaycontroller.h"
#include "qyuvopenglwidget.h"
#include "toolform.h"
#include "ui_videoform.h"
#include "videoactioncontroller.h"
#include "videoform.h"
#include "videowindowcontroller.h"
#include "../cli/deviceruntime.h"

VideoForm::VideoForm(bool framelessWindow, bool skin, QWidget *parent) : QWidget(parent), ui(new Ui::videoForm), m_skin(skin)
{
    ui->setupUi(this);
    m_windowController.reset(new VideoWindowController(this, ui->keepRatioWidget, m_skin));
    m_overlayController.reset(new KeyMapOverlayController(this, [this]() -> QRect {
        if (!m_videoWidget) {
            return QRect();
        }
        return QRect(m_videoWidget->mapTo(this, QPoint(0, 0)), m_videoWidget->size());
    }));
    DeviceInputForwarder::Callbacks inputCallbacks;
    inputCallbacks.serial = [this]() { return m_serial; };
    inputCallbacks.videoWidget = [this]() { return m_videoWidget.data(); };
    inputCallbacks.editingKeyMap = [this]() { return m_overlayController && m_overlayController->isEditingKeyMap(); };
    inputCallbacks.switchMaximumWindow = [this]() { m_windowController->switchMaximumWindow(); };
    inputCallbacks.removeBlackRect = [this]() { m_windowController->removeBlackRect(); };
    m_inputForwarder.reset(new DeviceInputForwarder(this, ui->keepRatioWidget, inputCallbacks));
    VideoActionController::WindowActions actions;
    actions.switchFullScreen = [this]() { m_windowController->switchFullScreen(); };
    actions.switchMaximumWindow = [this]() { m_windowController->switchMaximumWindow(); };
    actions.resizeSquare = [this]() { m_windowController->resizeSquare(); };
    actions.removeBlackRect = [this]() { m_windowController->removeBlackRect(); };
    m_actionController.reset(new VideoActionController(this, actions));

    connect(m_windowController.get(), &VideoWindowController::toolFormVisibilityRequested, this, &VideoForm::showToolForm);
    connect(m_overlayController.get(), &KeyMapOverlayController::editKeyMapRequested, this, &VideoForm::editKeyMapRequested);
    connect(m_overlayController.get(), &KeyMapOverlayController::keyMapScriptSaved, this, &VideoForm::keyMapScriptSaved);

    initUI();
    m_actionController->installShortcut();
    updateShowSize(size());
    bool vertical = size().height() > size().width();
    if (m_skin) {
        m_windowController->updateStyleSheet(vertical);
    }
    if (framelessWindow) {
        setWindowFlags(windowFlags() | Qt::FramelessWindowHint);
    }
#if defined(Q_OS_WIN32)
    QThread *guiThread = QThread::currentThread();
    guiThread->setPriority(QThread::TimeCriticalPriority);
    setAttribute(Qt::WA_NativeWindow); // 确保窗口句柄有效
    m_inputForwarder->enableRawInput(); // 初始化复用缓冲并注册原始鼠标输入
#endif
}

VideoForm::~VideoForm()
{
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
    m_windowController->applyInitialRatio();

    m_fpsLabel = new QLabel(m_videoWidget);
    m_fpsLabel->setObjectName(QStringLiteral("fpsLabel"));
    QFont ft;
    ft.setPointSize(10);
    ft.setWeight(QFont::DemiBold);
    ft.setFamily("Consolas");
    m_fpsLabel->setFont(ft);
    m_fpsLabel->move(12, 12);
    m_fpsLabel->setMinimumWidth(0);

    setMouseTracking(true);
    m_videoWidget->setMouseTracking(true);
    ui->keepRatioWidget->setMouseTracking(true);
}

bool VideoForm::nativeEvent(const QByteArray &eventType, void *message, long *result)
{
    if (!m_inputForwarder) {
        return QWidget::nativeEvent(eventType, message, result);
    }
    const int ret = m_inputForwarder->nativeEvent(eventType, message, result);
    if (ret >= 0) {
        return ret != 0;
    }
    return QWidget::nativeEvent(eventType, message, result);
}

QRect VideoForm::getGrabCursorRect()
{
    return m_inputForwarder ? m_inputForwarder->getGrabCursorRect() : QRect();
}

const QSize &VideoForm::frameSize()
{
    return m_windowController->frameSize();
}

void VideoForm::resizeSquare()
{
    m_windowController->resizeSquare();
}

void VideoForm::removeBlackRect()
{
    m_windowController->removeBlackRect();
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
    m_windowController->setSerial(serial);
    m_actionController->setSerial(serial);
    m_overlayController->setSerial(serial);
}

void VideoForm::toggleMask()
{
    m_overlayController->toggleMask();
}

void VideoForm::toggleKeyMapEditor()
{
    m_overlayController->toggleKeyMapEditor();
}

void VideoForm::openKeyMapEditor(const QString &filePath, const QString &scriptText)
{
    m_overlayController->openKeyMapEditor(filePath, scriptText);
}

void VideoForm::showToolForm(bool show)
{
    if (!m_toolForm) {
        m_toolForm = new ToolForm(this, ToolForm::AP_OUTSIDE_RIGHT);
        m_toolForm->setSerial(m_serial);
        connect(m_toolForm.data(), &ToolForm::fullScreenRequested, this, &VideoForm::switchFullScreen);
        connect(m_toolForm.data(), &ToolForm::maxWindowRequested, this, &VideoForm::switchMaximumWindow);
        connect(m_toolForm.data(), &ToolForm::maskToggleRequested, this, &VideoForm::toggleMask);
        connect(m_toolForm.data(), &ToolForm::editKeyMapRequested, this, &VideoForm::toggleKeyMapEditor);
    }
    m_toolForm->move(pos().x() + geometry().width(), pos().y() + 30);
    m_toolForm->setVisible(show);
}

void VideoForm::updateShowSize(const QSize &newSize)
{
    m_windowController->updateShowSize(newSize);
}

void VideoForm::applyStartupGeometry(const QSize &frameSize, WindowMode mode)
{
    m_windowController->applyStartupGeometry(frameSize, mode);
}

void VideoForm::setWindowMode(WindowMode mode)
{
    m_windowController->setWindowMode(mode);
}

WindowMode VideoForm::windowMode() const
{
    return m_windowController->windowMode();
}

void VideoForm::switchFullScreen()
{
    m_windowController->switchFullScreen();
}

void VideoForm::switchMaximumWindow()
{
    m_windowController->switchMaximumWindow();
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
    if (m_inputForwarder) {
        m_inputForwarder->grabCursor(grab);
    }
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
    if (m_inputForwarder) {
        m_inputForwarder->mousePressEvent(event);
    }
}

void VideoForm::mouseReleaseEvent(QMouseEvent *event)
{
    if (m_inputForwarder) {
        m_inputForwarder->mouseReleaseEvent(event);
    }
}

void VideoForm::mouseMoveEvent(QMouseEvent *event)
{
    if (m_inputForwarder) {
        m_inputForwarder->mouseMoveEvent(event);
    }
}

void VideoForm::mouseDoubleClickEvent(QMouseEvent *event)
{
    if (m_inputForwarder) {
        m_inputForwarder->mouseDoubleClickEvent(event);
    }
}

void VideoForm::wheelEvent(QWheelEvent *event)
{
    if (m_inputForwarder) {
        m_inputForwarder->wheelEvent(event);
    }
}

void VideoForm::keyPressEvent(QKeyEvent *event)
{
    if (m_inputForwarder) {
        m_inputForwarder->keyPressEvent(event);
    }
}

void VideoForm::keyReleaseEvent(QKeyEvent *event)
{
    if (m_inputForwarder) {
        m_inputForwarder->keyReleaseEvent(event);
    }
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
    m_overlayController->updateKeyMapEditorGeometry();
    QSize goodSize = ui->keepRatioWidget->goodSize();
    if (goodSize.isEmpty()) {
        return;
    }
    QSize curSize = size();
    // 限制VideoForm尺寸不能小于keepRatioWidget good size
    const float widthHeightRatio = m_windowController->widthHeightRatio();
    if (widthHeightRatio > 1.0f) {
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
    m_overlayController->updateKeyMapEditorGeometry();
}

void VideoForm::changeEvent(QEvent *event)
{
    QWidget::changeEvent(event);
    if (event->type() == QEvent::WindowStateChange) {
        m_overlayController->updateKeyMapEditorGeometry();
    }
}

void VideoForm::closeEvent(QCloseEvent *event)
{
    Q_UNUSED(event)
    m_overlayController->invalidateMask();
    auto device = qsc::IDeviceManage::getInstance().getDevice(m_serial);
    if (!device) {
        return;
    }
    m_windowController->saveWindowRect();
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
    m_actionController->handleDrop(event);
}
