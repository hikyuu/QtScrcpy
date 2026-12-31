#ifndef STARTCONFIGWIDGET_H
#define STARTCONFIGWIDGET_H

#include <QGroupBox>
#include <QString>

class QComboBox;

namespace Ui
{
class StartConfigWidget;
}

// 启动配置面板：码率/尺寸/格式/方向、录制路径、键位脚本选择与各启动复选框。
// 字段读写封装为 setter/getter，按钮操作通过信号通知 Dialog。
class StartConfigWidget : public QGroupBox
{
    Q_OBJECT

public:
    explicit StartConfigWidget(QWidget *parent = nullptr);
    ~StartConfigWidget();

    // 初始化下拉框条目与输入校验（构造时调用，等价原 Dialog::initUI 中配置区部分）
    void initDefaults();

    // 码率：bitRate() 返回 bps；applyBitRate 按原逻辑回填输入框与单位
    quint32 bitRate() const;
    void applyBitRate(quint32 bitRate);

    int maxSizeIndex() const;
    void setMaxSizeIndex(int index);
    QString maxSizeText() const;

    int recordFormatIndex() const;
    void setRecordFormatIndex(int index);
    QString recordFormatText() const;

    QString recordPath() const;
    void setRecordPath(const QString &path);

    int lockOrientationIndex() const;
    void setLockOrientationIndex(int index);

    bool isFrameless() const;
    void setFrameless(bool checked);
    bool isRecordScreen() const;
    void setRecordScreen(bool checked);
    bool isBackgroundRecord() const;
    void setBackgroundRecord(bool checked);
    bool isReverseConnect() const;
    void setReverseConnect(bool checked);
    bool isShowFps() const;
    void setShowFps(bool checked);
    bool isAlwaysOnTop() const;
    void setAlwaysOnTop(bool checked);
    bool isCloseScreen() const;
    void setCloseScreen(bool checked);
    bool isStayAwake() const;
    void setStayAwake(bool checked);

    // 键位脚本下拉框（交给 KeyMapPanel 维护列表与选中项）
    QComboBox *scriptComboBox() const;
    QString currentScriptText() const;

signals:
    void selectRecordPathRequested();
    void recordScreenClicked(bool checked);
    void scriptRefreshRequested();
    void scriptApplyRequested();

private:
    Ui::StartConfigWidget *ui;
};

#endif // STARTCONFIGWIDGET_H
