#include <QtTest/QtTest>

#include <QByteArray>
#include <QDataStream>
#include <QIODevice>
#include <QPointF>
#include <QSize>
#include <QString>
#include <QVector>

#include "cursorstate.h"
#include "mouseprotocol.h"

namespace
{

class FakeCursorHost : public CursorHost
{
public:
    bool activeWindow = true;
    mutable int calls = 0;

    bool hasActiveWindow() const override
    {
        ++calls;
        return activeWindow;
    }
};

} // namespace

class CursorStateTest : public QObject
{
    Q_OBJECT
private slots:
    void mouseMoveNormalizesAndTracksLastPosition();
    void hideBlocksMouseMoveAndResumes();
    void hideRestoreWithLolStyleKeepsLastPosition();
    void cursorStyleAndAttackInvariants();
    void ctrlCursorInvariants();
    void fakeHostRecordsQueries();
    void cursorFlagsEncoding();
    void cursorPacketEncoding();
    void pingPacketEncoding();
    void activityPacketEncoding();
    void foregroundLineParsing();
    void foregroundExtractionMultilineDedupe();
    void pongLineParsing();
    void incomingLineMixing();
};

void CursorStateTest::mouseMoveNormalizesAndTracksLastPosition()
{
    CursorState state;
    QVERIFY(!state.hideCursor());
    QVERIFY(!state.lolCursorStyle());
    QVERIFY(!state.attackCursorActive());
    QVERIFY(!state.ctrlCursorActive());
    QCOMPARE(state.lastNx(), 0.5);
    QCOMPARE(state.lastNy(), 0.5);

    const CursorFrame first = state.onMouseMove(QPointF(250, 500), QSize(1000, 1000), QSize(1000, 1000));
    QVERIFY(first.valid);
    QCOMPARE(first.nx, 0.25);
    QCOMPARE(first.ny, 0.5);
    QVERIFY(!first.hideCursor);
    QVERIFY(!first.lolCursor);
    QVERIFY(!first.attackCursor);
    QVERIFY(!first.ctrlCursor);
    QCOMPARE(state.lastNx(), 0.25);
    QCOMPARE(state.lastNy(), 0.5);
    QCOMPARE(state.showSize(), QSize(1000, 1000));

    // 越界坐标钳制到 [0,1]
    const CursorFrame clamped = state.onMouseMove(QPointF(-10, 2000), QSize(1000, 1000), QSize(1000, 1000));
    QVERIFY(clamped.valid);
    QCOMPARE(clamped.nx, 0.0);
    QCOMPARE(clamped.ny, 1.0);
    QCOMPARE(state.lastNx(), 0.0);
    QCOMPARE(state.lastNy(), 1.0);

    // 尺寸变化后按新 showSize 归一化
    const CursorFrame resized = state.onMouseMove(QPointF(100, 50), QSize(200, 100), QSize(200, 100));
    QVERIFY(resized.valid);
    QCOMPARE(resized.nx, 0.5);
    QCOMPARE(resized.ny, 0.5);
    QCOMPARE(state.showSize(), QSize(200, 100));
}

void CursorStateTest::hideBlocksMouseMoveAndResumes()
{
    FakeCursorHost host;
    host.activeWindow = true;
    CursorState state(&host);

    state.onMouseMove(QPointF(250, 500), QSize(1000, 1000), QSize(1000, 1000));
    QCOMPARE(state.lastNx(), 0.25);
    QCOMPARE(state.lastNy(), 0.5);

    // 隐藏：存在活动窗口 -> 下发中心点帧
    const CursorFrame hidden = state.onHideCursorChanged(true);
    QVERIFY(hidden.valid);
    QVERIFY(hidden.hideCursor);
    QCOMPARE(hidden.nx, 0.5);
    QCOMPARE(hidden.ny, 0.5);
    QVERIFY(state.hideCursor());
    QCOMPARE(host.calls, 1);

    // 隐藏状态下鼠标移动被屏蔽，不更新最近坐标也不下发
    const CursorFrame ignored = state.onMouseMove(QPointF(900, 100), QSize(1000, 1000), QSize(1000, 1000));
    QVERIFY(!ignored.valid);
    QCOMPARE(state.lastNx(), 0.25);
    QCOMPARE(state.lastNy(), 0.5);

    // 恢复：非 lol 样式下发中心点
    const CursorFrame shown = state.onHideCursorChanged(false);
    QVERIFY(shown.valid);
    QVERIFY(!shown.hideCursor);
    QCOMPARE(shown.nx, 0.5);
    QCOMPARE(shown.ny, 0.5);
    QVERIFY(!state.hideCursor());
    QCOMPARE(host.calls, 2);

    // 无活动窗口：状态更新但不产生帧
    host.activeWindow = false;
    const CursorFrame noWindow = state.onHideCursorChanged(true);
    QVERIFY(!noWindow.valid);
    QVERIFY(state.hideCursor());
    QCOMPARE(host.calls, 3);
}

