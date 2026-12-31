#include "keymapeditor.h"

#include <QCoreApplication>
#include <QEvent>
#include <QGuiApplication>
#include <QHideEvent>
#include <QKeyEvent>
#include <QMessageBox>
#include <QMouseEvent>
#include <QScreen>
#include <QShowEvent>

#include "keymapeditorcanvas.h"
#include "keymapeditorhandles.h"
#include "keymapeditorpanel.h"
#include "keymapeditorsession.h"
#include "keymappanelgeometry.h"

KeyMapEditorOverlay::KeyMapEditorOverlay(QWidget *parent, const QString &filePath, const QString &scriptText)
    : QWidget(parent)
{
    setObjectName(QStringLiteral("KeyMapEditorOverlay"));
    setFocusPolicy(Qt::StrongFocus);
    setMouseTracking(true);

    m_session = new KeyMapEditorSession(filePath, scriptText, this);
    m_canvas = new KeyMapEditorCanvas(m_session, this);
    m_canvas->setGeometry(rect());
    m_panel = new KeyMapEditorPanel(m_session, this);

    connect(m_panel, &KeyMapEditorPanel::saveRequested, this, &KeyMapEditorOverlay::onSave);
    connect(m_panel, &KeyMapEditorPanel::closeRequested, this, &KeyMapEditorOverlay::onClose);
    connect(m_panel, &KeyMapEditorPanel::collapsedChanged, this, &KeyMapEditorOverlay::layoutPanel);
    connect(m_canvas, &KeyMapEditorCanvas::closeRequested, this, &KeyMapEditorOverlay::onClose);

    layoutPanel();
}

KeyMapEditorOverlay::~KeyMapEditorOverlay()
{
}

void KeyMapEditorOverlay::setVideoRect(const QRect &rect)
{
    m_videoRect = rect;
    if (m_canvas) {
        m_canvas->setVideoRect(rect);
    }
    layoutPanel();
    update();
}

bool KeyMapEditorOverlay::isDirty() const
{
    return m_session && m_session->isDirty();
}

QString KeyMapEditorOverlay::filePath() const
{
    return m_session ? m_session->filePath() : QString();
}

QString KeyMapEditorOverlay::scriptText() const
{
    return m_session ? m_session->scriptText() : QString();
}

void KeyMapEditorOverlay::requestClose()
{
    onClose();
}

void KeyMapEditorOverlay::applyPanelMode(bool outside)
{
    if (!m_panel) {
        return;
    }
    if (m_panel->isWindow() == outside) {
        return;
    }
    m_panel->hide();
    m_panel->setParent(this, outside ? (Qt::Tool | Qt::FramelessWindowHint) : Qt::Widget);
    if (outside) {
        m_panel->setObjectName(QStringLiteral("KeyMapEditorPanel"));
    }
}

void KeyMapEditorOverlay::layoutPanel()
{
    if (!m_panel) {
        return;
    }
    QWidget *top = window();
    if (!top) {
        top = this;
    }
    const QPoint overlayOrigin = mapToGlobal(QPoint(0, 0));
    const QRect frameGlobal = top->frameGeometry();
    QRect videoGlobal = QRect(overlayOrigin + m_videoRect.topLeft(), m_videoRect.size());
    if (!m_videoRect.isValid() || m_videoRect.isEmpty()) {
        videoGlobal = top->geometry();
    }

    QScreen *screen = QGuiApplication::screenAt(frameGlobal.center());
    if (!screen) {
        screen = top->screen();
    }
    if (!screen) {
        screen = QGuiApplication::primaryScreen();
    }
    const QRect screenAvailable = screen ? screen->availableGeometry() : frameGlobal;

    KeyMapPanelGeometryInput input;
    input.frameGlobal = frameGlobal;
    input.videoGlobal = videoGlobal;
    input.screenAvailable = screenAvailable;
    input.gap = 8;
    input.margin = 8;
    input.allowOutside = !(top->isFullScreen() || top->isMaximized());
    input.panelSize = m_panel->preferredSize(frameGlobal.width());
    const QVector<KeyMapEditorHandle> handles = KeyMapEditorHandles::collectAll(m_session->doc());
    for (int i = 0; i < handles.size(); ++i) {
        input.handlePositions.append(handles.at(i).pos);
    }

    const KeyMapPanelGeometryResult result = computeKeyMapPanelGeometry(input);
    applyPanelMode(result.outside);
    if (result.outside) {
        m_panel->setGeometry(result.globalGeometry);
    } else {
        m_panel->setGeometry(result.globalGeometry.translated(-overlayOrigin));
    }
    if (isVisible()) {
        if (!m_panel->isVisible()) {
            m_panel->show();
        }
        if (!result.outside) {
            m_panel->raise();
        }
    } else {
        m_panel->hide();
    }
}

void KeyMapEditorOverlay::onSave()
{
    QString error;
    if (!m_session->save(&error)) {
        QMessageBox::warning(this, QStringLiteral("保存失败"), error);
        return;
    }
    emit scriptSaved(m_session->filePath(), m_session->scriptText());
}

void KeyMapEditorOverlay::onClose()
{
    if (isDirty()) {
        const QMessageBox::StandardButton button = QMessageBox::question(
            this, QStringLiteral("关闭编辑器"), QStringLiteral("有未保存的修改，确定放弃吗？"),
            QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
        if (button != QMessageBox::Yes) {
            return;
        }
    }
    emit closed();
}

void KeyMapEditorOverlay::mousePressEvent(QMouseEvent *event)
{
    if (m_canvas) {
        QCoreApplication::sendEvent(m_canvas, event);
    }
}

void KeyMapEditorOverlay::mouseMoveEvent(QMouseEvent *event)
{
    if (m_canvas) {
        QCoreApplication::sendEvent(m_canvas, event);
    }
}

void KeyMapEditorOverlay::mouseReleaseEvent(QMouseEvent *event)
{
    if (m_canvas) {
        QCoreApplication::sendEvent(m_canvas, event);
    }
}

void KeyMapEditorOverlay::keyPressEvent(QKeyEvent *event)
{
    if (m_canvas) {
        QCoreApplication::sendEvent(m_canvas, event);
        return;
    }
    QWidget::keyPressEvent(event);
}

void KeyMapEditorOverlay::leaveEvent(QEvent *event)
{
    QWidget::leaveEvent(event);
    if (m_canvas) {
        QCoreApplication::sendEvent(m_canvas, event);
    }
}

void KeyMapEditorOverlay::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
    if (m_canvas) {
        m_canvas->setGeometry(rect());
    }
    layoutPanel();
}

void KeyMapEditorOverlay::showEvent(QShowEvent *event)
{
    QWidget::showEvent(event);
    if (m_canvas) {
        m_canvas->setGeometry(rect());
    }
    layoutPanel();
}

void KeyMapEditorOverlay::hideEvent(QHideEvent *event)
{
    QWidget::hideEvent(event);
    if (m_panel) {
        m_panel->hide();
    }
}
