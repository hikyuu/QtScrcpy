#include "keymapeditorcanvas.h"

#include <QAction>
#include <QEvent>
#include <QKeyEvent>
#include <QKeySequence>
#include <QLineF>
#include <QMenu>
#include <QMetaEnum>
#include <QMouseEvent>
#include <QPainter>
#include <QSet>

#include "keymapdocument.h"
#include "keymapeditorhit.h"
#include "keymapeditorsession.h"
#include "keymapoverlaycolors.h"
#include "keymaprenderer.h"

namespace {
const double kDragStartThreshold = 3.0;

KeyMap::KeyMapType keyMapTypeFromName(const QString &name)
{
    const QMetaEnum typeEnum = QMetaEnum::fromType<KeyMap::KeyMapType>();
    return static_cast<KeyMap::KeyMapType>(typeEnum.keyToValue(name.toLatin1().constData()));
}
}

KeyMapEditorCanvas::KeyMapEditorCanvas(KeyMapEditorSession *session, QWidget *parent)
    : QWidget(parent)
    , m_session(session)
{
    setObjectName(QStringLiteral("KeyMapEditorCanvas"));
    setFocusPolicy(Qt::StrongFocus);
    setMouseTracking(true);

    connect(m_session, &KeyMapEditorSession::selectionChanged, this, [this](int) { update(); });
    connect(m_session, &KeyMapEditorSession::structureChanged, this, [this]() { update(); });
    connect(m_session, &KeyMapEditorSession::nodeChanged, this, [this](bool) { update(); });
    connect(m_session, &KeyMapEditorSession::parseChanged, this, [this]() { update(); });
}

void KeyMapEditorCanvas::setVideoRect(const QRect &rect)
{
    m_videoRect = rect;
    update();
}

QVector<KeyMapEditorHandle> KeyMapEditorCanvas::hitTestAnchors(const QPointF &widgetPos) const
{
    const KeyMapDocument &doc = m_session->doc();
    const QVector<KeyMapEditorHandle> handles = KeyMapEditorHandles::collectAll(doc);
    const QSize videoSize = m_videoRect.size();
    QVector<KeyMapHitAnchor> anchors;
    anchors.reserve(handles.size());
    for (int i = 0; i < handles.size(); ++i) {
        KeyMapHitAnchor anchor;
        anchor.nodeIndex = handles.at(i).nodeIndex;
        anchor.field = handles.at(i).field;
        anchor.subIndex = handles.at(i).subIndex;
        anchor.pos = handles.at(i).pos;
        anchor.radiusPx = KeyMapEditorHandles::radiusPx(doc, handles.at(i), videoSize);
        anchor.order = i;
        anchors.append(anchor);
    }

    const QVector<KeyMapHitCandidate> candidates =
        keyMapHitCandidates(widgetPos, m_videoRect, anchors, m_session->selectedIndex());
    QVector<KeyMapEditorHandle> ordered;
    QSet<int> seenNodes;
    for (int i = 0; i < candidates.size(); ++i) {
        const int anchorIndex = candidates.at(i).anchorIndex;
        if (anchorIndex < 0 || anchorIndex >= handles.size()) {
            continue;
        }
        const int nodeIndex = handles.at(anchorIndex).nodeIndex;
        if (seenNodes.contains(nodeIndex)) {
            continue;
        }
        seenNodes.insert(nodeIndex);
        ordered.append(handles.at(anchorIndex));
    }
    return ordered;
}

void KeyMapEditorCanvas::updateHoverState(const QPointF &widgetPos)
{
    bool has = false;
    KeyMapEditorHandle first;
    int count = 0;
    if (!m_dragging && !m_pressed && m_videoRect.contains(widgetPos.toPoint())) {
        const QVector<KeyMapEditorHandle> ordered = hitTestAnchors(widgetPos);
        if (!ordered.isEmpty()) {
            has = true;
            first = ordered.first();
            count = ordered.size();
        }
    }
    bool changed = has != m_hasHover || count != m_hoverCount;
    if (!changed && has) {
        changed = first.nodeIndex != m_hoverHandle.nodeIndex || first.field != m_hoverHandle.field
                  || first.subIndex != m_hoverHandle.subIndex;
    }
    if (changed) {
        m_hasHover = has;
        m_hoverCount = count;
        if (has) {
            m_hoverHandle = first;
        }
        update();
    }
}

