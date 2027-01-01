#include "simplemodewidget.h"
#include "ui_simplemodewidget.h"

#include <QColor>
#include <QListWidgetItem>

SimpleModeWidget::SimpleModeWidget(QWidget *parent)
    : QGroupBox(parent), ui(new Ui::SimpleModeWidget)
{
    ui->setupUi(this);
    connect(ui->wifiConnectBtn, &QPushButton::clicked, this, [this]() { emit wifiConnectRequested(); });
    connect(ui->usbConnectBtn, &QPushButton::clicked, this, [this]() { emit usbConnectRequested(); });
    connect(ui->autoUpdatecheckBox, &QCheckBox::toggled, this, [this](bool checked) { emit autoUpdateToggled(checked); });
    connect(ui->connectedPhoneList, &QListWidget::itemDoubleClicked, this, [this](QListWidgetItem *item) {
        emit phoneActivated(ui->connectedPhoneList->row(item));
    });
}

SimpleModeWidget::~SimpleModeWidget()
{
    delete ui;
}

bool SimpleModeWidget::isAutoUpdateChecked() const
{
    return ui->autoUpdatecheckBox->isChecked();
}

void SimpleModeWidget::setAutoUpdateChecked(bool checked)
{
    ui->autoUpdatecheckBox->setChecked(checked);
}

void SimpleModeWidget::setPhoneList(const QStringList &displayTexts)
{
    ui->connectedPhoneList->clear();
    if (displayTexts.isEmpty()) {
        auto *placeholder = new QListWidgetItem(tr("No devices yet. Connect with a cable, or use Wi-Fi."),
                                                ui->connectedPhoneList);
        placeholder->setFlags(Qt::NoItemFlags);
        placeholder->setForeground(QColor("#5E6F75"));
        placeholder->setTextAlignment(Qt::AlignCenter);
        return;
    }
    ui->connectedPhoneList->addItems(displayTexts);
}

int SimpleModeWidget::phoneCount() const
{
    return ui->connectedPhoneList->count();
}