void CursorStateTest::hideRestoreWithLolStyleKeepsLastPosition()
{
    FakeCursorHost host;
    host.activeWindow = true;
    CursorState state(&host);

    state.onMouseMove(QPointF(250, 500), QSize(1000, 1000), QSize(1000, 1000));
    const CursorFrame style = state.onCursorStyleChanged(true);
    QVERIFY(style.valid);
    QVERIFY(style.lolCursor);
    QCOMPARE(style.nx, 0.25);
    QCOMPARE(style.ny, 0.5);

    const CursorFrame hidden = state.onHideCursorChanged(true);
    QVERIFY(hidden.valid);
    QVERIFY(hidden.hideCursor);
    QVERIFY(hidden.lolCursor);
    QCOMPARE(hidden.nx, 0.5);

    // lol 样式下恢复光标：保留最近鼠标位置与 LOL 样式，不回中心
    const CursorFrame restored = state.onHideCursorChanged(false);
    QVERIFY(restored.valid);
    QVERIFY(!restored.hideCursor);
    QVERIFY(restored.lolCursor);
    QCOMPARE(restored.nx, 0.25);
    QCOMPARE(restored.ny, 0.5);
}

void CursorStateTest::cursorStyleAndAttackInvariants()
{
    CursorState state;
    state.onMouseMove(QPointF(250, 500), QSize(1000, 1000), QSize(1000, 1000));

    // 非隐藏 + 非 lol：普攻状态被记录但不主动下发
    const CursorFrame attackPlain = state.onAttackCursorChanged(true);
    QVERIFY(!attackPlain.valid);
    QVERIFY(state.attackCursorActive());

    // 打开 lol 样式：刷新帧带上已记录的普攻状态
    const CursorFrame styleOn = state.onCursorStyleChanged(true);
    QVERIFY(styleOn.valid);
    QVERIFY(styleOn.lolCursor);
    QVERIFY(styleOn.attackCursor);
    QCOMPARE(styleOn.nx, 0.25);
    QCOMPARE(styleOn.ny, 0.5);

    // 相同样式重复设置：无效变更
    const CursorFrame styleSame = state.onCursorStyleChanged(true);
    QVERIFY(!styleSame.valid);

    // 关闭 lol 样式：同时清除普攻状态，并原地刷新
    const CursorFrame styleOff = state.onCursorStyleChanged(false);
    QVERIFY(styleOff.valid);
    QVERIFY(!styleOff.lolCursor);
    QVERIFY(!styleOff.attackCursor);
    QVERIFY(!state.attackCursorActive());

    // lol 样式下普攻切换：按最近坐标下发
    state.onCursorStyleChanged(true);
    const CursorFrame attackLol = state.onAttackCursorChanged(true);
    QVERIFY(attackLol.valid);
    QVERIFY(attackLol.lolCursor);
    QVERIFY(attackLol.attackCursor);
    QCOMPARE(attackLol.nx, 0.25);
    QCOMPARE(attackLol.ny, 0.5);

    // 隐藏模式下普攻切换：按中心点下发
    FakeCursorHost host;
    CursorState hiddenState(&host);
    hiddenState.onMouseMove(QPointF(250, 500), QSize(1000, 1000), QSize(1000, 1000));
    hiddenState.onCursorStyleChanged(true);
    hiddenState.onHideCursorChanged(true);
    const CursorFrame attackHidden = hiddenState.onAttackCursorChanged(false);
    QVERIFY(attackHidden.valid);
    QVERIFY(attackHidden.hideCursor);
    QVERIFY(attackHidden.lolCursor);
    QVERIFY(!attackHidden.attackCursor);
    QCOMPARE(attackHidden.nx, 0.5);
    QCOMPARE(attackHidden.ny, 0.5);
}

