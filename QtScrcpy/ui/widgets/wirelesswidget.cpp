#include "wirelesswidget.h"
#include "ui_wirelesswidget.h"

#include <QLineEdit>

WirelessWidget::WirelessWidget(QWidget *parent)
    : QGroupBox(parent), ui(new Ui::WirelessWidget)
{
    ui->setupUi(this);
    connect(ui->wirelessConnectBtn, &QPushButton::clicked, this, [this]() { emit connectRequested(); });
    connect(ui->wirelessDisConnectBtn, &QPushButton::clicked, this, [this]() { emit disconnectRequested(); });
    // IP / 端口输入框回车直接发起无线连接
    connect(ui->deviceIpEdt, &QLineEdit::returnPressed, this, [this]() { emit connectRequested(); });
    connect(ui->devicePortEdt, &QLineEdit::returnPressed, this, [this]() { emit connectRequested(); });
}

WirelessWidget::~WirelessWidget()
{
    delete ui;
}

QString WirelessWidget::ip() const
{
    return ui->deviceIpEdt->text();
}

void WirelessWidget::setIp(const QString &ip)
{
    ui->deviceIpEdt->setText(ip);
}

QString WirelessWidget::port() const
{
    return ui->devicePortEdt->text();
}

void WirelessWidget::setPort(const QString &port)
{
    ui->devicePortEdt->setText(port);
}

QString WirelessWidget::effectivePort() const
{
    if (!ui->devicePortEdt->text().isEmpty()) {
        return ui->devicePortEdt->text().trimmed();
    }
    if (!ui->devicePortEdt->placeholderText().isEmpty()) {
        return ui->devicePortEdt->placeholderText().trimmed();
    }
    return QString();
}
