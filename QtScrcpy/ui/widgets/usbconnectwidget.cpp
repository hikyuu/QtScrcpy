#include "usbconnectwidget.h"
#include "ui_usbconnectwidget.h"

#include <QSignalBlocker>

UsbConnectWidget::UsbConnectWidget(QWidget *parent)
    : QGroupBox(parent), ui(new Ui::UsbConnectWidget)
{
    ui->setupUi(this);

    connect(ui->updateNameBtn, &QPushButton::clicked, this, [this]() { emit updateNameRequested(); });
    connect(ui->startServerBtn, &QPushButton::clicked, this, [this]() { emit startServerRequested(); });
    connect(ui->stopServerBtn, &QPushButton::clicked, this, [this]() { emit stopServerRequested(); });
    connect(ui->stopAllServerBtn, &QPushButton::clicked, this, [this]() { emit stopAllServerRequested(); });
    connect(ui->updateDevice, &QPushButton::clicked, this, [this]() { emit updateDeviceRequested(); });
    connect(ui->getIPBtn, &QPushButton::clicked, this, [this]() { emit getIpRequested(); });
    connect(ui->startAdbdBtn, &QPushButton::clicked, this, [this]() { emit startAdbdRequested(); });
    connect(ui->installSndcpyBtn, &QPushButton::clicked, this, [this]() { emit installSndcpyRequested(); });
    connect(ui->startAudioBtn, &QPushButton::clicked, this, [this]() { emit startAudioRequested(); });
    connect(ui->stopAudioBtn, &QPushButton::clicked, this, [this]() { emit stopAudioRequested(); });
    connect(ui->serialBox, &QComboBox::currentTextChanged, this, [this](const QString &serial) {
        emit serialChanged(serial);
    });
    connect(ui->serialBox, static_cast<void (QComboBox::*)(int)>(&QComboBox::activated), this,
            [this](int index) {
                if (index >= 0) {
                    emit serialActivated(ui->serialBox->itemText(index));
                }
            });
}

UsbConnectWidget::~UsbConnectWidget()
{
    delete ui;
}

QString UsbConnectWidget::userNameText() const
{
    return ui->userNameEdt->text();
}

void UsbConnectWidget::setUserNameText(const QString &name)
{
    ui->userNameEdt->setText(name);
}

QString UsbConnectWidget::currentSerial() const
{
    return ui->serialBox->currentText();
}

QString UsbConnectWidget::currentSerialTrimmed() const
{
    return ui->serialBox->currentText().trimmed();
}

int UsbConnectWidget::serialCount() const
{
    return ui->serialBox->count();
}

int UsbConnectWidget::serialIndex(const QString &serial) const
{
    return ui->serialBox->findText(serial);
}

QString UsbConnectWidget::serialAt(int index) const
{
    return ui->serialBox->itemText(index);
}

void UsbConnectWidget::setCurrentIndex(int index)
{
    ui->serialBox->setCurrentIndex(index);
}

void UsbConnectWidget::setSerialList(const QStringList &serials, int currentIndex)
{
    QSignalBlocker blocker(ui->serialBox);
    ui->serialBox->clear();
    ui->serialBox->addItems(serials);
    if (currentIndex >= 0 && currentIndex < serials.size()) {
        ui->serialBox->setCurrentIndex(currentIndex);
    }
}
