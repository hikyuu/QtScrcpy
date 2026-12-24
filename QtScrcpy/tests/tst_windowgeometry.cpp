#include <QtTest/QtTest>

#include <QSize>

#include "windowgeometry.h"

class WindowGeometryTest : public QObject
{
    Q_OBJECT
private slots:
    void shortSide1080LandscapeKeepsRatio();
    void shortSide1080PortraitKeepsRatio();
    void shortSide1080BoundarySquareAndAspect();
    void shortSide1080RoundsOtherSide();
    void shortSide1080IgnoresScreenSize();
    void normalModeFitsScreenLandscape();
    void normalModeFitsScreenPortrait();
    void normalModeRejectsInvalidScreenOrFrame();
};

void WindowGeometryTest::shortSide1080LandscapeKeepsRatio()
{
    // 16:9
    QCOMPARE(WindowGeometry::displaySize(QSize(1920, 1080), WindowMode::ShortSide1080, QSize(2560, 1440)), QSize(1920, 1080));
    // 4:3
    QCOMPARE(WindowGeometry::displaySize(QSize(1024, 768), WindowMode::ShortSide1080, QSize(2560, 1440)), QSize(1440, 1080));
}

void WindowGeometryTest::shortSide1080PortraitKeepsRatio()
{
    // 9:16
    QCOMPARE(WindowGeometry::displaySize(QSize(1080, 1920), WindowMode::ShortSide1080, QSize(2560, 1440)), QSize(1080, 1920));
    // 3:4 竖屏
    QCOMPARE(WindowGeometry::displaySize(QSize(768, 1024), WindowMode::ShortSide1080, QSize(2560, 1440)), QSize(1080, 1440));
}

void WindowGeometryTest::shortSide1080BoundarySquareAndAspect()
{
    // 短边取高边界：宽高比 == 1 视为非竖屏（固定高 1080）
    QCOMPARE(WindowGeometry::displaySize(QSize(1000, 1000), WindowMode::ShortSide1080, QSize(2560, 1440)), QSize(1080, 1080));
    // 宽高比略大于 1 → 固定高；略小于 1 → 固定宽
    QCOMPARE(WindowGeometry::displaySize(QSize(1001, 1000), WindowMode::ShortSide1080, QSize(2560, 1440)), QSize(1081, 1080));
    QCOMPARE(WindowGeometry::displaySize(QSize(999, 1000), WindowMode::ShortSide1080, QSize(2560, 1440)), QSize(1080, 1081));
}

void WindowGeometryTest::shortSide1080RoundsOtherSide()
{
    // 竖屏非整数比：1080 / (1000 / 1777) = 1919.16 → 1919
    QCOMPARE(WindowGeometry::displaySize(QSize(1000, 1777), WindowMode::ShortSide1080, QSize(2560, 1440)), QSize(1080, 1919));
    // 横屏非整数比：1080 * (1777 / 1000) = 1919.16 → 1919
    QCOMPARE(WindowGeometry::displaySize(QSize(1777, 1000), WindowMode::ShortSide1080, QSize(2560, 1440)), QSize(1919, 1080));
}

void WindowGeometryTest::shortSide1080IgnoresScreenSize()
{
    QCOMPARE(WindowGeometry::displaySize(QSize(1920, 1080), WindowMode::ShortSide1080, QSize()), QSize(1920, 1080));
    QCOMPARE(WindowGeometry::displaySize(QSize(1920, 1080), WindowMode::ShortSide1080, QSize(800, 600)), QSize(1920, 1080));
}

void WindowGeometryTest::normalModeFitsScreenLandscape()
{
    // 横屏取 min(帧宽, 屏宽/2)，高按比例
    QCOMPARE(WindowGeometry::displaySize(QSize(1920, 1080), WindowMode::Normal, QSize(1920, 1080)), QSize(960, 540));
    QCOMPARE(WindowGeometry::displaySize(QSize(800, 600), WindowMode::Normal, QSize(1920, 1080)), QSize(800, 600));
}

void WindowGeometryTest::normalModeFitsScreenPortrait()
{
    // 竖屏高取 min(帧高, 屏高-200)，宽按比例截断
    QCOMPARE(WindowGeometry::displaySize(QSize(1080, 1920), WindowMode::Normal, QSize(1920, 1080)), QSize(495, 880));
    QCOMPARE(WindowGeometry::displaySize(QSize(720, 1280), WindowMode::Normal, QSize(1920, 1080)), QSize(495, 880));
    QCOMPARE(WindowGeometry::displaySize(QSize(1080, 800), WindowMode::Normal, QSize(1920, 1080)), QSize(960, 711));
}

void WindowGeometryTest::normalModeRejectsInvalidScreenOrFrame()
{
    QCOMPARE(WindowGeometry::displaySize(QSize(1920, 1080), WindowMode::Normal, QSize()), QSize());
    QCOMPARE(WindowGeometry::displaySize(QSize(1920, 1080), WindowMode::Normal, QSize(0, 1080)), QSize());
    QCOMPARE(WindowGeometry::displaySize(QSize(), WindowMode::ShortSide1080, QSize(1920, 1080)), QSize());
    QCOMPARE(WindowGeometry::displaySize(QSize(1920, 0), WindowMode::Normal, QSize(1920, 1080)), QSize());
}

QTEST_APPLESS_MAIN(WindowGeometryTest)
#include "tst_windowgeometry.moc"
