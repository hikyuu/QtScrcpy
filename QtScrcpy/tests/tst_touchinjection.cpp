#include <QtTest/QtTest>

#include <QPointF>
#include <QRect>
#include <QSize>
#include <QVector>

#include "input.h"
#include "touchmanager.h"

namespace
{

struct RecordedTouch
{
    quint64 id;
    AndroidMotioneventAction action;
    QRect position;
    float pressure;
};

class RecordingTouchSink : public TouchSink
{
public:
    void injectTouch(quint64 id,
                     AndroidMotioneventAction action,
                     const QRect &position,
                     float pressure) override
    {
        events.append(RecordedTouch{ id, action, position, pressure });
    }

    QVector<RecordedTouch> events;
};

} // namespace

class TouchInjectionTest : public QObject
{
    Q_OBJECT
private slots:
    void beginEmitsFrameScaledDown();
    void moveAndEndEmitExpectedActions();
    void endInvalidatesHandle();
    void sameKeyRebeginReusesSlot();
    void slotCapRejectsEleventhKey();
    void releaseAllEmitsUpForDownSlots();
    void endActiveReleasesAtLastPosition();
    void invalidHandlesAreNoOps();
};

void TouchInjectionTest::beginEmitsFrameScaledDown()
{
    RecordingTouchSink sink;
    TouchManager manager(&sink);
    manager.updateSize(QSize(1000, 500));

    const TouchManager::TouchHandle h = manager.begin(1000, QPointF(0.25, 0.5));
    QVERIFY(h.valid());
    QCOMPARE(h.key, 1000);
    QCOMPARE(h.id, 0);
    QVERIFY(h.generation != 0);
    QCOMPARE(sink.events.size(), 1);

    const RecordedTouch &down = sink.events.at(0);
    QCOMPARE(down.id, quint64(0));
    QVERIFY(down.action == AMOTION_EVENT_ACTION_DOWN);
    // 相对坐标 × 帧尺寸后按 static_cast<int> 截断
    QVERIFY(down.position == QRect(250, 250, 1000, 500));
    QVERIFY(down.pressure == 1.0f);

    // 非整数坐标沿用原实现的截断语义
    const TouchManager::TouchHandle h2 = manager.begin(1001, QPointF(0.1234, 0.5678));
    QVERIFY(h2.valid());
    QCOMPARE(h2.id, 1);
    QVERIFY(sink.events.at(1).position == QRect(123, 283, 1000, 500));

    // 帧尺寸变化后新事件按新尺寸缩放
    manager.updateSize(QSize(200, 100));
    const TouchManager::TouchHandle h3 = manager.begin(1002, QPointF(0.5, 0.5));
    QVERIFY(h3.valid());
    QVERIFY(sink.events.at(2).position == QRect(100, 50, 200, 100));
}

void TouchInjectionTest::moveAndEndEmitExpectedActions()
{
    RecordingTouchSink sink;
    TouchManager manager(&sink);
    manager.updateSize(QSize(1000, 500));

    const TouchManager::TouchHandle h = manager.begin(1000, QPointF(0.1, 0.2));
    QVERIFY(h.valid());
    QCOMPARE(sink.events.size(), 1);

    manager.move(h, QPointF(0.5, 0.5));
    QCOMPARE(sink.events.size(), 2);
    QCOMPARE(sink.events.at(1).id, quint64(0));
    QVERIFY(sink.events.at(1).action == AMOTION_EVENT_ACTION_MOVE);
    QVERIFY(sink.events.at(1).position == QRect(500, 250, 1000, 500));
    QVERIFY(sink.events.at(1).pressure == 0.0f);

    manager.end(h, QPointF(0.75, 0.25));
    QCOMPARE(sink.events.size(), 3);
    QCOMPARE(sink.events.at(2).id, quint64(0));
    QVERIFY(sink.events.at(2).action == AMOTION_EVENT_ACTION_UP);
    QVERIFY(sink.events.at(2).position == QRect(750, 125, 1000, 500));
    QVERIFY(sink.events.at(2).pressure == 0.0f);

    // end 之后句柄失效，重复 end/move 不产生事件
    manager.move(h, QPointF(0.9, 0.9));
    manager.end(h, QPointF(0.9, 0.9));
    QCOMPARE(sink.events.size(), 3);
    QVERIFY(!manager.isActive(h));
}

