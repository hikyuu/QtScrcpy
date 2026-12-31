#ifndef KEYMAPEDITOR_H
#define KEYMAPEDITOR_H

#include <QWidget>

class KeyMapEditorCanvas;
class KeyMapEditorPanel;
class KeyMapEditorSession;

// 键位脚本图形化编辑器：覆盖在投屏窗口上的透明画布 + 侧边属性面板。
// 本类是装配者：持有 Session 并把画布、面板与保存/关闭弹窗连接起来。
// 共享状态与编辑逻辑见 keymapeditorsession，面板见 keymapeditorpanel，画布见 keymapeditorcanvas。
class KeyMapEditorOverlay : public QWidget
{
    Q_OBJECT
public:
    explicit KeyMapEditorOverlay(QWidget *parent, const QString &filePath, const QString &scriptText);
    ~KeyMapEditorOverlay() override;

    // 视频显示区在本控件坐标系中的矩形，所有归一化坐标按它换算
    void setVideoRect(const QRect &rect);
    // 工具栏再次点击或外部请求关闭（未保存时弹确认）
    void requestClose();
    bool isDirty() const;
    QString filePath() const;
    QString scriptText() const;

signals:
    void scriptSaved(const QString &filePath, const QString &scriptText);
    void closed();

protected:
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    void leaveEvent(QEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;
    void showEvent(QShowEvent *event) override;
    void hideEvent(QHideEvent *event) override;

private:
    void layoutPanel();
    void applyPanelMode(bool outside);
    void onSave();
    void onClose();

    KeyMapEditorSession *m_session = nullptr;
    KeyMapEditorCanvas *m_canvas = nullptr;
    KeyMapEditorPanel *m_panel = nullptr;
    QRect m_videoRect;
};

#endif // KEYMAPEDITOR_H
