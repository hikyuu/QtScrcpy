#include <QtTest/QtTest>

#include "keymappanelgeometry.h"

namespace {

KeyMapPanelGeometryInput baseInput()
{
    KeyMapPanelGeometryInput input;
    input.frameGlobal = QRect(100, 100, 800, 600);
    input.videoGlobal = input.frameGlobal;
    input.screenAvailable = QRect(0, 0, 1920, 1080);
    input.panelSize = QSize(340, 0);
    input.gap = 8;
    input.margin = 8;
    input.allowOutside = true;
    return input;
}

QVector<QPointF> handlesAtX(double x)
{
    QVector<QPointF> points;
    for (int i = 0; i < 6; ++i) {
        points.append(QPointF(x, 0.15 + i * 0.12));
    }
    return points;
}

} // namespace

class KeyMapPanelGeometryTest : public QObject
{
    Q_OBJECT
private slots:
    void docksOutsideRightWhenRoomAvailable();
    void flipsToLeftNearRightScreenEdge();
    void fallsBackInsideWhenNoRoomOutside();
    void fullScreenForcesInside();
    void avoidsHandlesInsideOverlay();
    void collapsedPanelStaysCompactAndInside();
    void alwaysWithinScreenAndFrame();
};

void KeyMapPanelGeometryTest::docksOutsideRightWhenRoomAvailable()
{
    const KeyMapPanelGeometryResult result = computeKeyMapPanelGeometry(baseInput());
    QVERIFY(result.outside);
    QCOMPARE(result.side, 0);
    QCOMPARE(result.globalGeometry.left(), 100 + 800 + 8);
    QCOMPARE(result.globalGeometry.width(), 340);
    QCOMPARE(result.globalGeometry.height(), 600);
    QVERIFY(!result.globalGeometry.intersects(baseInput().frameGlobal));
    QVERIFY(baseInput().screenAvailable.contains(result.globalGeometry));
}

void KeyMapPanelGeometryTest::flipsToLeftNearRightScreenEdge()
{
    KeyMapPanelGeometryInput input = baseInput();
    input.frameGlobal = QRect(1500, 100, 400, 600);
    input.videoGlobal = input.frameGlobal;
    const KeyMapPanelGeometryResult result = computeKeyMapPanelGeometry(input);
    QVERIFY(result.outside);
    QCOMPARE(result.side, 1);
    QCOMPARE(result.globalGeometry.right() + 1, 1500 - 8);
    QVERIFY(input.screenAvailable.contains(result.globalGeometry));
    QVERIFY(!result.globalGeometry.intersects(input.frameGlobal));
}

void KeyMapPanelGeometryTest::fallsBackInsideWhenNoRoomOutside()
{
    KeyMapPanelGeometryInput input = baseInput();
    input.frameGlobal = QRect(0, 0, 1920, 1080);
    input.videoGlobal = input.frameGlobal;
    input.screenAvailable = QRect(0, 0, 1920, 1080);
    const KeyMapPanelGeometryResult result = computeKeyMapPanelGeometry(input);
    QVERIFY(!result.outside);
    QVERIFY(input.frameGlobal.contains(result.globalGeometry));
  }

void KeyMapPanelGeometryTest::fullScreenForcesInside()
{
    KeyMapPanelGeometryInput input = baseInput();
    input.allowOutside = false;
    const KeyMapPanelGeometryResult result = computeKeyMapPanelGeometry(input);
    QVERIFY(!result.outside);
    QVERIFY(input.frameGlobal.contains(result.globalGeometry));
}

