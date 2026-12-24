#include <QCoreApplication>
#include <QMetaObject>
#include <QOpenGLContext>
#include <QOpenGLTexture>
#include <QOffscreenSurface>
#include <QSurfaceFormat>
#include <QThread>
#include <QDebug>
#include <QMutexLocker>
#include <QVector>
#include <QByteArray>

#include <array>
#include <cstring>

#include "qyuvopenglwidget.h"
#include "framecopy.h"

// 存储顶点坐标和纹理坐标
// 存在一起缓存在vbo
// 使用glVertexAttribPointer指定访问方式即可
// 顶点坐标 + 纹理坐标 (优化内存布局)
static const GLfloat coordinate[] = {
        // 顶点坐标 (x, y, z)
        -1.0f, -1.0f, 0.0f,
        1.0f, -1.0f, 0.0f,
        -1.0f,  1.0f, 0.0f,
        1.0f,  1.0f, 0.0f,

        // 纹理坐标 (u, v)
        0.0f, 1.0f,
        1.0f, 1.0f,
        0.0f, 0.0f,
        1.0f, 0.0f
};

// 顶点着色器
static const QString s_vertShader = R"(
    attribute vec3 vertexIn;    // xyz顶点坐标
    attribute vec2 textureIn;    // xy纹理坐标
    varying vec2 textureOut;    // 传递给片段着色器的纹理坐标
    void main(void)
    {
        gl_Position = vec4(vertexIn, 1.0);  // 1.0表示vertexIn是一个顶点位置
        textureOut = textureIn; // 纹理坐标直接传递给片段着色器
    }
)";

// 修复后的片段着色器（标准BT.709矩阵）
static QString s_fragShader = R"(
    varying vec2 textureOut;
    uniform sampler2D textureY;
    uniform sampler2D textureU;
    uniform sampler2D textureV;

    void main() {
        float y = texture2D(textureY, textureOut).r;
        float u = texture2D(textureU, textureOut).r - 0.5;
        float v = texture2D(textureV, textureOut).r - 0.5;

        // BT.709 标准转换矩阵
        float r = y + 1.5748 * v;
        float g = y - 0.1873 * u - 0.4681 * v;
        float b = y + 1.8556 * u;

        gl_FragColor = vec4(r, g, b, 1.0);
    }
)";

namespace
{
const int kTextureSetCount = 3;
}

// 上传线程的工作对象：持有独立 QOpenGLContext（与控件上下文共享纹理），
// 负责 PBO 映射/拷贝、纹理创建与 glTexSubImage2D，全部不占用 GUI 线程。
class YuvUploadWorker : public QObject
{
public:
    YuvUploadWorker(QOpenGLContext *uploadContext, QOffscreenSurface *surface, YuvUploadShared *shared, QYUVOpenGLWidget *widget)
        : m_ctx(uploadContext)
        , m_surface(surface)
        , m_shared(shared)
        , m_widget(widget)
    {
    }

    // 以下两个在渲染线程执行
    void init();
    void shutdown();

    // 以下在 GUI 线程调用：只登记帧引用与参数，不发散像素拷贝
    void submitFrame(const quint8 *dataY, const quint8 *dataU, const quint8 *dataV,
                     int linesizeY, int linesizeU, int linesizeV, const QSize &frameSize,
                     const std::shared_ptr<void> &owner);

private:
    struct FrameSlot
    {
        // owner 保持底层 AVFrame 缓冲存活，渲染线程上传完成后在渲染线程释放
        std::shared_ptr<void> owner;
        const quint8 *data[3] = { nullptr, nullptr, nullptr };
        int linesize[3] = { 0, 0, 0 };
        int width = 0;
        int height = 0;
        enum State
        {
            Free,
            Pending,
            Uploading
        };
        State state = Free;
        quint64 seq = 0;
    };

    struct TexturePool
    {
        TexturePool() { memset(tex, 0, sizeof(tex)); }
        GLuint tex[kTextureSetCount][3];
    };

    // 以下仅在渲染线程执行
    void applyPending();
    void uploadSlot(FrameSlot &slot);
    bool ensureResources(const QSize &size);
    bool uploadPlane(int plane, const FrameSlot &slot, int set);
    void initPBOs(const QSize &size);
    void deInitPBOs();

private:
    QOpenGLContext *m_ctx = nullptr;
    QOffscreenSurface *m_surface = nullptr;
    YuvUploadShared *m_shared = nullptr;
    QYUVOpenGLWidget *m_widget = nullptr;