void CursorStateTest::ctrlCursorInvariants()
{
    CursorState state;
    state.onMouseMove(QPointF(250, 500), QSize(1000, 1000), QSize(1000, 1000));

    // 非隐藏 + 非 lol：Ctrl 状态被记录但不主动下发
    const CursorFrame ctrlPlain = state.onCtrlCursorChanged(true);
    QVERIFY(!ctrlPlain.valid);
    QVERIFY(state.ctrlCursorActive());

    // 打开 lol 样式：刷新帧带上已记录的 Ctrl 状态
    const CursorFrame styleOn = state.onCursorStyleChanged(true);
    QVERIFY(styleOn.valid);
    QVERIFY(styleOn.lolCursor);
    QVERIFY(styleOn.ctrlCursor);
    QCOMPARE(styleOn.nx, 0.25);
    QCOMPARE(styleOn.ny, 0.5);

    // lol 样式下 Ctrl 切换：按最近坐标下发
    const CursorFrame ctrlLol = state.onCtrlCursorChanged(false);
    QVERIFY(ctrlLol.valid);
    QVERIFY(ctrlLol.lolCursor);
    QVERIFY(!ctrlLol.ctrlCursor);
    QVERIFY(!state.ctrlCursorActive());
    QCOMPARE(ctrlLol.nx, 0.25);
    QCOMPARE(ctrlLol.ny, 0.5);

    // 关闭 lol 样式：同时清除 Ctrl 状态，并原地刷新
    state.onCtrlCursorChanged(true);
    const CursorFrame styleOff = state.onCursorStyleChanged(false);
    QVERIFY(styleOff.valid);
    QVERIFY(!styleOff.lolCursor);
    QVERIFY(!styleOff.ctrlCursor);
    QVERIFY(!state.ctrlCursorActive());

    // 隐藏模式下 Ctrl 切换：按中心点下发
    FakeCursorHost host;
    CursorState hiddenState(&host);
    hiddenState.onMouseMove(QPointF(250, 500), QSize(1000, 1000), QSize(1000, 1000));
    hiddenState.onCursorStyleChanged(true);
    hiddenState.onHideCursorChanged(true);
    const CursorFrame ctrlHidden = hiddenState.onCtrlCursorChanged(true);
    QVERIFY(ctrlHidden.valid);
    QVERIFY(ctrlHidden.hideCursor);
    QVERIFY(ctrlHidden.lolCursor);
    QVERIFY(ctrlHidden.ctrlCursor);
    QCOMPARE(ctrlHidden.nx, 0.5);
    QCOMPARE(ctrlHidden.ny, 0.5);
}

void CursorStateTest::fakeHostRecordsQueries()
{
    FakeCursorHost host;
    CursorState state(&host);

    // 只有 hidden 转换会查询活动窗口，且每次转换都查询一次
    state.onHideCursorChanged(true);
    state.onHideCursorChanged(false);
    host.activeWindow = false;
    state.onHideCursorChanged(true);
    QCOMPARE(host.calls, 3);

    // 鼠标移动/样式/普攻/Ctrl 转换不触碰宿主
    state.onMouseMove(QPointF(10, 10), QSize(100, 100), QSize(100, 100));
    state.onCursorStyleChanged(true);
    state.onAttackCursorChanged(true);
    state.onCtrlCursorChanged(true);
    QCOMPARE(host.calls, 3);
}

void CursorStateTest::cursorFlagsEncoding()
{
    QCOMPARE(mouseprotocol::encodeCursorFlags(false, false, false, false), quint32(0));
    QCOMPARE(mouseprotocol::encodeCursorFlags(true, false, false, false), quint32(0x1));
    QCOMPARE(mouseprotocol::encodeCursorFlags(false, true, false, false), quint32(0x8));
    QCOMPARE(mouseprotocol::encodeCursorFlags(false, true, true, false), quint32(0x18));
    QCOMPARE(mouseprotocol::encodeCursorFlags(false, true, false, true), quint32(0x48));
    QCOMPARE(mouseprotocol::encodeCursorFlags(false, true, true, true), quint32(0x58));
    // 未启用 lol 样式时 attack / ctrl 位不置位
    QCOMPARE(mouseprotocol::encodeCursorFlags(false, false, true, true), quint32(0));
    QCOMPARE(mouseprotocol::encodeCursorFlags(true, true, true, true), quint32(0x59));
}