void KeyMapPanelGeometryTest::avoidsHandlesInsideOverlay()
{
    KeyMapPanelGeometryInput input = baseInput();
    input.allowOutside = false;

    // 键位集中在右侧时，面板选左侧
    input.handlePositions = handlesAtX(0.9);
    KeyMapPanelGeometryResult result = computeKeyMapPanelGeometry(input);
    QVERIFY(!result.outside);
    QCOMPARE(result.side, 1);
    for (int i = 0; i < input.handlePositions.size(); ++i) {
        const QPointF p(input.videoGlobal.left() + input.handlePositions.at(i).x() * input.videoGlobal.width(),
                        input.videoGlobal.top() + input.handlePositions.at(i).y() * input.videoGlobal.height());
        QVERIFY(!result.globalGeometry.contains(p.toPoint()));
    }

    // 键位集中在左侧时，面板选右侧
    input.handlePositions = handlesAtX(0.1);
    result = computeKeyMapPanelGeometry(input);
    QVERIFY(!result.outside);
    QCOMPARE(result.side, 0);
    for (int i = 0; i < input.handlePositions.size(); ++i) {
        const QPointF p(input.videoGlobal.left() + input.handlePositions.at(i).x() * input.videoGlobal.width(),
                        input.videoGlobal.top() + input.handlePositions.at(i).y() * input.videoGlobal.height());
        QVERIFY(!result.globalGeometry.contains(p.toPoint()));
    }

    // 左右两侧下方都有键位时，顶部横条避免遮挡键位而被选中
    input.handlePositions.clear();
    input.handlePositions.append(QPointF(0.1, 0.7));
    input.handlePositions.append(QPointF(0.9, 0.7));
    input.handlePositions.append(QPointF(0.1, 0.85));
    input.handlePositions.append(QPointF(0.9, 0.85));
    result = computeKeyMapPanelGeometry(input);
    QVERIFY(!result.outside);
    QCOMPARE(result.side, 3);
    for (int i = 0; i < input.handlePositions.size(); ++i) {
        const QPointF p(input.videoGlobal.left() + input.handlePositions.at(i).x() * input.videoGlobal.width(),
                        input.videoGlobal.top() + input.handlePositions.at(i).y() * input.videoGlobal.height());
        QVERIFY(!result.globalGeometry.contains(p.toPoint()));
    }
}

void KeyMapPanelGeometryTest::collapsedPanelStaysCompactAndInside()
{
    KeyMapPanelGeometryInput input = baseInput();
    input.allowOutside = false;
    input.panelSize = QSize(220, 48);
    const KeyMapPanelGeometryResult result = computeKeyMapPanelGeometry(input);
    QVERIFY(!result.outside);
    QCOMPARE(result.globalGeometry.width(), 220);
    QCOMPARE(result.globalGeometry.height(), 48);
    QVERIFY(input.frameGlobal.contains(result.globalGeometry));

    // 外部停靠时也保持折叠尺寸
    input.allowOutside = true;
    const KeyMapPanelGeometryResult outsideResult = computeKeyMapPanelGeometry(input);
    QVERIFY(outsideResult.outside);
    QCOMPARE(outsideResult.globalGeometry.size(), QSize(220, 48));
}

void KeyMapPanelGeometryTest::alwaysWithinScreenAndFrame()
{
    // 极端窄窗口
    KeyMapPanelGeometryInput input = baseInput();
    input.frameGlobal = QRect(10, 10, 240, 180);
    input.videoGlobal = input.frameGlobal;
    input.allowOutside = false;
    input.panelSize = QSize(340, 0);
    const KeyMapPanelGeometryResult result = computeKeyMapPanelGeometry(input);
    QVERIFY(!result.outside);
    QVERIFY(input.frameGlobal.contains(result.globalGeometry));
    QVERIFY(result.globalGeometry.width() <= input.frameGlobal.width());
    QVERIFY(result.globalGeometry.height() <= input.frameGlobal.height());

    // 窗口部分移出屏幕时，外部停靠仍钳制在可用屏幕内
    KeyMapPanelGeometryInput offscreen = baseInput();
    offscreen.frameGlobal = QRect(-300, -50, 400, 300);
    offscreen.videoGlobal = offscreen.frameGlobal;
    const KeyMapPanelGeometryResult clamped = computeKeyMapPanelGeometry(offscreen);
    QVERIFY(offscreen.screenAvailable.contains(clamped.globalGeometry));
}

QTEST_GUILESS_MAIN(KeyMapPanelGeometryTest)
#include "tst_keymappanelgeometry.moc"