    // 必须在删除 m_ctx 之前 reset，QOpenGLFunctions 析构会访问上下文后端引用计数
    std::unique_ptr<QOpenGLFunctions_3_3_Core> m_gl;
    bool m_glReady = false;

    // 暂存槽：GUI 线程写入，渲染线程读取/上传
    QMutex m_slotMutex;
    std::array<FrameSlot, 3> m_slots;
    quint64 m_seq = 0;
    bool m_schedulePosted = false;

    // 渲染线程私有 GL 资源
    QVector<TexturePool> m_pools;
    int m_poolIndex = -1;
    QSize m_currentSize;
    int m_frontSet = -1;
    GLuint m_pbo[3][2] = { { 0, 0 }, { 0, 0 }, { 0, 0 } };
    int m_pboIndex[3] = { 0, 0, 0 };
};

void YuvUploadWorker::init()
{
    if (!m_ctx || !m_surface || m_glReady) {
        return;
    }

    if (!m_ctx->makeCurrent(m_surface)) {
        qWarning() << "YuvUploadWorker: makeCurrent failed";
        return;
    }
    m_gl.reset(new QOpenGLFunctions_3_3_Core());
    if (!m_gl->initializeOpenGLFunctions()) {
        qWarning() << "YuvUploadWorker: initializeOpenGLFunctions failed";
        m_gl.reset();
        m_ctx->doneCurrent();
        return;
    }

    m_gl->glDisable(GL_DEPTH_TEST);
    m_gl->glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
    m_glReady = true;
}

void YuvUploadWorker::shutdown()
{
    if (m_shared) {
        QMutexLocker locker(&m_shared->mutex);
        m_shared->ready = false;
        m_shared->tex[0] = 0;
        m_shared->tex[1] = 0;
        m_shared->tex[2] = 0;
    }

    if (m_ctx) {
        if (m_glReady) {
            m_gl->glFinish();
            deInitPBOs();
            for (int i = 0; i < m_pools.size(); ++i) {
                for (int set = 0; set < kTextureSetCount; ++set) {
                    m_gl->glDeleteTextures(3, m_pools[i].tex[set]);
                }
            }
            m_pools.clear();
            m_poolIndex = -1;
            m_glReady = false;
        }
        // 先释放函数包装对象，再销毁上下文，避免 Qt 后端引用计数断言
        m_gl.reset();
        m_ctx->doneCurrent();
        delete m_ctx;
        m_ctx = nullptr;
    }
}

void YuvUploadWorker::submitFrame(const quint8 *dataY, const quint8 *dataU, const quint8 *dataV,
                                  int linesizeY, int linesizeU, int linesizeV, const QSize &frameSize,
                                  const std::shared_ptr<void> &owner)
{
    if (!dataY || !dataU || !dataV) {
        return;
    }
    const int width = frameSize.width();
    const int height = frameSize.height();
    if (width <= 0 || height <= 0 || width / 2 <= 0 || height / 2 <= 0) {
        return;
    }

    bool needSchedule = false;
    {
        QMutexLocker locker(&m_slotMutex);
        FrameSlot *slot = nullptr;
        FrameSlot *reusablePending = nullptr;
        for (FrameSlot &s : m_slots) {
            if (s.state == FrameSlot::Free) {
                slot = &s;
                break;
            }
            if (s.state == FrameSlot::Pending && !reusablePending) {
                reusablePending = &s;
            }
        }
        if (!slot) {
            slot = reusablePending;
        }
        if (!slot) {
            return;
        }

        slot->owner = owner;
        slot->data[0] = dataY;
        slot->data[1] = dataU;
        slot->data[2] = dataV;
        slot->linesize[0] = linesizeY;
        slot->linesize[1] = linesizeU;
        slot->linesize[2] = linesizeV;
        slot->width = width;
        slot->height = height;
        slot->seq = ++m_seq;
        slot->state = FrameSlot::Pending;

        if (!m_schedulePosted) {
            m_schedulePosted = true;
            needSchedule = true;
        }
    }
    if (needSchedule) {
        QMetaObject::invokeMethod(this, [this]() { applyPending(); }, Qt::QueuedConnection);
    }
}

