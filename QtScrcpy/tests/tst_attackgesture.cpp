#include <QtTest/QtTest>

#include <QPointF>
#include <QRect>
#include <QSize>
#include <QVector>

#include <functional>

#include "attackgesture.h"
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

// 确定性假时钟：按 (time, seq) 顺序触发 AttackGesture 注入的调度回调
class FakeScheduler
{
public:
    struct Event
    {
        int time = 0;
        quint64 seq = 0;
        std::function<void()> fn;
    };

    AttackGesture::Scheduler scheduler()
    {
        return [this](int ms, std::function<void()> fn) {
            Event event;
            event.time = m_now + ms;
            event.seq = ++m_seq;
            event.fn = fn;
            m_events.append(event);
        };
    }

    int pending() const { return m_events.size(); }

    bool runNext()
    {
        const int best = pickNext(-1);
        if (best < 0) {
            return false;
        }
        const Event event = m_events.takeAt(best);
        m_now = event.time;
        event.fn();
        return true;
    }

    void advanceBy(int ms)
    {
        const int target = m_now + ms;
        while (true) {
            const int best = pickNext(target);
            if (best < 0) {
                break;
            }
            const Event event = m_events.takeAt(best);
            m_now = event.time;
            event.fn();
        }
        m_now = target;
    }

private:
    int pickNext(int maxTime) const
    {
        int best = -1;
        for (int i = 0; i < m_events.size(); ++i) {
            const Event &candidate = m_events.at(i);
            if (maxTime >= 0 && candidate.time > maxTime) {
                continue;
            }
            if (best < 0) {
                best = i;
                continue;
            }
            const Event &current = m_events.at(best);
            if (candidate.time < current.time || (candidate.time == current.time && candidate.seq < current.seq)) {
                best = i;
            }
        }
        return best;
    }

    QVector<Event> m_events;
    int m_now = 0;
    quint64 m_seq = 0;
};

int minRandom(int minInclusive, int maxExclusive)
{
    Q_UNUSED(maxExclusive);
    return minInclusive;
}

AttackGesture::AttackSettings makeSettings()
{
    AttackGesture::AttackSettings settings;
    settings.attackPos = QPointF(0.2, 0.3);
    settings.minionPos = QPointF(0.4, 0.5);
    settings.towerPos = QPointF(0.6, 0.7);
    settings.rate = 10;
    return settings;
}

} // namespace

class AttackGestureTest : public QObject
{
    Q_OBJECT
private slots:
    void burstClickEmitsDownUpPairsAndStops();
    void burstRestartInvalidatesOldToken();
    void cancelAllReleasesTouchesAndInvalidatesTokens();
    void mobaAttackPressReleaseCompletesPair();
    void directionDragEmitsDownMoveUp();
    void modifierSwitchesAttackTarget();
    void directionWhileAttackHeldRestoresLoop();
    void pauseTokensPauseAndResumeBurst();
    void cancelAllResetsAttackAndPause();
};

