#ifndef USBCONNECTWIDGET_H
#define USBCONNECTWIDGET_H

#include <QGroupBox>
#include <QString>
#include <QStringList>

namespace Ui
{
class UsbConnectWidget;
}

// USB 连接面板：设备名称、设备序列号选择与启停服务 / 刷新 / 获取 IP / adbd / 音频按钮。
// 序列号列表与当前选中的读写封装为接口；按钮与选择变化通过信号通知 Dialog。
class UsbConnectWidget : public QGroupBox
{
    Q_OBJECT

public:
    explicit UsbConnectWidget(QWidget *parent = nullptr);
    ~UsbConnectWidget();

    QString userNameText() const;
    void setUserNameText(const QString &name);

    // 设备序列号下拉框（顺序与 connectedPhoneList 一致）
    QString currentSerial() const;
    QString currentSerialTrimmed() const;
    int serialCount() const;
    int serialIndex(const QString &serial) const;
    QString serialAt(int index) const;
    void setCurrentIndex(int index);
    // 整体重建序列号列表（内部屏蔽 combo 信号，调用方自行触发一次选中同步）
    void setSerialList(const QStringList &serials, int currentIndex);

signals:
    void updateNameRequested();
    void startServerRequested();
    void stopServerRequested();
    void stopAllServerRequested();
    void updateDeviceRequested();
    void getIpRequested();
    void startAdbdRequested();
    void installSndcpyRequested();
    void startAudioRequested();
    void stopAudioRequested();
    // 下拉框当前项变化（对应原 on_serialBox_currentIndexChanged）
    void serialChanged(const QString &serial);
    // 用户手动选择（combo activated）
    void serialActivated(const QString &serial);

private:
    Ui::UsbConnectWidget *ui;
};

#endif // USBCONNECTWIDGET_H
