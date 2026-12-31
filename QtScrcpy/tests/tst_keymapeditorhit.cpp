#include <QtTest/QtTest>

#include <QLineF>

#include "keymapeditorhit.h"

namespace {

KeyMapHitAnchor makeAnchor(int nodeIndex, const QPointF &pos, double radiusPx, int order = 0)
{
    KeyMapHitAnchor anchor;
    anchor.nodeIndex = nodeIndex;
    anchor.field = QStringLiteral("pos");
    anchor.subIndex = -1;
    anchor.pos = pos;
    anchor.radiusPx = radiusPx;
    anchor.order = order;
    return anchor;
}

} // namespace

class KeyMapEditorHitTest : public QObject
{
    Q_OBJECT
private slots:
    void smallerRadiusWinsOverLargeCircle();
    void selectedNodeHasPriority();
    void relativeDistanceBreaksTie();
    void laterOrderWinsWhenSameGeometry();
    void boundaryInclusionAndExclusion();
    void nextCandidateCyclesAndWraps();
};

void KeyMapEditorHitTest::smallerRadiusWinsOverLargeCircle()
{
    QVector<KeyMapHitAnchor> anchors;
    anchors.append(makeAnchor(0, QPointF(0.5, 0.5), 80.0, 0)); // 大圆
    anchors.append(makeAnchor(1, QPointF(0.5, 0.5), 20.0, 1)); // 小圆同心
    const QVector<KeyMapHitCandidate> candidates =
        keyMapHitCandidates(QPointF(300, 300), QRect(0, 0, 600, 600), anchors, -2);
    QCOMPARE(candidates.size(), 2);
    QCOMPARE(candidates.at(0).nodeIndex, 1);
    QCOMPARE(candidates.at(1).nodeIndex, 0);
}

void KeyMapEditorHitTest::selectedNodeHasPriority()
{
    QVector<KeyMapHitAnchor> anchors;
    anchors.append(makeAnchor(0, QPointF(0.5, 0.5), 80.0, 0));
    anchors.append(makeAnchor(1, QPointF(0.5, 0.5), 20.0, 1));
    const QVector<KeyMapHitCandidate> candidates =
        keyMapHitCandidates(QPointF(300, 300), QRect(0, 0, 600, 600), anchors, 0);
    QCOMPARE(candidates.at(0).nodeIndex, 0);
    QCOMPARE(candidates.at(1).nodeIndex, 1);

    // -1 只匹配全局锚点，不匹配普通节点；普通节点仍按半径/距离排序
    const QVector<KeyMapHitCandidate> globalSelected =
        keyMapHitCandidates(QPointF(300, 300), QRect(0, 0, 600, 600), anchors, -1);
    QCOMPARE(globalSelected.at(0).nodeIndex, 1);
}

void KeyMapEditorHitTest::relativeDistanceBreaksTie()
{
    // 两个等半径圆部分重叠，点击点离右侧圆心更近
    QVector<KeyMapHitAnchor> anchors;
    anchors.append(makeAnchor(0, QPointF(0.4, 0.5), 90.0, 0));
    anchors.append(makeAnchor(1, QPointF(0.6, 0.5), 90.0, 1));
    const QRect video(0, 0, 600, 600);
    QVector<KeyMapHitCandidate> candidates =
        keyMapHitCandidates(QPointF(320, 300), video, anchors, -2);
    QCOMPARE(candidates.size(), 2);
    QCOMPARE(candidates.at(0).nodeIndex, 1);

    candidates = keyMapHitCandidates(QPointF(280, 300), video, anchors, -2);
    QCOMPARE(candidates.size(), 2);
    QCOMPARE(candidates.at(0).nodeIndex, 0);
}

void KeyMapEditorHitTest::laterOrderWinsWhenSameGeometry()
{
    QVector<KeyMapHitAnchor> anchors;
    anchors.append(makeAnchor(0, QPointF(0.5, 0.5), 30.0, 0));
    anchors.append(makeAnchor(1, QPointF(0.5, 0.5), 30.0, 1));
    const QVector<KeyMapHitCandidate> candidates =
        keyMapHitCandidates(QPointF(300, 300), QRect(0, 0, 600, 600), anchors, -2);
    QCOMPARE(candidates.size(), 2);
    QCOMPARE(candidates.at(0).nodeIndex, 1);
    QCOMPARE(candidates.at(1).nodeIndex, 0);
}

void KeyMapEditorHitTest::boundaryInclusionAndExclusion()
{
    QVector<KeyMapHitAnchor> anchors;
    anchors.append(makeAnchor(0, QPointF(0.5, 0.5), 30.0, 0));
    const QRect video(0, 0, 600, 600);
    QCOMPARE(keyMapHitCandidates(QPointF(330, 300), video, anchors, -2).size(), 1);
    QCOMPARE(keyMapHitCandidates(QPointF(331, 300), video, anchors, -2).size(), 0);
    QCOMPARE(keyMapHitCandidates(QPointF(300, 300), QRect(), anchors, -2).size(), 0);
}

void KeyMapEditorHitTest::nextCandidateCyclesAndWraps()
{
    QVector<KeyMapHitAnchor> anchors;
    anchors.append(makeAnchor(0, QPointF(0.5, 0.5), 80.0, 0));
    anchors.append(makeAnchor(1, QPointF(0.5, 0.5), 40.0, 1));
    anchors.append(makeAnchor(2, QPointF(0.5, 0.5), 20.0, 2));
    const QVector<KeyMapHitCandidate> candidates =
        keyMapHitCandidates(QPointF(300, 300), QRect(0, 0, 600, 600), anchors, -2);
    QVERIFY(candidates.size() == 3);
    const int first = candidates.at(0).anchorIndex;
    const int second = candidates.at(1).anchorIndex;
    const int third = candidates.at(2).anchorIndex;
    QCOMPARE(keyMapNextCandidateAnchorIndex(candidates, first), second);
    QCOMPARE(keyMapNextCandidateAnchorIndex(candidates, second), third);
    QCOMPARE(keyMapNextCandidateAnchorIndex(candidates, third), first);
    QCOMPARE(keyMapNextCandidateAnchorIndex(candidates, 999), first);
    QCOMPARE(keyMapNextCandidateAnchorIndex(QVector<KeyMapHitCandidate>(), first), -1);
}

QTEST_GUILESS_MAIN(KeyMapEditorHitTest)
#include "tst_keymapeditorhit.moc"