void YuvUploadWorker::applyPending()
{
    for (;;) {
        FrameSlot *chosen = nullptr;
        {
            QMutexLocker locker(&m_slotMutex);
            for (FrameSlot &s : m_slots) {
                if (s.state == FrameSlot::Pending && (!chosen || s.seq > chosen->seq)) {
                    chosen = &s;
                }
            }
            if (!chosen) {
                m_schedulePosted = false;
                return;
            }
            // 只保留最新一帧，更旧的待上传帧直接丢弃（在渲染线程释放其 AVFrame 引用）
            for (FrameSlot &s : m_slots) {
                if (s.state == FrameSlot::Pending && &s != chosen) {
                    s.state = FrameSlot::Free;
                    s.owner.reset();
                    s.data[0] = s.data[1] = s.data[2] = nullptr;
                }
            }
            chosen->state = FrameSlot::Uploading;
        }

        uploadSlot(*chosen);

        {
            QMutexLocker locker(&m_slotMutex);
            chosen->owner.reset();
            chosen->data[0] = chosen->data[1] = chosen->data[2] = nullptr;
            chosen->state = FrameSlot::Free;
        }
    }
}

bool YuvUploadWorker::ensureResources(const QSize &size)
{
    if (!m_glReady) {
        return false;
    }
    if (m_poolIndex >= 0 && m_currentSize == size) {
        return true;
    }

    const int chromaWidth = size.width() / 2;
    const int chromaHeight = size.height() / 2;

    TexturePool pool;
    m_gl->glGenTextures(kTextureSetCount * 3, &pool.tex[0][0]);
    for (int set = 0; set < kTextureSetCount; ++set) {
        for (int plane = 0; plane < 3; ++plane) {
            const int width = (plane == 0) ? size.width() : chromaWidth;
            const int height = (plane == 0) ? size.height() : chromaHeight;
            m_gl->glBindTexture(GL_TEXTURE_2D, pool.tex[set][plane]);
            m_gl->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
            m_gl->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            m_gl->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
            m_gl->glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
            m_gl->glTexImage2D(GL_TEXTURE_2D, 0, GL_LUMINANCE, width, height, 0, GL_LUMINANCE, GL_UNSIGNED_BYTE, nullptr);
        }
    }
    m_gl->glBindTexture(GL_TEXTURE_2D, 0);

    deInitPBOs();
    initPBOs(size);

    // 旧尺寸纹理可能还被 GUI 上一帧引用，不立即删除，统一在线程退出时释放
    m_pools.append(pool);
    m_poolIndex = m_pools.size() - 1;
    m_currentSize = size;
    m_frontSet = -1;
    return true;
}

void YuvUploadWorker::initPBOs(const QSize &size)
{
    const int width = size.width();
    const int height = size.height();
    const GLsizeiptr planeSizes[3] = {
        static_cast<GLsizeiptr>(width) * height,
        static_cast<GLsizeiptr>(width / 2) * (height / 2),
        static_cast<GLsizeiptr>(width / 2) * (height / 2)
    };

    m_gl->glGenBuffers(6, &m_pbo[0][0]);
    for (int plane = 0; plane < 3; ++plane) {
        for (int i = 0; i < 2; ++i) {
            m_gl->glBindBuffer(GL_PIXEL_UNPACK_BUFFER, m_pbo[plane][i]);
            m_gl->glBufferData(GL_PIXEL_UNPACK_BUFFER, planeSizes[plane], nullptr, GL_STREAM_DRAW);
        }
        m_pboIndex[plane] = 0;
    }
    m_gl->glBindBuffer(GL_PIXEL_UNPACK_BUFFER, 0);
}

void YuvUploadWorker::deInitPBOs()
{
    bool any = false;
    for (int plane = 0; plane < 3; ++plane) {
        for (int i = 0; i < 2; ++i) {
            if (m_pbo[plane][i] != 0) {
                any = true;
            }
        }
    }
    if (any) {
        m_gl->glDeleteBuffers(6, &m_pbo[0][0]);
    }
    memset(m_pbo, 0, sizeof(m_pbo));
    memset(m_pboIndex, 0, sizeof(m_pboIndex));
}

bool YuvUploadWorker::uploadPlane(int plane, const FrameSlot &slot, int set)
{
    const int width = (plane == 0) ? slot.width : slot.width / 2;
    const int height = (plane == 0) ? slot.height : slot.height / 2;
    const quint8 *src = slot.data[plane];
    const int stride = slot.linesize[plane];
    if (!src || stride < width) {
        return false;
    }

    const int pboIdx = m_pboIndex[plane];
    m_gl->glBindBuffer(GL_PIXEL_UNPACK_BUFFER, m_pbo[plane][pboIdx]);
    void *pboData = m_gl->glMapBuffer(GL_PIXEL_UNPACK_BUFFER, GL_WRITE_ONLY);
    if (!pboData) {
        m_gl->glBindBuffer(GL_PIXEL_UNPACK_BUFFER, 0);
        return false;
    }
    renderutil::copyPlaneRows(static_cast<quint8 *>(pboData), src, width, height, static_cast<quint32>(stride));
    m_gl->glUnmapBuffer(GL_PIXEL_UNPACK_BUFFER);

    m_gl->glBindTexture(GL_TEXTURE_2D, m_pools[m_poolIndex].tex[set][plane]);
    m_gl->glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, width, height, GL_LUMINANCE, GL_UNSIGNED_BYTE, nullptr);
    m_gl->glBindBuffer(GL_PIXEL_UNPACK_BUFFER, 0);

    m_pboIndex[plane] = (pboIdx + 1) % 2;
    return true;
}

