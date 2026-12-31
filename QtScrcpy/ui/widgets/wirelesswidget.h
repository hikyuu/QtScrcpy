#ifndef WIRELESSWIDGET_H
#define WIRELESSWIDGET_H

#include <QGroupBox>
#include <QString>

namespace Ui
{
class WirelessWidget;
}

// 无线连接面板：设备 IP / 端口输入与无线连接、断开按钮。
class WirelessWidget : public QGroupBox
{
    Q_OBJECT

public:
    explicit WirelessWidget(QWidget *parent = nullptr);
    ~WirelessWidget();

    QString ip() const;
    void setIp(const QString &ip);
    QString port() const;
    void setPort(const QString &port);
    // 有效端口：输入框文本优先，否则取占位文本（对应原 buildWirelessAddress 逻辑）
    QString effectivePort() const;

signals:
    void connectRequested();
    void disconnectRequested();

private:
    Ui::WirelessWidget *ui;
};

#endif // WIRELESSWIDGET_H
