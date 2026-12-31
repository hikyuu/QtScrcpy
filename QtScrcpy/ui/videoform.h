#ifndef VIDEOFORM_H
#define VIDEOFORM_H

#include <QByteArray>
#include <QPointer>
#include <QWidget>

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
class MaskWidget;
class KeyMapEditorOverlay;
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

    void updateStyleSheet(bool vertical);
    QMargins getMargins(bool vertical);
    void initUI();

    void showToolForm(bool show = true);
    void moveCenter();
    // 按当前帧尺寸与窗口模式重算显示区并应用（含全屏/最大化退出、皮肤边框与最小/最大尺寸约束）
    void applyDisplaySize(bool vertical, bool clearSizeConstraints);
    // 窗口矩形持久化唯一出口
    void saveWindowRect();
    void installShortcut();
    QRect getScreenRect();
    // 键位脚本被替换/转换器销毁时丢弃遮罩层，避免持有失效的 keymap 指针
    void invalidateMask();
    void closeKeyMapEditor();
    void updateKeyMapEditorGeometry();
    void onKeyMapEditorSaved(const QString &filePath, const QString &scriptText);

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
    QPointer<MaskWidget> m_maskWidget;
    QPointer<KeyMapEditorOverlay> m_keyMapEditor;

    //inside member
    QSize m_frameSize;
    QSize m_normalSize;
    QPoint m_dragPosition;
    float m_widthHeightRatio = 0.5f;
    bool m_skin = true;
    WindowMode m_windowMode = WindowMode::Normal; // MOBA 模式下窗口短边固定为 1080
    QPoint m_fullScreenBeforePos;
    QString m_serial;
    quint32 m_fps = 0;

    // WM_INPUT 复用固定缓冲区（构造时按 sizeof(RAWINPUT) 初始化一次），避免每次鼠标移动分配内存
    QByteArray m_rawInputBuffer;

    bool nativeEvent(const QByteArray &eventType, void *message, long *result);

    void registerRawInput(HWND hwnd);
};

#endif // VIDEOFORM_H