void YuvUploadWorker::uploadSlot(FrameSlot &slot)
{
    if (!m_glReady) {
        return;
    }
    const QSize size(slot.width, slot.height);
    if (!ensureResources(size)) {
        return;
    }

    const int set = (m_frontSet + 1) % kTextureSetCount;
    if (!uploadPlane(0, slot, set) || !uploadPlane(1, slot, set) || !uploadPlane(2, slot, set)) {
        return;
    }

    // 等待上传命令完成，保证共享纹理在 GUI 上下文采样时数据已经可见
    m_gl->glFinish();

    const TexturePool &pool = m_pools[m_poolIndex];
    {
        QMutexLocker locker(&m_shared->mutex);
        m_shared->tex[0] = pool.tex[set][0];
        m_shared->tex[1] = pool.tex[set][1];
        m_shared->tex[2] = pool.tex[set][2];
        m_shared->ready = true;
    }
    m_frontSet = set;

    if (m_widget) {
        QMetaObject::invokeMethod(m_widget, [widget = m_widget]() { widget->update(); }, Qt::QueuedConnection);
    }
}

QYUVOpenGLWidget::QYUVOpenGLWidget(QWidget *parent) : QOpenGLWidget(parent)
{
    /*
    QSurfaceFormat format = QSurfaceFormat::defaultFormat();
    format.setColorSpace(QSurfaceFormat::sRGBColorSpace);
    format.setProfile(QSurfaceFormat::CompatibilityProfile);
    format.setMajorVersion(3);
    format.setMinorVersion(2);
    QSurfaceFormat::setDefaultFormat(format);
    */
}

QYUVOpenGLWidget::~QYUVOpenGLWidget()
{
    // 先断开上下文销毁信号，避免基类析构阶段回调访问已析构的派生成员
    if (QOpenGLContext *ctx = context()) {
        disconnect(ctx, nullptr, this, nullptr);
    }
    stopUploadWorker();

    makeCurrent();
    m_vbo.destroy();
    doneCurrent();
}

QSize QYUVOpenGLWidget::minimumSizeHint() const
{
    return QSize(50, 50);
}

QSize QYUVOpenGLWidget::sizeHint() const
{
    return size();
}

void QYUVOpenGLWidget::setFrameSize(const QSize &frameSize)
{
    if (m_frameSize != frameSize) {
        m_frameSize = frameSize;
        update();
    }
}

const QSize &QYUVOpenGLWidget::frameSize()
{
    return m_frameSize;
}

void QYUVOpenGLWidget::updateTextures(const quint8 *dataY, const quint8 *dataU, const quint8 *dataV,
                                      int linesizeY, int linesizeU, int linesizeV, const std::shared_ptr<void> &owner)
{
    if (!m_uploadWorker) {
        // 控件尚未完成首次 initializeGL，请求一次绘制让初始化流程跑起来
        update();
        return;
    }
    // GUI 线程只登记帧引用，不解码像素拷贝；PBO/纹理上传全部交给渲染线程
    m_uploadWorker->submitFrame(dataY, dataU, dataV, linesizeY, linesizeU, linesizeV, m_frameSize, owner);
}

void QYUVOpenGLWidget::initializeGL()
{
    initializeOpenGLFunctions();
    glDisable(GL_DEPTH_TEST);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 1);

    // 顶点缓冲对象初始化
    m_vbo.create();
    m_vbo.bind();
    m_vbo.allocate(coordinate, sizeof(coordinate));
    initShader();

    glClearColor(0.0, 0.0, 0.0, 0.0);
    glClear(GL_COLOR_BUFFER_BIT);

    // 上下文被销毁前（如控件重建）先停掉上传线程，避免引用失效的共享上下文
    if (QOpenGLContext *ctx = context()) {
        connect(ctx, &QOpenGLContext::aboutToBeDestroyed, this, &QYUVOpenGLWidget::stopUploadWorker, Qt::UniqueConnection);
    }
    startUploadWorker();
}