void KeyMapEditorCanvas::clearHoverState()
{
    if (m_hasHover || m_hoverCount != 0) {
        m_hasHover = false;
        m_hoverCount = 0;
        update();
    }
}

const KeyMap::KeyMapNode *KeyMapEditorCanvas::selectedTopNode() const
{
    const KeyMapDocument &doc = m_session->doc();
    const int selected = m_session->selectedIndex();
    const KeyMap::ParseResult &parseResult = m_session->parseResult();
    if (selected < 0 || selected >= doc.nodeCount() || !parseResult.ok) {
        return nullptr;
    }
    const QString typeName = doc.node(selected).value(QStringLiteral("type")).toString();
    const KeyMap::KeyMapType type = keyMapTypeFromName(typeName);
    if (type == KeyMap::KMT_INVALID || type == KeyMap::KMT_MOUSE_MOVE) {
        return nullptr;
    }
    // KeyMap 解析时按 JSON 顺序收集同类型节点；若该类型全部校验通过，可按同类型序号定位节点
    int ordinal = 0;
    int total = 0;
    const int count = doc.nodeCount();
    for (int i = 0; i < count; ++i) {
        if (doc.node(i).value(QStringLiteral("type")).toString() == typeName) {
            if (i < selected) {
                ++ordinal;
            }
            ++total;
        }
    }
    const QVector<const KeyMap::KeyMapNode *> list = parseResult.keyMap.nodesOfType(type);
    if (list.size() != total || ordinal < 0 || ordinal >= list.size()) {
        return nullptr;
    }
    return list.at(ordinal);
}