void TouchInjectionTest::endInvalidatesHandle()
{
    RecordingTouchSink sink;
    TouchManager manager(&sink);
    manager.updateSize(QSize(100, 100));

    const TouchManager::TouchHandle h = manager.begin(1000, QPointF(0.1, 0.1));
    QVERIFY(h.valid());
    QVERIFY(h.generation != 0);
    QVERIFY(manager.isActive(h));

    const TouchManager::TouchHandle found = manager.handleForKey(1000);
    QVERIFY(found.valid());
    QCOMPARE(found.id, h.id);
    QCOMPARE(found.generation, h.generation);

    manager.end(h, QPointF(0.1, 0.1));
    QCOMPARE(sink.events.size(), 2);
    QVERIFY(!manager.isActive(h));
    QVERIFY(!manager.handleForKey(1000).valid());

    manager.move(h, QPointF(0.2, 0.2));
    manager.end(h, QPointF(0.2, 0.2));
    QVERIFY(!manager.endActive(h));
    QCOMPARE(sink.events.size(), 2);
}

void TouchInjectionTest::sameKeyRebeginReusesSlot()
{
    RecordingTouchSink sink;
    TouchManager manager(&sink);
    manager.updateSize(QSize(1000, 1000));

    const TouchManager::TouchHandle first = manager.begin(1000, QPointF(0.1, 0.1));
    QVERIFY(first.valid());
    manager.move(first, QPointF(0.2, 0.2));

    // 同一 key 未抬起再次 begin：复用同一槽位，先补发旧位置 UP 再发新位置 DOWN
    const TouchManager::TouchHandle second = manager.begin(1000, QPointF(0.3, 0.3));
    QVERIFY(second.valid());
    QCOMPARE(second.id, first.id);
    QVERIFY(second.generation > first.generation);
    QVERIFY(!manager.isActive(first));
    QVERIFY(manager.isActive(second));

    QCOMPARE(sink.events.size(), 4);
    QVERIFY(sink.events.at(0).action == AMOTION_EVENT_ACTION_DOWN);
    QVERIFY(sink.events.at(0).position == QRect(100, 100, 1000, 1000));
    QVERIFY(sink.events.at(1).action == AMOTION_EVENT_ACTION_MOVE);
    QVERIFY(sink.events.at(2).action == AMOTION_EVENT_ACTION_UP);
    QVERIFY(sink.events.at(2).position == QRect(200, 200, 1000, 1000));
    QVERIFY(sink.events.at(3).action == AMOTION_EVENT_ACTION_DOWN);
    QVERIFY(sink.events.at(3).position == QRect(300, 300, 1000, 1000));
    QVERIFY(sink.events.at(3).pressure == 1.0f);
}

void TouchInjectionTest::slotCapRejectsEleventhKey()
{
    RecordingTouchSink sink;
    TouchManager manager(&sink);
    manager.updateSize(QSize(1000, 1000));

    QVector<TouchManager::TouchHandle> handles;
    for (int i = 0; i < TouchManager::MAX_TOUCH_POINTS; ++i) {
        const TouchManager::TouchHandle h = manager.begin(1000 + i, QPointF(0.5, 0.5));
        QVERIFY(h.valid());
        QCOMPARE(h.id, i);
        handles.append(h);
    }
    QCOMPARE(sink.events.size(), TouchManager::MAX_TOUCH_POINTS);

    const TouchManager::TouchHandle overflow = manager.begin(2000, QPointF(0.5, 0.5));
    QVERIFY(!overflow.valid());
    QCOMPARE(overflow.id, -1);
    QCOMPARE(overflow.generation, quint64(0));
    QCOMPARE(sink.events.size(), TouchManager::MAX_TOUCH_POINTS);
    manager.move(overflow, QPointF(0.1, 0.1));
    manager.end(overflow, QPointF(0.1, 0.1));
    QCOMPARE(sink.events.size(), TouchManager::MAX_TOUCH_POINTS);

    // 释放一个槽位后新 key 可复用该 index
    manager.end(handles.at(0), QPointF(0.5, 0.5));
    const TouchManager::TouchHandle reuse = manager.begin(2000, QPointF(0.4, 0.4));
    QVERIFY(reuse.valid());
    QCOMPARE(reuse.id, 0);
}

