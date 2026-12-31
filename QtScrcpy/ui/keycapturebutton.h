#ifndef KEYCAPTUREBUTTON_H
#define KEYCAPTUREBUTTON_H

#include <QPushButton>
#include <QString>

class QFocusEvent;
class QKeyEvent;
class QMouseEvent;

// 按键捕获按钮：点击进入捕获态，接收下一次键盘/鼠标按键并发出枚举名（如 Key_A / LeftButton）
class KeyCaptureButton : public QPushButton
{
    Q_OBJECT
public:
    explicit KeyCaptureButton(const QString &text, QWidget *parent = nullptr);

    void setKeyName(const QString &name);
    static QString displayName(const QString &keyName);

signals:
    void keyCaptured(const QString &keyName);

protected:
    void keyPressEvent(QKeyEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void focusOutEvent(QFocusEvent *event) override;

private:
    void startCapture();
    void stopCapture();

    QString m_keyName;
    bool m_capturing = false;
};

#endif // KEYCAPTUREBUTTON_H
