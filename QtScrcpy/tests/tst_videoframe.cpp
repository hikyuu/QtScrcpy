#include <QtTest/QtTest>

#include <cstring>

extern "C"
{
#include "libavutil/buffer.h"
#include "libavutil/frame.h"
#include "libavutil/mem.h"
}

#include "decoder.h"
#include "videobuffer.h"
#include "framecopy.h"

namespace
{
struct FreeTracker
{
    int freeCount = 0;
};

void releaseCustomBuffer(void *opaque, uint8_t *data)
{
    FreeTracker *tracker = static_cast<FreeTracker *>(opaque);
    ++tracker->freeCount;
    av_free(data);
}
}

class VideoFramePipelineTest : public QObject
{
    Q_OBJECT
private slots:
    void decoderRetainsFrameAfterSourceUnref();
    void copyPackedRows();
    void copyStridedRows();
};

void VideoFramePipelineTest::decoderRetainsFrameAfterSourceUnref()
{
    FreeTracker tracker;
    AVFrame *received = nullptr;

    Decoder decoder([&received](AVFrame *frame) {
        received = frame;
    });

    VideoBuffer *vb = decoder.m_vb;
    QVERIFY(vb != nullptr);

    const int width = 4;
    const int height = 2;
    const int ySize = width * height;
    uint8_t *yData = static_cast<uint8_t *>(av_malloc(ySize));
    QVERIFY(yData != nullptr);
    memset(yData, 0x5A, ySize);
    AVBufferRef *yBuffer = av_buffer_create(yData, ySize, releaseCustomBuffer, &tracker, 0);
    QVERIFY(yBuffer != nullptr);

    AVFrame *sourceFrame = vb->decodingFrame();
    QVERIFY(sourceFrame != nullptr);
    sourceFrame->format = AV_PIX_FMT_YUV420P;
    sourceFrame->width = width;
    sourceFrame->height = height;
    sourceFrame->buf[0] = yBuffer;
    sourceFrame->data[0] = yData;
    sourceFrame->linesize[0] = width;

    bool previousSkipped = true;
    vb->offerDecodedFrame(previousSkipped);
    QVERIFY(!previousSkipped);

    // 模拟 Decoder 收到 newFrame：onNewFrame 应该只增加引用计数，
    // 并把一个独立持有缓冲引用的 AVFrame 交给回调
    decoder.onNewFrame();

    QVERIFY(received != nullptr);
    QCOMPARE(received->width, width);
    QCOMPARE(received->height, height);
    QCOMPARE(received->linesize[0], width);
    QCOMPARE(received->data[0], yData);
    QCOMPARE(static_cast<uint8_t>(received->data[0][0]), static_cast<uint8_t>(0x5A));
    QCOMPARE(tracker.freeCount, 0);

    // 模拟解码线程复用原 AVFrame：释放源帧引用后，回调拿到的帧仍然有效
    av_frame_unref(sourceFrame);
    QCOMPARE(tracker.freeCount, 0);
    for (int i = 0; i < ySize; ++i) {
        QCOMPARE(static_cast<uint8_t>(received->data[0][i]), static_cast<uint8_t>(0x5A));
    }

    // 最后一个引用释放时才真正回收缓冲
    av_frame_free(&received);
    QVERIFY(received == nullptr);
    QCOMPARE(tracker.freeCount, 1);
}

void VideoFramePipelineTest::copyPackedRows()
{
    const quint8 source[] = { 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12 };
    quint8 destination[sizeof(source)] = {};

    renderutil::copyPlaneRows(destination, source, 4, 3, 4);

    QCOMPARE(QByteArray(reinterpret_cast<const char *>(destination), sizeof(destination)),
             QByteArray(reinterpret_cast<const char *>(source), sizeof(source)));
}

void VideoFramePipelineTest::copyStridedRows()
{
    const int rowBytes = 3;
    const int rows = 4;
    const int stride = 8;
    quint8 source[4][8] = {};
    for (int row = 0; row < rows; ++row) {
        for (int col = 0; col < rowBytes; ++col) {
            source[row][col] = static_cast<quint8>(row * 16 + col + 1);
        }
    }

    quint8 destination[4 * 3 + 2];
    memset(destination, 0xEE, sizeof(destination));
    renderutil::copyPlaneRows(destination, &source[0][0], rowBytes, rows, stride);

    for (int row = 0; row < rows; ++row) {
        for (int col = 0; col < rowBytes; ++col) {
            QCOMPARE(static_cast<quint8>(destination[row * rowBytes + col]),
                     static_cast<quint8>(row * 16 + col + 1));
        }
    }
    // 只写紧凑平面大小，不能越过尾部
    QCOMPARE(static_cast<quint8>(destination[rows * rowBytes]), static_cast<quint8>(0xEE));
    QCOMPARE(static_cast<quint8>(destination[rows * rowBytes + 1]), static_cast<quint8>(0xEE));
}

QTEST_GUILESS_MAIN(VideoFramePipelineTest)

#include "tst_videoframe.moc"
