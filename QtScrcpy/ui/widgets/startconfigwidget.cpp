#include "startconfigwidget.h"
#include "ui_startconfigwidget.h"

#include <QComboBox>
#include <QIntValidator>
#include <QLineEdit>

#include "../connectparams.h"

StartConfigWidget::StartConfigWidget(QWidget *parent)
    : QGroupBox(parent), ui(new Ui::StartConfigWidget)
{
    ui->setupUi(this);

    connect(ui->selectRecordPathBtn, &QPushButton::clicked, this, [this]() { emit selectRecordPathRequested(); });
    connect(ui->recordScreenCheck, &QCheckBox::clicked, this, [this](bool checked) { emit recordScreenClicked(checked); });
    connect(ui->refreshGameScriptBtn, &QPushButton::clicked, this, [this]() { emit scriptRefreshRequested(); });
    connect(ui->applyScriptBtn, &QPushButton::clicked, this, [this]() { emit scriptApplyRequested(); });
    // 录制路径变化：同步 tooltip 与“后台录制”是否可勾选（原 Dialog::on_recordPathEdt_textChanged）
    connect(ui->recordPathEdt, &QLineEdit::textChanged, this, [this](const QString &text) {
        ui->recordPathEdt->setToolTip(text.trimmed());
        ui->notDisplayCheck->setCheckable(!text.trimmed().isEmpty());
    });

    initDefaults();
}

StartConfigWidget::~StartConfigWidget()
{
    delete ui;
}

void StartConfigWidget::initDefaults()
{
    ui->bitRateEdit->setValidator(new QIntValidator(1, 99999, this));

    ui->maxSizeBox->addItem("640");
    ui->maxSizeBox->addItem("720");
    ui->maxSizeBox->addItem("1080");
    ui->maxSizeBox->addItem("1280");
    ui->maxSizeBox->addItem("1920");
    ui->maxSizeBox->addItem(tr("original"));

    ui->formatBox->addItem("mp4");
    ui->formatBox->addItem("mkv");

    ui->lockOrientationBox->addItem(tr("no lock"));
    ui->lockOrientationBox->addItem("0");
    ui->lockOrientationBox->addItem("90");
    ui->lockOrientationBox->addItem("180");
    ui->lockOrientationBox->addItem("270");
    ui->lockOrientationBox->setCurrentIndex(0);
}

quint32 StartConfigWidget::bitRate() const
{
    return connectparams::bitRate(ui->bitRateEdit->text(), ui->bitRateBox->currentText());
}

void StartConfigWidget::applyBitRate(quint32 bitRate)
{
    if (bitRate == 0) {
        ui->bitRateBox->setCurrentText("Mbps");
    } else if (bitRate % 1000000 == 0) {
        ui->bitRateEdit->setText(QString::number(bitRate / 1000000));
        ui->bitRateBox->setCurrentText("Mbps");
    } else {
        ui->bitRateEdit->setText(QString::number(bitRate / 1000));
        ui->bitRateBox->setCurrentText("Kbps");
    }
}

int StartConfigWidget::maxSizeIndex() const
{
    return ui->maxSizeBox->currentIndex();
}

void StartConfigWidget::setMaxSizeIndex(int index)
{
    ui->maxSizeBox->setCurrentIndex(index);
}

QString StartConfigWidget::maxSizeText() const
{
    return ui->maxSizeBox->currentText().trimmed();
}

int StartConfigWidget::recordFormatIndex() const
{
    return ui->formatBox->currentIndex();
}

void StartConfigWidget::setRecordFormatIndex(int index)
{
    ui->formatBox->setCurrentIndex(index);
}

QString StartConfigWidget::recordFormatText() const
{
    return ui->formatBox->currentText().trimmed();
}

QString StartConfigWidget::recordPath() const
{
    return ui->recordPathEdt->text();
}

void StartConfigWidget::setRecordPath(const QString &path)
{
    ui->recordPathEdt->setText(path);
}

int StartConfigWidget::lockOrientationIndex() const
{
    return ui->lockOrientationBox->currentIndex();
}

void StartConfigWidget::setLockOrientationIndex(int index)
{
    ui->lockOrientationBox->setCurrentIndex(index);
}

bool StartConfigWidget::isFrameless() const
{
    return ui->framelessCheck->isChecked();
}

void StartConfigWidget::setFrameless(bool checked)
{
    ui->framelessCheck->setChecked(checked);
}

bool StartConfigWidget::isRecordScreen() const
{
    return ui->recordScreenCheck->isChecked();
}

void StartConfigWidget::setRecordScreen(bool checked)
{
    ui->recordScreenCheck->setChecked(checked);
}

bool StartConfigWidget::isBackgroundRecord() const
{
    return ui->notDisplayCheck->isChecked();
}

void StartConfigWidget::setBackgroundRecord(bool checked)
{
    ui->notDisplayCheck->setChecked(checked);
}

bool StartConfigWidget::isReverseConnect() const
{
    return ui->useReverseCheck->isChecked();
}

void StartConfigWidget::setReverseConnect(bool checked)
{
    ui->useReverseCheck->setChecked(checked);
}

bool StartConfigWidget::isShowFps() const
{
    return ui->fpsCheck->isChecked();
}

void StartConfigWidget::setShowFps(bool checked)
{
    ui->fpsCheck->setChecked(checked);
}

bool StartConfigWidget::isAlwaysOnTop() const
{
    return ui->alwaysTopCheck->isChecked();
}

void StartConfigWidget::setAlwaysOnTop(bool checked)
{
    ui->alwaysTopCheck->setChecked(checked);
}

bool StartConfigWidget::isCloseScreen() const
{
    return ui->closeScreenCheck->isChecked();
}

void StartConfigWidget::setCloseScreen(bool checked)
{
    ui->closeScreenCheck->setChecked(checked);
}

bool StartConfigWidget::isStayAwake() const
{
    return ui->stayAwakeCheck->isChecked();
}

void StartConfigWidget::setStayAwake(bool checked)
{
    ui->stayAwakeCheck->setChecked(checked);
}

QComboBox *StartConfigWidget::scriptComboBox() const
{
    return ui->gameBox;
}

QString StartConfigWidget::currentScriptText() const
{
    return ui->gameBox->currentText();
}