void KeyMapEditorCanvas::paintEvent(QPaintEvent *event)
{
    Q_UNUSED(event)
    QPainter painter(this);
    if (m_videoRect.isEmpty()) {
        return;
    }
    const KeyMapDocument &doc = m_session->doc();
    const KeyMap::ParseResult &parseResult = m_session->parseResult();
    painter.fillRect(m_videoRect, KeyMapOverlayColors::ink(70));

    painter.save();
    painter.setClipRect(m_videoRect);
    painter.translate(m_videoRect.topLeft());
    const QSize videoSize = m_videoRect.size();
    const KeyMapRenderer::RenderOptions renderOptions{ true };
    if (m_dragPreviewActive) {
        // 拖拽中：其余节点用不含选中节点的底图，选中节点用原地更新位置的预览层，
        // 避免每次鼠标移动都整份 parse + 写日志，保证绘制与选中圈同步刷新
        if (m_dragBaseResult.ok) {
            KeyMapRenderer::paint(painter, videoSize, m_dragBaseResult.keyMap, renderOptions);
        }
        if (m_dragNode >= 0 && m_dragNodeResult.ok) {
            KeyMapRenderer::paint(painter, videoSize, m_dragNodeResult.keyMap, renderOptions);
        }
        if (m_dragNode == -1) {
            QPointF pos;
            if (KeyMapEditorHandles::position(doc, -1, m_dragField, -1, &pos)) {
                const QPointF center(pos.x() * videoSize.width(), pos.y() * videoSize.height());
                const int radius = qMax(6, qRound(0.018 * qMin(videoSize.width(), videoSize.height())));
                painter.setPen(QPen(KeyMapOverlayColors::steel(255), 2));
                painter.setBrush(QBrush(KeyMapOverlayColors::ink(150)));
                painter.drawEllipse(center, radius, radius);
                painter.setPen(QPen(KeyMapOverlayColors::steel(235)));
                painter.setBrush(Qt::NoBrush);
                painter.drawText(QRect(qRound(center.x()) - 60, qRound(center.y()) + radius + 2, 120, 20),
                                 Qt::AlignCenter, QStringLiteral("视角起点"));
            }
        }
    } else if (parseResult.ok) {
        const KeyMap::KeyMapNode *topNode = selectedTopNode();
        if (topNode) {
            KeyMapRenderer::paintWithTopNode(painter, videoSize, parseResult.keyMap, topNode, renderOptions);
        } else {
            KeyMapRenderer::paint(painter, videoSize, parseResult.keyMap, renderOptions);
        }
    }
    painter.restore();

    painter.save();
    painter.setRenderHint(QPainter::Antialiasing);
    // 选中态高亮直接贴合节点自身的可点击区域，不再叠画同心小圆点
    if (m_session->selectedIndex() >= -1) {
        const QVector<KeyMapEditorHandle> selectedHandles = KeyMapEditorHandles::collect(doc, m_session->selectedIndex());
        const QSize currentVideoSize = m_videoRect.size();
        for (int i = 0; i < selectedHandles.size(); ++i) {
            const KeyMapEditorHandle &h = selectedHandles.at(i);
            const QPointF p = m_videoRect.topLeft()
                              + QPointF(h.pos.x() * m_videoRect.width(), h.pos.y() * m_videoRect.height());
            const double radius = KeyMapEditorHandles::radiusPx(doc, h, currentVideoSize) + 1.0;
            painter.setPen(QPen(KeyMapOverlayColors::selection(255), 3));
            painter.setBrush(QBrush(KeyMapOverlayColors::selection(40)));
            painter.drawEllipse(p, radius, radius);
        }
    }
    painter.restore();

    // 悬停预览：高亮当前第一候选，重叠时显示候选数量徽标
    if (m_hasHover && !m_dragging && !m_pressed) {
        const QPointF hoverPoint = m_videoRect.topLeft()
                                   + QPointF(m_hoverHandle.pos.x() * m_videoRect.width(),
                                             m_hoverHandle.pos.y() * m_videoRect.height());
        const double hoverRadius = KeyMapEditorHandles::radiusPx(doc, m_hoverHandle, m_videoRect.size()) + 2.0;
        painter.save();
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setPen(QPen(KeyMapOverlayColors::hover(230), 2));
        painter.setBrush(Qt::NoBrush);
        painter.drawEllipse(hoverPoint, hoverRadius, hoverRadius);
        if (m_hoverCount > 1) {
            const QPointF badgeCenter(hoverPoint.x() + hoverRadius * 0.72, hoverPoint.y() - hoverRadius * 0.72);
            painter.setPen(QPen(KeyMapOverlayColors::ink(255), 1));
            painter.setBrush(QBrush(KeyMapOverlayColors::selection(245)));
            painter.drawEllipse(badgeCenter, 11, 11);
            painter.setPen(QPen(KeyMapOverlayColors::ink(255)));
            painter.drawText(QRect(qRound(badgeCenter.x()) - 11, qRound(badgeCenter.y()) - 11, 22, 22),
                             Qt::AlignCenter, QString::number(m_hoverCount));
        }
        painter.restore();
    }

    // 顶部提示
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing);
    painter.setPen(QPen(KeyMapOverlayColors::brass(100), 1));
    painter.setBrush(QBrush(KeyMapOverlayColors::ink(205)));
    const QRect hintRect(m_videoRect.left() + 8, m_videoRect.top() + 8, 460, 26);
    painter.drawRoundedRect(hintRect, 6, 6);
    painter.setPen(QPen(KeyMapOverlayColors::text(240)));
    painter.drawText(hintRect.adjusted(10, 0, -10, 0), Qt::AlignVCenter | Qt::AlignLeft,
                     QStringLiteral("编辑模式：点击或拖动按键区域调整位置，右侧面板绑定按键与参数"));
    if (m_hasHover && m_hoverCount > 1) {
        const QRect overlapRect(hintRect.left(), hintRect.bottom() + 4, 360, 26);
        painter.setPen(QPen(KeyMapOverlayColors::brass(190), 1));
        painter.setBrush(QBrush(KeyMapOverlayColors::ink(225)));
        painter.drawRoundedRect(overlapRect, 6, 6);
        painter.setPen(QPen(KeyMapOverlayColors::text(240)));
        painter.drawText(overlapRect.adjusted(10, 0, -10, 0), Qt::AlignVCenter | Qt::AlignLeft,
                         QStringLiteral("此处有 %1 个重叠按键，再次点击或 Alt+点击切换").arg(m_hoverCount));
    }
    painter.restore();
}