void TouchInjectionTest::releaseAllEmitsUpForDownSlots()
{
    RecordingTouchSink sink;
    TouchManager manager(&sink);
    manager.updateSize(QSize(1000, 1000));

    const TouchManager::TouchHandle a = manager.begin(1000, QPointF(0.1, 0.1));
    manager.move(a, QPointF(0.2, 0.2));
    const TouchManager::TouchHandle b = manager.begin(1001, QPointF(0.3, 0.3));
    QVERIFY(a.valid());
    QVERIFY(b.valid());
    QCOMPARE(sink.events.size(), 3); // DOWN a, MOVE a, DOWN b

    manager.releaseAll();

    // 按下中的槽位按槽位顺序补发 UP，位置取最后位置
    QCOMPARE(sink.events.size(), 5);
    QVERIFY(sink.events.at(3).action == AMOTION_EVENT_ACTION_UP);
    QCOMPARE(sink.events.at(3).id, quint64(0));
    QVERIFY(sink.events.at(3).position == QRect(200, 200, 1000, 1000));
    QVERIFY(sink.events.at(4).action == AMOTION_EVENT_ACTION_UP);
    QCOMPARE(sink.events.at(4).id, quint64(1));
    QVERIFY(sink.events.at(4).position == QRect(300, 300, 1000, 1000));

    QVERIFY(!manager.isActive(a));
    QVERIFY(!manager.isActive(b));
    manager.move(a, QPointF(0.5, 0.5));
    manager.end(a, QPointF(0.5, 0.5));
    manager.releaseAll();
    QCOMPARE(sink.events.size(), 5);
}

void TouchInjectionTest::endActiveReleasesAtLastPosition()
{
    RecordingTouchSink sink;
    TouchManager manager(&sink);
    manager.updateSize(QSize(1000, 1000));

    const TouchManager::TouchHandle h = manager.begin(1000, QPointF(0.1, 0.1));
    manager.move(h, QPointF(0.6, 0.7));
    QCOMPARE(sink.events.size(), 2);

    QVERIFY(manager.endActive(h));
    QCOMPARE(sink.events.size(), 3);
    QVERIFY(sink.events.at(2).action == AMOTION_EVENT_ACTION_UP);
    QCOMPARE(sink.events.at(2).id, quint64(0));
    QVERIFY(sink.events.at(2).position == QRect(600, 700, 1000, 1000));

    QVERIFY(!manager.isActive(h));
    QVERIFY(!manager.endActive(h));
    QCOMPARE(sink.events.size(), 3);
}

void TouchInjectionTest::invalidHandlesAreNoOps()
{
    RecordingTouchSink sink;
    TouchManager manager(&sink);
    manager.updateSize(QSize(1000, 1000));

    const TouchManager::TouchHandle invalid;
    QVERIFY(!invalid.valid());
    QVERIFY(!manager.isActive(invalid));
    manager.move(invalid, QPointF(0.5, 0.5));
    manager.end(invalid, QPointF(0.5, 0.5));
    QVERIFY(!manager.endActive(invalid));
    QCOMPARE(sink.events.size(), 0);

    QVERIFY(!manager.handleForKey(1000).valid());
    QVERIFY(!manager.handleForKey(0).valid());
    QVERIFY(!manager.handleForKey(Qt::Key_unknown).valid());
}

QTEST_GUILESS_MAIN(TouchInjectionTest)
#include "tst_touchinjection.moc"