void AttackGestureTest::burstClickEmitsDownUpPairsAndStops()
{
    RecordingTouchSink sink;
    TouchManager manager(&sink);
    manager.updateSize(QSize(1000, 1000));
    FakeScheduler clock;
    AttackGesture gesture(&manager, clock.scheduler(), minRandom);

    gesture.startBurst(100, QPointF(0.25, 0.5), 10.0);
    QVERIFY(gesture.pending());
    QCOMPARE(sink.events.size(), 1);
    QVERIFY(sink.events.at(0).action == AMOTION_EVENT_ACTION_DOWN);
    QCOMPARE(sink.events.at(0).id, quint64(0));
    QVERIFY(sink.events.at(0).position == QRect(250, 500, 1000, 1000));
    QVERIFY(sink.events.at(0).pressure == 1.0f);
    QCOMPARE(clock.pending(), 1);

    // delay = minRandom(10, 20) = 10 -> 本轮收尾 UP，并排下一次点击（nextClick = 100 - 10 = 90）
    clock.advanceBy(10);
    QCOMPARE(sink.events.size(), 2);
    QVERIFY(sink.events.at(1).action == AMOTION_EVENT_ACTION_UP);
    QCOMPARE(sink.events.at(1).id, quint64(0));
    QVERIFY(sink.events.at(1).pressure == 0.0f);
    QVERIFY(!manager.handleForKey(100).valid());
    QCOMPARE(clock.pending(), 1);

    clock.advanceBy(90);
    QCOMPARE(sink.events.size(), 3);
    QVERIFY(sink.events.at(2).action == AMOTION_EVENT_ACTION_DOWN);
    QCOMPARE(sink.events.at(2).id, quint64(0));
    QVERIFY(sink.events.at(2).position == QRect(250, 500, 1000, 1000));

    // 松开后已触发的定时器仍需收尾本次 DOWN，且不再续排
    gesture.stopBurst(100);
    clock.advanceBy(10);
    QCOMPARE(sink.events.size(), 4);
    QVERIFY(sink.events.at(3).action == AMOTION_EVENT_ACTION_UP);
    QVERIFY(!manager.handleForKey(100).valid());

    clock.advanceBy(5000);
    QCOMPARE(sink.events.size(), 4);
    QCOMPARE(clock.pending(), 0);
    QVERIFY(!gesture.pending());
}

void AttackGestureTest::burstRestartInvalidatesOldToken()
{
    RecordingTouchSink sink;
    TouchManager manager(&sink);
    manager.updateSize(QSize(1000, 1000));
    FakeScheduler clock;
    AttackGesture gesture(&manager, clock.scheduler(), minRandom);

    gesture.startBurst(100, QPointF(0.2, 0.2), 10.0);
    QCOMPARE(sink.events.size(), 1);

    // 同一 key 重启：新 token + TouchManager 先补发旧位置 UP 再发新位置 DOWN
    gesture.startBurst(100, QPointF(0.8, 0.8), 10.0);
    QCOMPARE(sink.events.size(), 3);
    QVERIFY(sink.events.at(1).action == AMOTION_EVENT_ACTION_UP);
    QVERIFY(sink.events.at(1).position == QRect(200, 200, 1000, 1000));
    QVERIFY(sink.events.at(2).action == AMOTION_EVENT_ACTION_DOWN);
    QVERIFY(sink.events.at(2).position == QRect(800, 800, 1000, 1000));
    QCOMPARE(clock.pending(), 2);

    // 旧回调先到期：token 已失效，不得结束新触摸、不得续排
    QVERIFY(clock.runNext());
    QCOMPARE(sink.events.size(), 3);
    QVERIFY(manager.handleForKey(100).valid());
    QCOMPARE(clock.pending(), 1);

    // 新回调到期：结束新触摸并按新 token 续排下一次
    QVERIFY(clock.runNext());
    QCOMPARE(sink.events.size(), 4);
    QVERIFY(sink.events.at(3).action == AMOTION_EVENT_ACTION_UP);
    QVERIFY(!manager.handleForKey(100).valid());
    QCOMPARE(clock.pending(), 1);

    gesture.stopBurst(100);
    clock.advanceBy(5000);
    QCOMPARE(sink.events.size(), 4);
}

