#include "keycapturebutton.h"

#include <QFocusEvent>
#include <QKeyEvent>
#include <QKeySequence>
#include <QMetaEnum>
#include <QMouseEvent>

#include "keymapdocument.h"
#include "keymaprenderer.h"

QString KeyCaptureButton::displayName(const QString &keyName)
{
    if (keyName.isEmpty()) {
        return QStringLiteral("未设置");
    }
    const QMetaEnum keyEnum = QMetaEnum::fromType<Qt::Key>();
    const int key = keyEnum.keyToValue(keyName.toLatin1().constData());
    if (key != -1) {
        return QKeySequence(key).toString();
    }
    const QMetaEnum mouseEnum = QMetaEnum::fromType<Qt::MouseButtons>();
    const int button = mouseEnum.keyToValue(keyName.toLatin1().constData());
    if (button != -1) {
        return KeyMapRenderer::mouseButtonText(button);
    }
    return keyName;
}

KeyCaptureButton::KeyCaptureButton(const QString &text, QWidget *parent)
    : QPushButton(text, parent)
{
    setFocusPolicy(Qt::StrongFocus);
    setToolTip(QStringLiteral("点击后按下要绑定的按键或鼠标键，Esc 取消"));
    connect(this, &QPushButton::clicked, this, [this]() { startCapture(); });
}

void KeyCaptureButton::setKeyName(const QString &name)
{
    m_keyName = name;
    setText(displayName(name));
}

void KeyCaptureButton::keyPressEvent(QKeyEvent *event)
{
    if (!m_capturing) {
        QPushButton::keyPressEvent(event);
        return;
    }
    if (event->key() == Qt::Key_Escape) {
        stopCapture();
        event->accept();
        return;
    }
    const QString name = KeyMapDocument::capturedKeyName(event->key());
    if (!name.isEmpty()) {
        m_keyName = name;
        stopCapture();
        emit keyCaptured(m_keyName);
    }
    event->accept();
}

void KeyCaptureButton::mousePressEvent(QMouseEvent *event)
{
    if (!m_capturing) {
        QPushButton::mousePressEvent(event);
        return;
    }
    const QString name = KeyMapDocument::capturedMouseName(static_cast<int>(event->button()));
    if (!name.isEmpty()) {
        m_keyName = name;
        stopCapture();
        emit keyCaptured(m_keyName);
    }
    event->accept();
}

void KeyCaptureButton::focusOutEvent(QFocusEvent *event)
{
    if (m_capturing) {
        stopCapture();
    }
    QPushButton::focusOutEvent(event);
}

void KeyCaptureButton::startCapture()
{
    m_capturing = true;
    setText(QStringLiteral("请按键… (Esc 取消)"));
    setFocus(Qt::MouseFocusReason);
}

void KeyCaptureButton::stopCapture()
{
    m_capturing = false;
    setText(displayName(m_keyName));
}