void QYUVOpenGLWidget::startUploadWorker()
{
    stopUploadWorker();

    QOpenGLContext *widgetContext = context();
    if (!widgetContext) {
        return;
    }

    // QOffscreenSurface 必须在 GUI 线程创建/销毁，但可在上传线程 makeCurrent
    m_uploadSurface = new QOffscreenSurface();
    m_uploadSurface->setFormat(widgetContext->format());
    m_uploadSurface->create();
    if (!m_uploadSurface->isValid()) {
        qWarning() << "QYUVOpenGLWidget: offscreen surface is invalid, video upload disabled";
        delete m_uploadSurface;
        m_uploadSurface = nullptr;
        return;
    }

    // 共享上下文必须在不被占用的状态下创建共享列表（WGL 的 wglShareLists 要求
    // share context 当前未在其他线程占用），因此暂时释放控件上下文、创建后再恢复
    QOpenGLContext *uploadContext = new QOpenGLContext();
    uploadContext->setFormat(widgetContext->format());
    uploadContext->setShareContext(widgetContext);
    doneCurrent();
    const bool created = uploadContext->create();
    makeCurrent();
    if (!created) {
        qWarning() << "QYUVOpenGLWidget: create shared upload OpenGL context failed";
        delete uploadContext;
        delete m_uploadSurface;
        m_uploadSurface = nullptr;
        return;
    }

    m_uploadThread = new QThread();
    uploadContext->moveToThread(m_uploadThread);
    m_uploadWorker = new YuvUploadWorker(uploadContext, m_uploadSurface, &m_shared, this);
    m_uploadWorker->moveToThread(m_uploadThread);
    connect(m_uploadThread, &QThread::started, m_uploadWorker, [worker = m_uploadWorker]() { worker->init(); });
    m_uploadThread->start();
}

void QYUVOpenGLWidget::stopUploadWorker()
{
    if (m_uploadWorker && m_uploadThread && m_uploadThread->isRunning()) {
        QMetaObject::invokeMethod(m_uploadWorker, [worker = m_uploadWorker]() { worker->shutdown(); }, Qt::BlockingQueuedConnection);
    }
    if (m_uploadThread) {
        m_uploadThread->quit();
        m_uploadThread->wait();
    }
    delete m_uploadWorker;
    m_uploadWorker = nullptr;
    delete m_uploadThread;
    m_uploadThread = nullptr;
    delete m_uploadSurface;
    m_uploadSurface = nullptr;

    QMutexLocker locker(&m_shared.mutex);
    m_shared.ready = false;
    m_shared.tex[0] = 0;
    m_shared.tex[1] = 0;
    m_shared.tex[2] = 0;
}

void QYUVOpenGLWidget::paintGL()
{
    GLuint textures[3] = { 0, 0, 0 };
    bool ready = false;
    {
        QMutexLocker locker(&m_shared.mutex);
        ready = m_shared.ready;
        if (ready) {
            textures[0] = m_shared.tex[0];
            textures[1] = m_shared.tex[1];
            textures[2] = m_shared.tex[2];
        }
    }
    if (!ready) {
        return;
    }

    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, textures[0]);

    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, textures[1]);

    glActiveTexture(GL_TEXTURE2);
    glBindTexture(GL_TEXTURE_2D, textures[2]);

    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
}

void QYUVOpenGLWidget::resizeGL(int width, int height)
{
    glViewport(0, 0, width, height);
    repaint();
}

void QYUVOpenGLWidget::initShader()
{
    if (QCoreApplication::testAttribute(Qt::AA_UseOpenGLES)) {
        s_fragShader.prepend(R"(
                             precision mediump int;
                             precision mediump float;
                             )");
    }
    m_shaderProgram.addShaderFromSourceCode(QOpenGLShader::Vertex, s_vertShader);
    m_shaderProgram.addShaderFromSourceCode(QOpenGLShader::Fragment, s_fragShader);
    m_shaderProgram.link();
    m_shaderProgram.bind();

    // 指定顶点坐标和纹理坐标在vbo中的访问方式
    m_shaderProgram.setAttributeBuffer("vertexIn", GL_FLOAT, 0, 3, 3 * sizeof(float));
    m_shaderProgram.enableAttributeArray("vertexIn");

    m_shaderProgram.setAttributeBuffer("textureIn", GL_FLOAT, 12 * sizeof(float), 2, 2 * sizeof(float));
    m_shaderProgram.enableAttributeArray("textureIn");

    // 关联片段着色器中的纹理单元和opengl中的纹理单元
    m_shaderProgram.setUniformValue("textureY", 0);
    m_shaderProgram.setUniformValue("textureU", 1);
    m_shaderProgram.setUniformValue("textureV", 2);
}