void AttackGestureTest::cancelAllReleasesTouchesAndInvalidatesTokens()
{
    RecordingTouchSink sink;
    TouchManager manager(&sink);
    manager.updateSize(QSize(1000, 1000));
    FakeScheduler clock;
    AttackGesture gesture(&manager, clock.scheduler(), minRandom);

    gesture.startBurst(100, QPointF(0.2, 0.2), 10.0);
    gesture.startBurst(200, QPointF(0.6, 0.6), 10.0);
    QCOMPARE(sink.events.size(), 2);

    gesture.cancelAll();
    // 所有活动连点触摸都先补发 UP，再失效句柄/token
    QCOMPARE(sink.events.size(), 4);
    QVERIFY(sink.events.at(2).action == AMOTION_EVENT_ACTION_UP);
    QCOMPARE(sink.events.at(2).id, quint64(0));
    QVERIFY(sink.events.at(3).action == AMOTION_EVENT_ACTION_UP);
    QCOMPARE(sink.events.at(3).id, quint64(1));
    QVERIFY(!manager.handleForKey(100).valid());
    QVERIFY(!manager.handleForKey(200).valid());
    QVERIFY(!gesture.pending());
    QCOMPARE(clock.pending(), 2); // 旧回调仍留在时钟里，但必须全部失效

    clock.advanceBy(5000);
    QCOMPARE(sink.events.size(), 4);
    QCOMPARE(clock.pending(), 0);

    // 取消后可重新开始，新一轮 token 正常生效
    gesture.startBurst(100, QPointF(0.3, 0.3), 10.0);
    QCOMPARE(sink.events.size(), 5);
    QVERIFY(sink.events.at(4).action == AMOTION_EVENT_ACTION_DOWN);
    clock.advanceBy(10);
    QCOMPARE(sink.events.size(), 6);
    QVERIFY(sink.events.at(5).action == AMOTION_EVENT_ACTION_UP);
}

void AttackGestureTest::mobaAttackPressReleaseCompletesPair()
{
    RecordingTouchSink sink;
    TouchManager manager(&sink);
    manager.updateSize(QSize(1000, 1000));
    FakeScheduler clock;
    AttackGesture gesture(&manager, clock.scheduler(), minRandom);

    gesture.pressAttack(77, makeSettings(), false, false);
    QVERIFY(gesture.attackActive());
    QCOMPARE(sink.events.size(), 1);
    QVERIFY(sink.events.at(0).action == AMOTION_EVENT_ACTION_DOWN);
    QVERIFY(sink.events.at(0).position == QRect(200, 300, 1000, 1000));

    // 循环模式 release 只停止调度，UP 由已触发的定时器收尾
    gesture.release(77);
    QVERIFY(!gesture.attackActive());
    QCOMPARE(sink.events.size(), 1);

    clock.advanceBy(10);
    QCOMPARE(sink.events.size(), 2);
    QVERIFY(sink.events.at(1).action == AMOTION_EVENT_ACTION_UP);
    QCOMPARE(sink.events.at(1).id, quint64(0));
    QVERIFY(sink.events.at(1).pressure == 0.0f);
    QVERIFY(!manager.handleForKey(77).valid());

    clock.advanceBy(5000);
    QCOMPARE(sink.events.size(), 2);
    QVERIFY(!gesture.pending());
}

void AttackGestureTest::directionDragEmitsDownMoveUp()
{
    RecordingTouchSink sink;
    TouchManager manager(&sink);
    manager.updateSize(QSize(1000, 1000));
    FakeScheduler clock;
    AttackGesture gesture(&manager, clock.scheduler(), minRandom);

    const QSize showSize(1000, 1000);
    QVERIFY(gesture.pressDirection(32, QPointF(0.2, 0.3), 1.5));
    QVERIFY(gesture.attackActive());
    QVERIFY(gesture.directionDragging());
    QCOMPARE(sink.events.size(), 1);
    QVERIFY(sink.events.at(0).action == AMOTION_EVENT_ACTION_DOWN);
    QVERIFY(sink.events.at(0).position == QRect(200, 300, 1000, 1000));

    gesture.moveAttack(QPointF(750, 500), showSize, QPointF(0.5, 0.5));
    const QPointF expectedEnd =
        QPointF(0.2, 0.3) + AttackGesture::calcPerspectiveSkillDistance(QPointF(0.75, 0.5), QPointF(0.5, 0.5), 1.5);
    QCOMPARE(sink.events.size(), 2);
    QVERIFY(sink.events.at(1).action == AMOTION_EVENT_ACTION_MOVE);
    QVERIFY(sink.events.at(1).position
            == QRect(static_cast<int>(expectedEnd.x() * 1000), static_cast<int>(expectedEnd.y() * 1000), 1000, 1000));
    QVERIFY(sink.events.at(1).pressure == 0.0f);

    gesture.release(32);
    QVERIFY(!gesture.attackActive());
    QVERIFY(!gesture.directionDragging());
    QCOMPARE(sink.events.size(), 3);
    QVERIFY(sink.events.at(2).action == AMOTION_EVENT_ACTION_UP);
    QVERIFY(sink.events.at(2).position == sink.events.at(1).position);
    QVERIFY(!manager.handleForKey(32).valid());
}

