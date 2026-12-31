#ifndef KEYMAPOVERLAYCONTROLLER_H
#define KEYMAPOVERLAYCONTROLLER_H

#include <QObject>
#include <QPointer>
#include <QRect>
#include <QString>

#include <functional>

class QWidget;
class MaskWidget;
class KeyMapEditorOverlay;

// 管理 VideoForm 上的键位遮罩层（MaskWidget）与图形化键位编辑器遮罩（KeyMapEditorOverlay）：
// 懒创建、几何同步、设备 keyMapChanged/销毁时的失效，以及把编辑器保存结果转发给宿主。
// 不依赖 VideoForm：宿主提供父窗口与视频区矩形回调，保存/请求编辑通过信号通知。
class KeyMapOverlayController : public QObject
{
    Q_OBJECT
public:
    // host 作为遮罩层的父窗口；videoRect 返回视频显示区在 host 坐标系中的矩形
    KeyMapOverlayController(QWidget *host, std::function<QRect()> videoRect, QObject *parent = nullptr);
    ~KeyMapOverlayController() override;

    void setSerial(const QString &serial);
    // 切换 keymap 遮罩层（首次调用时创建，之后隐藏/显示切换）
    void toggleMask();
    // 图形化键位编辑器：toggle 请求由外部提供脚本内容后调用 openKeyMapEditor
    void toggleKeyMapEditor();
    void openKeyMapEditor(const QString &filePath, const QString &scriptText);
    void updateKeyMapEditorGeometry();
    // 编辑器遮罩是否正在显示（显示期间 nativeEvent 需跳过原始鼠标输入）
    bool isEditingKeyMap() const;
    // 键位脚本被替换/转换器销毁/窗口关闭时丢弃遮罩层，避免持有失效的 keymap 指针
    void invalidateMask();

signals:
    void editKeyMapRequested(const QString &serial);
    void keyMapScriptSaved(const QString &serial, const QString &filePath, const QString &scriptText);

private:
    void closeKeyMapEditor();
    void onKeyMapEditorSaved(const QString &filePath, const QString &scriptText);

    QWidget *m_host = nullptr;
    std::function<QRect()> m_videoRect;
    QString m_serial;
    QPointer<MaskWidget> m_maskWidget;
    QPointer<KeyMapEditorOverlay> m_keyMapEditor;
};

#endif // KEYMAPOVERLAYCONTROLLER_H