void KeyMapEditorCanvas::mousePressEvent(QMouseEvent *event)
{
    event->accept();
    if (!m_videoRect.contains(event->pos())) {
        return;
    }

    if (event->button() == Qt::RightButton) {
        const QVector<KeyMapEditorHandle> ordered = hitTestAnchors(event->pos());
        if (ordered.isEmpty()) {
            return;
        }
        QMenu menu(this);
        QSet<int> seenNodes;
        for (int i = 0; i < ordered.size(); ++i) {
            const int nodeIndex = ordered.at(i).nodeIndex;
            if (nodeIndex < 0 || seenNodes.contains(nodeIndex)) {
                continue;
            }
            seenNodes.insert(nodeIndex);
            const QJsonObject node = m_session->doc().node(nodeIndex);
            QString comment = node.value(QStringLiteral("comment")).toString();
            if (comment.isEmpty()) {
                comment = QStringLiteral("未命名");
            }
            const QString type = node.value(QStringLiteral("type")).toString();
            QAction *action = menu.addAction(
                QStringLiteral("%1 [%2]").arg(comment, KeyMapDocument::typeText(type)));
            action->setData(nodeIndex);
        }
        QAction *selected = menu.exec(event->globalPos());
        if (selected) {
            m_session->selectNode(selected->data().toInt());
        }
        return;
    }

    if (event->button() != Qt::LeftButton) {
        return;
    }

    const QPointF mousePos = event->pos();
    const QVector<KeyMapEditorHandle> ordered = hitTestAnchors(mousePos);
    if (ordered.isEmpty()) {
        m_pressed = false;
        m_cycleAdvanceOnRelease = false;
        m_hasLastClick = false;
        m_cycleHandles.clear();
        m_cycleIndex = -1;
        m_session->selectNode(-2);
        return;
    }

    // 同一位置重复点击时，在当前重叠候选之间循环切换；否则按优先级选首候选
    const bool sameSpot = m_hasLastClick && QLineF(mousePos, m_lastClickPos).length() <= 8.0
                          && m_cycleHandles.size() > 1 && m_cycleIndex >= 0
                          && m_cycleIndex < m_cycleHandles.size()
                          && m_cycleHandles.at(m_cycleIndex).nodeIndex == m_session->selectedIndex();
    int chosenIndex = 0;
    KeyMapEditorHandle chosen;
    if (sameSpot) {
        chosenIndex = m_cycleIndex;
        chosen = m_cycleHandles.at(chosenIndex);
        m_cycleAdvanceOnRelease = true;
    } else {
        m_cycleAdvanceOnRelease = false;
        if ((event->modifiers() & (Qt::AltModifier | Qt::ControlModifier)) && m_session->selectedIndex() != -2) {
            int current = -1;
            for (int i = 0; i < ordered.size(); ++i) {
                if (ordered.at(i).nodeIndex == m_session->selectedIndex()) {
                    current = i;
                    break;
                }
            }
            if (current >= 0 && ordered.size() > 1) {
                chosenIndex = (current + 1) % ordered.size();
            }
        }
        chosen = ordered.at(chosenIndex);
        m_cycleHandles = ordered;
        m_cycleIndex = chosenIndex;
    }

    const QPointF norm((mousePos.x() - m_videoRect.left()) / double(m_videoRect.width()),
                       (mousePos.y() - m_videoRect.top()) / double(m_videoRect.height()));
    m_pressed = true;
    m_pressWidgetPos = mousePos;
    m_dragging = false;
    m_dragUndoPushed = false;
    m_dragPreviewPrepared = false;
    m_dragPreviewActive = false;
    m_dragNode = chosen.nodeIndex;
    m_dragField = chosen.field;
    m_dragSubIndex = chosen.subIndex;
    m_dragOffset = chosen.pos - norm;
    clearHoverState();
    if (m_session->selectedIndex() != chosen.nodeIndex) {
        m_session->selectNode(chosen.nodeIndex);
    } else {
        update();
    }
    event->accept();
}