void AttackGestureTest::modifierSwitchesAttackTarget()
{
    RecordingTouchSink sink;
    TouchManager manager(&sink);
    manager.updateSize(QSize(1000, 1000));
    FakeScheduler clock;
    AttackGesture gesture(&manager, clock.scheduler(), minRandom);

    gesture.pressAttack(77, makeSettings(), false, false);
    QCOMPARE(sink.events.size(), 1);
    clock.advanceBy(10);
    QCOMPARE(sink.events.size(), 2);
    QVERIFY(sink.events.at(1).action == AMOTION_EVENT_ACTION_UP);

    // Shift 按下：切换到小兵坐标，重启循环并立即按下新触摸
    QVERIFY(gesture.setShiftHeld(true));
    QCOMPARE(sink.events.size(), 3);
    QVERIFY(sink.events.at(2).action == AMOTION_EVENT_ACTION_DOWN);
    QVERIFY(sink.events.at(2).position == QRect(400, 500, 1000, 1000));

    // 同目标（Shift 优先于 Alt）不重启循环
    QVERIFY(gesture.setAltHeld(true));
    QCOMPARE(sink.events.size(), 3);

    // 松开 Shift（Alt 仍按住）：结束小兵触摸并切换到拆塔坐标
    QVERIFY(gesture.setShiftHeld(false));
    QCOMPARE(sink.events.size(), 5);
    QVERIFY(sink.events.at(3).action == AMOTION_EVENT_ACTION_UP);
    QVERIFY(sink.events.at(3).position == QRect(400, 500, 1000, 1000));
    QVERIFY(sink.events.at(4).action == AMOTION_EVENT_ACTION_DOWN);
    QVERIFY(sink.events.at(4).position == QRect(600, 700, 1000, 1000));

    gesture.release(77);
    clock.advanceBy(5000);
    QVERIFY(!gesture.attackActive());
    QVERIFY(!gesture.pending());
}

void AttackGestureTest::directionWhileAttackHeldRestoresLoop()
{
    RecordingTouchSink sink;
    TouchManager manager(&sink);
    manager.updateSize(QSize(1000, 1000));
    FakeScheduler clock;
    AttackGesture gesture(&manager, clock.scheduler(), minRandom);

    gesture.pressAttack(77, makeSettings(), false, false);
    QCOMPARE(sink.events.size(), 1); // DOWN 普攻

    // 方位键按下：先结束旧普攻触摸，再以 attackPos 开始方位拖动
    QVERIFY(gesture.pressDirection(32, QPointF(0.2, 0.3), 1.5));
    QCOMPARE(sink.events.size(), 3);
    QVERIFY(sink.events.at(1).action == AMOTION_EVENT_ACTION_UP);
    QVERIFY(sink.events.at(1).position == QRect(200, 300, 1000, 1000));
    QVERIFY(sink.events.at(2).action == AMOTION_EVENT_ACTION_DOWN);

    // 方位键松开：普攻键仍按住 → 恢复对应坐标的循环点击
    gesture.release(32);
    QVERIFY(gesture.attackActive());
    QVERIFY(!gesture.directionDragging());
    QCOMPARE(sink.events.size(), 5);
    QVERIFY(sink.events.at(3).action == AMOTION_EVENT_ACTION_UP);
    QVERIFY(sink.events.at(4).action == AMOTION_EVENT_ACTION_DOWN);
    QVERIFY(sink.events.at(4).position == QRect(200, 300, 1000, 1000));

    gesture.release(77);
    clock.advanceBy(5000);
    QVERIFY(sink.events.last().action == AMOTION_EVENT_ACTION_UP);
}