void CursorStateTest::cursorPacketEncoding()
{
    const QByteArray data = mouseprotocol::encodeCursorPacket(0.25, 0.5, 0x59);
    QCOMPARE(data.size(), mouseprotocol::kCursorPacketSize);
    QCOMPARE(data.size(), 12);

    QDataStream stream(data);
    stream.setByteOrder(QDataStream::LittleEndian);
    stream.setFloatingPointPrecision(QDataStream::SinglePrecision);
    float x = 0.0f;
    float y = 0.0f;
    quint32 flags = 0;
    stream >> x >> y >> flags;
    QVERIFY(qAbs(x - 0.25f) < 1e-6f);
    QVERIFY(qAbs(y - 0.5f) < 1e-6f);
    QCOMPARE(flags, quint32(0x59));

    mouseprotocol::EncodedCursor cursor;
    cursor.x = 0.75;
    cursor.y = 0.125;
    cursor.hideCursor = true;
    cursor.lolCursor = true;
    cursor.attackCursor = true;
    cursor.ctrlCursor = true;
    const QByteArray fromStruct = mouseprotocol::encodeCursorPacket(cursor);
    QCOMPARE(fromStruct, mouseprotocol::encodeCursorPacket(0.75, 0.125, 0x59));
}

void CursorStateTest::foregroundLineParsing()
{
    using mouseprotocol::parseForegroundLine;

    const auto valid = parseForegroundLine("{\"type\":\"foreground\",\"pkg\":\"  com.tencent.lolm  \"}");
    QVERIFY(valid.valid);
    QCOMPARE(valid.package, QStringLiteral("com.tencent.lolm"));

    QVERIFY(!parseForegroundLine("").valid);
    QVERIFY(!parseForegroundLine("   \r").valid);
    QVERIFY(!parseForegroundLine("{\"type\":").valid);
    QVERIFY(!parseForegroundLine("[1,2,3]").valid);
    QVERIFY(!parseForegroundLine("{\"type\":\"heartbeat\",\"pkg\":\"com.a\"}").valid);
    QVERIFY(!parseForegroundLine("{\"type\":\"foreground\",\"pkg\":\"   \"}").valid);
    QVERIFY(!parseForegroundLine("{\"type\":\"foreground\"}").valid);
    QVERIFY(!parseForegroundLine("not json at all").valid);
}

void CursorStateTest::foregroundExtractionMultilineDedupe()
{
    using mouseprotocol::extractForegroundPackages;

    QByteArray buffer;
    QString lastPackage;

    const QByteArray chunk =
        "\n"
        "   \r\n"
        "{\"type\":\"foreground\",\"pkg\":\"com.a\"}\n"
        "{\"type\":\"foreground\",\"pkg\":\"com.a\"}\n"
        "not json\n"
        "{\"type\":\"foreground\",\"pkg\":\"com.b\"}\r\n"
        "{\"type\":\"foreground\",\"pkg\":\"com.a\"}\n";
    const QVector<QString> changed = extractForegroundPackages(buffer, lastPackage, chunk);
    QCOMPARE(changed.size(), 3);
    QCOMPARE(changed.at(0), QStringLiteral("com.a"));
    QCOMPARE(changed.at(1), QStringLiteral("com.b"));
    QCOMPARE(changed.at(2), QStringLiteral("com.a"));
    QCOMPARE(lastPackage, QStringLiteral("com.a"));
    QVERIFY(buffer.isEmpty());

    // 半行跨块缓存，拼接完整后再触发
    QByteArray crossBuffer;
    QString crossLast;
    QVERIFY(extractForegroundPackages(crossBuffer, crossLast, "{\"type\":\"foreground\",\"pkg\":\"com").isEmpty());
    QCOMPARE(crossBuffer.size(), 31);
    const QVector<QString> next = extractForegroundPackages(crossBuffer, crossLast, ".tencent.lolm\"}\n");
    QCOMPARE(next.size(), 1);
    QCOMPARE(next.at(0), QStringLiteral("com.tencent.lolm"));
    QCOMPARE(crossLast, QStringLiteral("com.tencent.lolm"));
    QVERIFY(crossBuffer.isEmpty());

    // 相同包名再次回传被去重
    QVERIFY(extractForegroundPackages(crossBuffer, crossLast, "{\"type\":\"foreground\",\"pkg\":\"com.tencent.lolm\"}\n").isEmpty());
    QCOMPARE(crossLast, QStringLiteral("com.tencent.lolm"));

    // 超过缓冲区上限时丢弃半行缓冲，后续完整行仍可解析
    QByteArray overflowBuffer;
    QString overflowLast;
    QVERIFY(extractForegroundPackages(overflowBuffer, overflowLast, QByteArray(32, 'x'), 16).isEmpty());
    QVERIFY(overflowBuffer.isEmpty());
    const QVector<QString> afterOverflow =
        extractForegroundPackages(overflowBuffer, overflowLast, "{\"type\":\"foreground\",\"pkg\":\"com.c\"}\n", 16);
    QCOMPARE(afterOverflow.size(), 1);
    QCOMPARE(afterOverflow.at(0), QStringLiteral("com.c"));
}