void KeyMapEditorCanvas::mouseMoveEvent(QMouseEvent *event)
{
    event->accept();
    if (m_pressed && !m_dragging) {
        if (!(event->buttons() & Qt::LeftButton)) {
            return;
        }
        if (QLineF(event->pos(), m_pressWidgetPos).length() <= kDragStartThreshold) {
            return;
        }
        // 超过阈值才进入拖拽，避免点击重叠区时误拖节点
        m_dragging = true;
        m_dragUndoPushed = false;
        m_dragPreviewPrepared = false;
        m_dragPreviewActive = false;
        m_cycleAdvanceOnRelease = false;
        clearHoverState();
    }
    if (!m_dragging) {
        updateHoverState(event->pos());
        return;
    }
    if (m_videoRect.isEmpty()) {
        return;
    }
    const QPointF norm((event->pos().x() - m_videoRect.left()) / double(m_videoRect.width()),
                       (event->pos().y() - m_videoRect.top()) / double(m_videoRect.height()));
    const QPointF target = KeyMapDocument::clampPos(norm + m_dragOffset);
    if (!m_dragPreviewPrepared) {
        m_dragPreviewPrepared = true;
        m_dragPreviewActive = KeyMapEditorHandles::beginDragPreview(m_session->doc(), m_dragNode, &m_dragBaseResult,
                                                                    &m_dragNodeResult);
    }
    m_session->setHandlePos(m_dragNode, m_dragField, m_dragSubIndex, target, !m_dragUndoPushed, true);
    if (m_dragPreviewActive && m_dragNode >= 0) {
        KeyMapEditorHandles::updateDragPreview(m_session->doc(), m_dragNode, m_dragField, m_dragSubIndex,
                                               m_dragNodeResult);
    }
    update();
    m_dragUndoPushed = true;
    event->accept();
}

void KeyMapEditorCanvas::mouseReleaseEvent(QMouseEvent *event)
{
    event->accept();
    if (event->button() != Qt::LeftButton) {
        return;
    }
    if (m_dragging) {
        m_dragging = false;
        m_pressed = false;
        m_dragPreviewPrepared = false;
        m_dragPreviewActive = false;
        m_cycleAdvanceOnRelease = false;
        m_hasLastClick = false;
        m_cycleHandles.clear();
        m_cycleIndex = -1;
        m_session->finishDrag();
    } else if (m_pressed) {
        m_pressed = false;
        if (m_cycleAdvanceOnRelease && m_cycleHandles.size() > 1) {
            m_cycleIndex = (m_cycleIndex + 1) % m_cycleHandles.size();
            const KeyMapEditorHandle next = m_cycleHandles.at(m_cycleIndex);
            if (m_session->selectedIndex() != next.nodeIndex) {
                m_session->selectNode(next.nodeIndex);
            }
        }
        m_cycleAdvanceOnRelease = false;
        m_hasLastClick = true;
        m_lastClickPos = event->pos();
        updateHoverState(event->pos());
    }
}

void KeyMapEditorCanvas::keyPressEvent(QKeyEvent *event)
{
    if (event->key() == Qt::Key_Escape) {
        emit closeRequested();
        event->accept();
        return;
    }
    if (event->matches(QKeySequence::Undo)) {
        m_session->undo();
        event->accept();
        return;
    }
    QWidget::keyPressEvent(event);
}

void KeyMapEditorCanvas::leaveEvent(QEvent *event)
{
    QWidget::leaveEvent(event);
    clearHoverState();
}