void AttackGestureTest::pauseTokensPauseAndResumeBurst()
{
    RecordingTouchSink sink;
    TouchManager manager(&sink);
    manager.updateSize(QSize(1000, 1000));
    FakeScheduler clock;
    AttackGesture gesture(&manager, clock.scheduler(), minRandom);

    gesture.startBurst(100, QPointF(0.2, 0.2), 10.0);
    QCOMPARE(sink.events.size(), 1); // DOWN

    // 开始技能交互：暂停连点并立即抬起当前活动触摸
    const quint64 token = gesture.beginSkillInteraction(50);
    QVERIFY(gesture.paused());
    QCOMPARE(sink.events.size(), 2);
    QVERIFY(sink.events.at(1).action == AMOTION_EVENT_ACTION_UP);
    QVERIFY(!manager.handleForKey(100).valid());

    // 暂停期间循环继续调度但不发 DOWN
    clock.advanceBy(10); // 收尾旧回调 -> 排下一次点击（t=100）
    clock.advanceBy(90); // t=100：cycleClick 被暂停，不 begin，只排下一轮（t=110）
    QCOMPARE(sink.events.size(), 2);
    QVERIFY(gesture.paused());

    // 错误 token 不能解除暂停
    gesture.endSkillInteraction(50, token + 999);
    QVERIFY(gesture.paused());
    gesture.endSkillInteraction(50, token);
    QVERIFY(!gesture.paused());

    // t=110 收尾空触摸并排到 t=200，t=200 恢复 DOWN
    clock.advanceBy(10);
    QCOMPARE(sink.events.size(), 2);
    clock.advanceBy(90);
    QCOMPARE(sink.events.size(), 3);
    QVERIFY(sink.events.at(2).action == AMOTION_EVENT_ACTION_DOWN);
    QVERIFY(sink.events.at(2).position == QRect(200, 200, 1000, 1000));

    gesture.stopBurst(100);
    clock.advanceBy(10);
    QCOMPARE(sink.events.size(), 4);
    QVERIFY(sink.events.at(3).action == AMOTION_EVENT_ACTION_UP);

    // 点击交互令牌与 skillActive 同样纳入暂停语义
    gesture.beginClickInteraction(60);
    QVERIFY(gesture.paused());
    gesture.endClickInteraction(60);
    QVERIFY(!gesture.paused());

    gesture.setSkillActive(true);
    QVERIFY(gesture.skillActive());
    QVERIFY(gesture.paused());
    gesture.clearSkillInteraction(999);
    QVERIFY(!gesture.skillActive());
    QVERIFY(!gesture.paused());
}

void AttackGestureTest::cancelAllResetsAttackAndPause()
{
    RecordingTouchSink sink;
    TouchManager manager(&sink);
    manager.updateSize(QSize(1000, 1000));
    FakeScheduler clock;
    AttackGesture gesture(&manager, clock.scheduler(), minRandom);

    gesture.pressAttack(77, makeSettings(), true, false); // Shift -> 小兵目标
    QVERIFY(gesture.attackActive());
    QCOMPARE(sink.events.size(), 1);

    // 开始点击交互：暂停并立即抬起当前连点触摸
    gesture.setSkillActive(true);
    gesture.beginClickInteraction(60);
    QVERIFY(gesture.paused());
    QCOMPARE(sink.events.size(), 2);
    QVERIFY(sink.events.at(1).action == AMOTION_EVENT_ACTION_UP);
    QVERIFY(sink.events.at(1).position == QRect(400, 500, 1000, 1000));

    gesture.cancelAll();
    QVERIFY(!gesture.attackActive());
    QVERIFY(!gesture.paused());
    QVERIFY(!gesture.skillActive());
    QVERIFY(!gesture.pending());
    QCOMPARE(sink.events.size(), 2);
    QVERIFY(!manager.handleForKey(77).valid());

    // 按住/修饰键状态已清空：修饰键不再被吞，旧 key 的 release 无副作用
    QVERIFY(!gesture.setShiftHeld(false));
    gesture.release(77);
    clock.advanceBy(5000);
    QCOMPARE(sink.events.size(), 2);
}

QTEST_GUILESS_MAIN(AttackGestureTest)
#include "tst_attackgesture.moc"
