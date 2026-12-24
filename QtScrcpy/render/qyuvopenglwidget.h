#ifndef QYUVOPENGLWIDGET_H
#define QYUVOPENGLWIDGET_H
#include <QOpenGLBuffer>
#include <QOpenGLFunctions_3_3_Core> // 包含 glMapBuffer 等核心函数
#include <QOpenGLShaderProgram>
#include <QOpenGLWidget>
#include <QElapsedTimer>
#include <QMutex>

#include <memory>

class QOffscreenSurface;
class QThread;
class YuvUploadWorker;

// GUI 线程绘制与上传线程共享的纹理信息（由 mutex 保护）
struct YuvUploadShared
{
    QMutex mutex;
    GLuint tex[3] = { 0, 0, 0 };
    bool ready = false;
};

class QYUVOpenGLWidget
    : public QOpenGLWidget
    , protected QOpenGLFunctions_3_3_Core
{
    Q_OBJECT
public:
    explicit QYUVOpenGLWidget(QWidget *parent = nullptr);
    virtual ~QYUVOpenGLWidget() override;

    QSize minimumSizeHint() const override;
    QSize sizeHint() const override;

    void setFrameSize(const QSize &frameSize);
    const QSize &frameSize();
    void updateTextures(const quint8 *dataY, const quint8 *dataU, const quint8 *dataV,
                        int linesizeY, int linesizeU, int linesizeV, const std::shared_ptr<void> &owner);

protected:
    void initializeGL() override;
    void paintGL() override;
    void resizeGL(int width, int height) override;

private:
    void initShader();
    void startUploadWorker();
    void stopUploadWorker();

private:
    QElapsedTimer elapsedTimer;
    // 视频帧尺寸
    QSize m_frameSize = { -1, -1 };

    // 顶点缓冲对象(Vertex Buffer Objects, VBO)：默认即为VertexBuffer(GL_ARRAY_BUFFER)类型
    QOpenGLBuffer m_vbo;

    // 着色器程序：编译链接着色器
    QOpenGLShaderProgram m_shaderProgram;

    // 上传线程：独立 GL 上下文（与控件上下文共享纹理），PBO/纹理上传全部在其中完成
    YuvUploadWorker *m_uploadWorker = nullptr;
    QThread *m_uploadThread = nullptr;
    QOffscreenSurface *m_uploadSurface = nullptr;
    YuvUploadShared m_shared;
};

#endif // QYUVOPENGLWIDGET_H