void CursorStateTest::pingPacketEncoding()
{
    const quint32 seq = 0x89abcdefu;
    const QByteArray data = mouseprotocol::encodePingPacket(seq);
    QCOMPARE(data.size(), mouseprotocol::kCursorPacketSize);

    QDataStream stream(data);
    stream.setByteOrder(QDataStream::LittleEndian);
    quint32 first = 0;
    quint32 second = 0;
    quint32 flags = 0;
    stream >> first >> second >> flags;
    QCOMPARE(first, seq);
    QCOMPARE(second, quint32(0));
    QCOMPARE(flags, quint32(mouseprotocol::kCursorFlagPing | mouseprotocol::kCursorFlagKeepAlive));
}

void CursorStateTest::activityPacketEncoding()
{
    const QByteArray data = mouseprotocol::encodeActivityPacket();
    QCOMPARE(data.size(), mouseprotocol::kCursorPacketSize);
    QCOMPARE(data, mouseprotocol::encodeCursorPacket(
                       0.0,
                       0.0,
                       mouseprotocol::kCursorFlagKeepAlive | mouseprotocol::kCursorFlagActivity));
    QCOMPARE(mouseprotocol::kCursorFlagActivity, quint32(0x80));

    QDataStream stream(data);
    stream.setByteOrder(QDataStream::LittleEndian);
    quint32 xBits = 0;
    quint32 yBits = 0;
    quint32 flags = 0;
    stream >> xBits >> yBits >> flags;
    QCOMPARE(xBits, quint32(0));
    QCOMPARE(yBits, quint32(0));
    QCOMPARE(flags, quint32(mouseprotocol::kCursorFlagKeepAlive | mouseprotocol::kCursorFlagActivity));
}

void CursorStateTest::pongLineParsing()
{
    using mouseprotocol::parsePongLine;

    const auto valid = parsePongLine("{\"type\":\"pong\",\"seq\":123456789}");
    QVERIFY(valid.valid);
    QCOMPARE(valid.sequence, quint32(123456789));

    const auto maxSeq = parsePongLine("{\"type\":\"pong\",\"seq\":4294967295}");
    QVERIFY(maxSeq.valid);
    QCOMPARE(maxSeq.sequence, quint32(0xffffffffu));

    QVERIFY(!parsePongLine("").valid);
    QVERIFY(!parsePongLine("{\"type\":\"foreground\",\"seq\":1}").valid);
    QVERIFY(!parsePongLine("{\"type\":\"pong\"}").valid);
    QVERIFY(!parsePongLine("{\"type\":\"pong\",\"seq\":-1}").valid);
    QVERIFY(!parsePongLine("{\"type\":\"pong\",\"seq\":4294967296}").valid);
    QVERIFY(!parsePongLine("{\"type\":\"pong\",\"seq\":1.5}").valid);
    QVERIFY(!parsePongLine("{\"type\":\"pong\",\"seq\":\"7\"}").valid);
}

void CursorStateTest::incomingLineMixing()
{
    using mouseprotocol::processIncomingLines;

    QByteArray buffer;
    QString lastPackage;
    const QByteArray chunk =
        "{\"type\":\"pong\",\"seq\":10}\n"
        "{\"type\":\"foreground\",\"pkg\":\"com.a\"}\n"
        "{\"type\":\"pong\",\"seq\":11}\n"
        "{\"type\":\"foreground\",\"pkg\":\"com.b\"}\n"
        "{\"type\":\"pong\",\"seq\":";
    const mouseprotocol::IncomingLineEvents events = processIncomingLines(buffer, lastPackage, chunk);
    QCOMPARE(events.pongSequences.size(), 2);
    QCOMPARE(events.pongSequences.at(0), quint32(10));
    QCOMPARE(events.pongSequences.at(1), quint32(11));
    QCOMPARE(events.foregroundPackages.size(), 2);
    QCOMPARE(events.foregroundPackages.at(0), QStringLiteral("com.a"));
    QCOMPARE(events.foregroundPackages.at(1), QStringLiteral("com.b"));

    const mouseprotocol::IncomingLineEvents next =
        processIncomingLines(buffer, lastPackage, "12}\n{\"type\":\"foreground\",\"pkg\":\"com.b\"}\n");
    QCOMPARE(next.pongSequences.size(), 1);
    QCOMPARE(next.pongSequences.at(0), quint32(12));
    QVERIFY(next.foregroundPackages.isEmpty());
    QVERIFY(buffer.isEmpty());
}

QTEST_GUILESS_MAIN(CursorStateTest)
#include "tst_cursorstate.moc"
