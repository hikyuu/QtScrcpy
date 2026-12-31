#ifndef SIMPLEMODEWIDGET_H
#define SIMPLEMODEWIDGET_H

#include <QGroupBox>
#include <QStringList>

namespace Ui
{
class SimpleModeWidget;
}

// 精简模式面板：一键 Wi-Fi / USB 连接、自动刷新开关与已连接设备列表。
// 不直接操作 adb / Dialog：按钮与列表交互通过信号通知外层。
class SimpleModeWidget : public QGroupBox
{
    Q_OBJECT

public:
    explicit SimpleModeWidget(QWidget *parent = nullptr);
    ~SimpleModeWidget();

    bool isAutoUpdateChecked() const;
    void setAutoUpdateChecked(bool checked);
    void setPhoneList(const QStringList &displayTexts);
    int phoneCount() const;

signals:
    void wifiConnectRequested();
    void usbConnectRequested();
    void autoUpdateToggled(bool checked);
    void phoneActivated(int row);

private:
    Ui::SimpleModeWidget *ui;
};

#endif // SIMPLEMODEWIDGET_H
