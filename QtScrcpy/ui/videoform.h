#ifndef VIDEOFORM_H
#define VIDEOFORM_H

#include <QByteArray>
#include <QPointer>
#include <QWidget>

#include <memory>

#include "../QtScrcpyCore/include/QtScrcpyCore.h"
#include "windowgeometry.h"

namespace Ui
{
    class videoForm;
}

class ToolForm;
class FileHandler;
class QYUVOpenGLWidget;
class QLabel;
class KeyMapOverlayController;
class VideoActionController;
class DeviceInputForwarder;
class VideoWindowController;

// 投屏窗口：装配 UI 并组合各控制器（窗口/动作/输入/键位遮罩），
// 对外保留既有公开接口（Dialog/ToolForm/GroupController 的对接点）。
class VideoForm : public QWidget, public qsc::DeviceObserver
{
    Q_OBJECT
public:
    explicit VideoForm(bool framelessWindow = false, bool skin = true, QWidget *parent = 0);
    ~VideoForm();

    void staysOnTop(bool top = true);
    void updateShowSize(const QSize &newSize);
    // 连接时统一入口：应用设备帧尺寸、窗口模式与上次保存的窗口矩形
    void applyStartupGeometry(const QSize &frameSize, WindowMode mode);
    // 切换窗口模式（幂等）：Normal / ShortSide1080，切换时按当前帧尺寸重算窗口
    void setWindowMode(WindowMode mode);
    WindowMode windowMode() const;
    void updateRender(const qsc::VideoFrame &frame);
    void setSerial(const QString& serial);
    QRect getGrabCursorRect();
    const QSize &frameSize();
    void resizeSquare();
    void removeBlackRect();
    void showFPS(bool show);
    void switchFullScreen();
    void switchMaximumWindow();
    quint32 fps() const;

    // 切换 keymap 遮罩层（首次调用时创建，之后隐藏/显示切换）
    void toggleMask();
    // 图形化键位编辑器：toggle 请求由 Dialog 提供脚本内容后调用 openKeyMapEditor
    void toggleKeyMapEditor();
    void openKeyMapEditor(const QString &filePath, const QString &scriptText);

    bool isHost();
signals:
    void winMouseMove(int dx, int dy, DWORD buttons);
    void editKeyMapRequested(const QString &serial);
    void keyMapScriptSaved(const QString &serial, const QString &filePath, const QString &scriptText);

private:
    void onFrame(const qsc::VideoFrame &frame) override;
    void updateFPS(quint32 fps) override;
    void grabCursor(bool grab) override;

    void initUI();

    void showToolForm(bool show = true);

protected:
    void mousePressEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseDoubleClickEvent(QMouseEvent *event) override;
    void wheelEvent(QWheelEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    void keyReleaseEvent(QKeyEvent *event) override;

    void paintEvent(QPaintEvent *) override;
    void showEvent(QShowEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;
    void moveEvent(QMoveEvent *event) override;
    void changeEvent(QEvent *event) override;
    void closeEvent(QCloseEvent *event) override;

    void dragEnterEvent(QDragEnterEvent *event) override;
    void dragMoveEvent(QDragMoveEvent *event) override;
    void dragLeaveEvent(QDragLeaveEvent *event) override;
    void dropEvent(QDropEvent *event) override;

private:
    // ui
    Ui::videoForm *ui;
    QPointer<ToolForm> m_toolForm;
    QPointer<QWidget> m_loadingWidget;
    QPointer<QYUVOpenGLWidget> m_videoWidget;
    QPointer<QLabel> m_fpsLabel;

    //inside member
    bool m_skin = true;
    QString m_serial;
    quint32 m_fps = 0;

    // 控制器：窗口几何/皮肤、快捷键/拖放、输入转发、键位遮罩
    std::unique_ptr<VideoWindowController> m_windowController;
    std::unique_ptr<VideoActionController> m_actionController;
    std::unique_ptr<DeviceInputForwarder> m_inputForwarder;
    std::unique_ptr<KeyMapOverlayController> m_overlayController;

    bool nativeEvent(const QByteArray &eventType, void *message, long *result);
};

#endif // VIDEOFORM_H
