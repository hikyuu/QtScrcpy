#include "keymaprenderer.h"

#include <QColor>
#include <QKeySequence>
#include <QPainterPath>
#include <QPen>
#include <QPolygonF>
#include <QStringList>
#include <QtMath>

#include <cmath>

#include "attackgesture.h"
#include "keymapoverlaycolors.h"

namespace {

void drawCircle(QPainter &painter, const QPointF &center, int radius, const QColor &color, int penWidth)
{
    painter.setBrush(QBrush(KeyMapOverlayColors::ink(150)));
    painter.setPen(Qt::NoPen);
    painter.drawEllipse(center, radius, radius);

    QPen pen(color);
    pen.setWidth(penWidth);
    painter.setPen(pen);
    painter.setBrush(Qt::NoBrush);
    painter.drawEllipse(center, radius, radius);
}

void drawKeyCircle(QPainter &painter, const QSize &size, const QPointF &pos, int radius, const QString &label,
                   const QColor &color = KeyMapOverlayColors::celadon())
{
    const QPointF center = KeyMapRenderer::normalizedToWidget(pos, size);
    drawCircle(painter, center, radius, color, 3);

    const QRect rect(qRound(center.x()) - radius, qRound(center.y()) - radius, 2 * radius, 2 * radius);
    painter.setPen(QPen(KeyMapOverlayColors::text(240)));
    painter.setBrush(Qt::NoBrush);
    painter.drawText(rect, Qt::AlignCenter | Qt::TextWordWrap, label);
}

void drawClickNode(QPainter &painter, const QSize &size, const KeyMap::KeyNode &node)
{
    const double normRadius = node.radius > 0.0 ? node.radius : 0.015;
    const int radius = qMax(6, qRound(normRadius * qMax(size.width(), size.height())));
    drawKeyCircle(painter, size, node.pos, radius, KeyMapRenderer::keyNodeText(node));
}

void drawDragNode(QPainter &painter, const QSize &size, const KeyMap::KeyNode &node)
{
    const QPointF start = KeyMapRenderer::normalizedToWidget(node.pos, size);
    const QPointF end = KeyMapRenderer::normalizedToWidget(node.extendPos, size);
    const int radius = qMax(8, qRound(0.018 * qMax(size.width(), size.height())));

    QPen pen(KeyMapOverlayColors::celadon(215));
    pen.setWidth(2);
    pen.setStyle(Qt::DashLine);
    painter.setPen(pen);
    painter.setBrush(Qt::NoBrush);
    painter.drawLine(start, end);

    drawCircle(painter, start, radius, KeyMapOverlayColors::celadon(), 3);
    drawCircle(painter, end, radius, KeyMapOverlayColors::brass(), 3);
    painter.setPen(QPen(KeyMapOverlayColors::text(240)));
    painter.drawText(QRect(qRound(start.x()) - radius, qRound(start.y()) - radius, 2 * radius, 2 * radius),
                     Qt::AlignCenter | Qt::TextWordWrap, KeyMapRenderer::keyNodeText(node));
}

void drawTwoPointNode(QPainter &painter, const QSize &size, const QPointF &from, const QPointF &to,
                      const QString &keyLabel)
{
    const QPointF start = KeyMapRenderer::normalizedToWidget(from, size);
    const QPointF end = KeyMapRenderer::normalizedToWidget(to, size);
    const int radius = qMax(8, qRound(0.018 * qMax(size.width(), size.height())));

    QPen pen(KeyMapOverlayColors::celadon(215));
    pen.setWidth(2);
    pen.setStyle(Qt::DashLine);
    painter.setPen(pen);
    painter.setBrush(Qt::NoBrush);
    painter.drawLine(start, end);

    drawCircle(painter, start, radius, KeyMapOverlayColors::celadon(), 3);
    drawCircle(painter, end, radius, KeyMapOverlayColors::brass(), 3);
    if (!keyLabel.isEmpty()) {
        painter.setPen(QPen(KeyMapOverlayColors::text(240)));
        painter.drawText(QRect(qRound(start.x()) - radius, qRound(start.y()) - radius, 2 * radius, 2 * radius),
                         Qt::AlignCenter | Qt::TextWordWrap, keyLabel);
    }
}

QPainterPath mobaWheelMappingRegion(const KeyMap::KeyMapNode &item, const QSize &size)
{
    const auto &moba = item.data.mobaWheel;
    const int steps = 48;
    QVector<QPointF> mousePositions;
    mousePositions.reserve(4 * steps);
    for (int i = 0; i < steps; ++i) {
        mousePositions.append(QPointF(double(i) / steps, 0.0)); // 上边 左->右
    }
    for (int i = 0; i < steps; ++i) {
        mousePositions.append(QPointF(1.0, double(i) / steps)); // 右边 上->下
    }
    for (int i = 0; i < steps; ++i) {
        mousePositions.append(QPointF(1.0 - double(i) / steps, 1.0)); // 下边 右->左
    }
    for (int i = 0; i < steps; ++i) {
        mousePositions.append(QPointF(0.0, 1.0 - double(i) / steps)); // 左边 下->上
    }

    QPainterPath region;
    for (int i = 0; i < mousePositions.size(); ++i) {
        const QPointF offset = AttackGesture::calcPerspectiveSkillDistance(
            mousePositions.at(i), moba.centerPos, moba.speedRatio);
        const QPointF point = KeyMapRenderer::normalizedToWidget(moba.wheelPos + offset, size);
        if (i == 0) {
            region.moveTo(point);
        } else {
            region.lineTo(point);
        }
    }
    region.closeSubpath();
    return region;
}

void drawRotaryTableNode(QPainter &painter, const QSize &size, const KeyMap::KeyMapNode &item,
                         const KeyMapRenderer::RenderOptions &options)
{
    const auto &rotary = item.data.rotaryTable;
    const KeyMap::KeyNode &node = rotary.keyNode;
    const QPointF center = KeyMapRenderer::normalizedToWidget(node.pos, size);
    const double radius = KeyMapRenderer::rotaryTableRadiusPx(node.radius, size);
    const QColor color = KeyMapOverlayColors::iris();

    painter.setPen(Qt::NoPen);
    painter.setBrush(QBrush(KeyMapOverlayColors::ink(150)));
    painter.drawEllipse(center, radius, radius);

    QPen pen(color);
    pen.setWidth(3);
    painter.setPen(pen);
    painter.setBrush(Qt::NoBrush);
    painter.drawEllipse(center, radius, radius);

    // 顺时针旋转箭头：提示按住后由鼠标视角接管触摸点
    const double arrowRadius = radius + 6.0;
    const QRectF arrowRect(center.x() - arrowRadius, center.y() - arrowRadius, 2 * arrowRadius,
                           2 * arrowRadius);
    const double startAngle = 50.0;
    const double spanAngle = -280.0;
    QPen arrowPen(KeyMapOverlayColors::iris(225));
    arrowPen.setWidth(2);
    painter.setPen(arrowPen);
    painter.setBrush(Qt::NoBrush);
    painter.drawArc(arrowRect, qRound(startAngle * 16.0), qRound(spanAngle * 16.0));

    const double endAngleRad = qDegreesToRadians(startAngle + spanAngle);
    const QPointF endPoint(center.x() + arrowRadius * std::cos(endAngleRad),
                           center.y() - arrowRadius * std::sin(endAngleRad));
    const QPointF tangent(std::sin(endAngleRad), std::cos(endAngleRad));
    const QPointF normal(-tangent.y(), tangent.x());
    const double headLength = qMax(6.0, radius * 0.3);
    const double headHalfWidth = headLength * 0.55;
    QPolygonF head;
    head << endPoint + tangent * headLength << endPoint + normal * headHalfWidth
         << endPoint - normal * headHalfWidth;
    painter.setPen(Qt::NoPen);
    painter.setBrush(QBrush(KeyMapOverlayColors::iris(245)));
    painter.drawPolygon(head);

    // 绑定按键标签
    painter.setPen(QPen(KeyMapOverlayColors::text(240)));
    painter.setBrush(Qt::NoBrush);
    const QRect labelRect(qRound(center.x() - radius), qRound(center.y() - radius),
                          qRound(2.0 * radius), qRound(2.0 * radius));
    painter.drawText(labelRect, Qt::AlignCenter | Qt::TextWordWrap, KeyMapRenderer::keyNodeText(node));

    if (!options.editorDetails) {
        return;
    }

    // radius 的真实语义是触摸落点抖动半径，非默认值时用细虚线圈展示实际范围
    const double maxSide = qMax(size.width(), size.height());
    const double jitterNorm = node.radius > 0.0 ? node.radius : 0.005;
    if (jitterNorm > 0.005 + 1e-9) {
        const double jitterRadius = jitterNorm * maxSide;
        painter.setPen(QPen(KeyMapOverlayColors::iris(160), 1, Qt::DotLine));
        painter.setBrush(Qt::NoBrush);
        painter.drawEllipse(center, jitterRadius, jitterRadius);
    }

    // 非默认参数副标题，画在圆下方避免小圆内换行裁切
    QStringList parts;
    const double ratio = rotary.speedRatio.x();
    if (!qFuzzyCompare(ratio, 1.0)) {
        parts << QStringLiteral("灵敏×%1").arg(QString::number(ratio, 'g', 3));
    }
    if (rotary.delay > 0) {
        parts << QStringLiteral("延迟%1ms").arg(rotary.delay);
    }
    if (!parts.isEmpty()) {
        const QRect detailRect(qRound(center.x() - 110.0), qRound(center.y() + radius + 8.0), 220, 18);
        painter.setPen(QPen(KeyMapOverlayColors::irisText(235)));
        painter.setBrush(Qt::NoBrush);
        painter.drawText(detailRect, Qt::AlignHCenter | Qt::AlignTop,
                         parts.join(QStringLiteral(" ")));
    }
}

struct PaintContext
{
    QSize size;
    int shortSide = 0;
    int maxSide = 0;
    int clickRadius = 0;
};

void paintNode(QPainter &painter, const PaintContext &ctx, const KeyMap::KeyMapNode &item,
               const KeyMapRenderer::RenderOptions &options)
{
    const QSize &size = ctx.size;
    switch (item.type) {
    case KeyMap::KMT_CLICK:
        drawClickNode(painter, size, item.data.click.keyNode);
        break;
    case KeyMap::KMT_CLICK_TWICE:
        drawClickNode(painter, size, item.data.clickTwice.keyNode);
        break;
    case KeyMap::KMT_CLICK_MULTI: {
        // KMT_CLICK_MULTI（召唤师技能、主动装备等）落点在 delayClickNodes 中，keyNode.pos 无效
        const auto &multiKey = item.data.clickMulti.keyNode;
        for (int i = 0; i < multiKey.delayClickNodesCount; ++i) {
            drawKeyCircle(painter, size, multiKey.delayClickNodes[i].pos, ctx.clickRadius,
                          KeyMapRenderer::keyNodeText(multiKey));
        }
        break;
    }
    case KeyMap::KMT_MOBA_SKILL: {
        // KMT_MOBA_SKILL（回城、召唤师技能、插眼等）落点在 keyNode.pos
        const auto &skill = item.data.mobaSkill;
        const KeyMap::KeyNode &node = skill.keyNode;
        const double normRadius = node.radius > 0.0 ? node.radius : 0.015;
        const int radius = qMax(6, qRound(normRadius * qMax(size.width(), size.height())));
        QString label = KeyMapRenderer::keyNodeText(node);
        if (skill.quickCastKeyNode.type == KeyMap::AT_KEY) {
            label += QStringLiteral("\n") + KeyMapRenderer::keyNodeText(skill.quickCastKeyNode);
        }
        if (skill.quickCast) {
            label += QStringLiteral("\n快速");
        }
        drawKeyCircle(painter, size, node.pos, radius, label);
        break;
    }
    case KeyMap::KMT_BURST_CLICK: {
        const auto &node = item.data.burstClick.keyNode;
        const double normRadius = node.radius > 0.0 ? node.radius : 0.015;
        drawKeyCircle(painter, size, node.pos, qMax(6, qRound(normRadius * ctx.maxSide)),
                      KeyMapRenderer::keyNodeText(node)
                          + QStringLiteral("\n×%1").arg(item.data.burstClick.rate));
        break;
    }
    case KeyMap::KMT_ROTARY_TABLE:
        drawRotaryTableNode(painter, size, item, options);
        break;
    case KeyMap::KMT_DRAG:
        drawDragNode(painter, size, item.data.drag.keyNode);
        break;
    case KeyMap::KMT_PRESS_RELEASE: {
        const auto &pr = item.data.pressRelease;
        drawTwoPointNode(painter, size, pr.pressPos, pr.releasePos,
                         KeyMapRenderer::keyNodeText(pr.keyNode));
        break;
    }
    case KeyMap::KMT_STEER_WHEEL: {
        const auto &steer = item.data.steerWheel;
        const QPointF center = KeyMapRenderer::normalizedToWidget(steer.centerPos, size);
        const double maxOffset = qMax(qMax(steer.left.extendOffset, steer.right.extendOffset),
                                      qMax(steer.up.extendOffset, steer.down.extendOffset));
        const int radius = qRound(qBound(0.03, maxOffset, 0.2) * ctx.maxSide);

        painter.setPen(Qt::NoPen);
        painter.setBrush(QBrush(KeyMapOverlayColors::ink(150)));
        painter.drawEllipse(center, radius, radius);

        QPen steerPen(KeyMapOverlayColors::celadon());
        steerPen.setWidth(3);
        painter.setPen(steerPen);
        painter.setBrush(Qt::NoBrush);
        painter.drawEllipse(center, radius, radius);

        // 四个方向按键标签
        const int dirLabelRadius = qRound(radius * 0.72);
        const QRect upRect(qRound(center.x()) - radius / 2, qRound(center.y()) - dirLabelRadius - radius / 3, radius,
                           radius * 2 / 3);
        const QRect downRect(qRound(center.x()) - radius / 2, qRound(center.y()) + dirLabelRadius - radius / 3,
                             radius, radius * 2 / 3);
        const QRect leftRect(qRound(center.x()) - dirLabelRadius - radius / 3, qRound(center.y()) - radius / 3,
                             radius * 2 / 3, radius * 2 / 3);
        const QRect rightRect(qRound(center.x()) + dirLabelRadius - radius / 3, qRound(center.y()) - radius / 3,
                              radius * 2 / 3, radius * 2 / 3);
        const int flags = Qt::AlignCenter | Qt::TextWordWrap;
        painter.setPen(QPen(KeyMapOverlayColors::text(240)));
        painter.drawText(upRect, flags, KeyMapRenderer::keyNodeText(steer.up));
        painter.drawText(downRect, flags, KeyMapRenderer::keyNodeText(steer.down));
        painter.drawText(leftRect, flags, KeyMapRenderer::keyNodeText(steer.left));
        painter.drawText(rightRect, flags, KeyMapRenderer::keyNodeText(steer.right));
        break;
    }
    case KeyMap::KMT_MOBA_WHEEL: {
        const auto &moba = item.data.mobaWheel;
        const QPointF wheelPos = KeyMapRenderer::normalizedToWidget(moba.wheelPos, size);
        const QPointF centerPos = KeyMapRenderer::normalizedToWidget(moba.centerPos, size);

        // 真实映射区域：鼠标在镜像画面内移动时，手机端轮盘触摸点的可达范围
        const QPainterPath region = mobaWheelMappingRegion(item, size);
        painter.setPen(QPen(KeyMapOverlayColors::steel(190), 2, Qt::DashLine));
        painter.setBrush(QBrush(KeyMapOverlayColors::steel(40)));
        painter.drawPath(region);

        // 方向映射基准点：鼠标相对 characterCenterPos 的方位换算为轮盘拨动方向
        const int centerRadius = qMax(6, qRound(0.018 * ctx.shortSide));
        painter.setPen(QPen(KeyMapOverlayColors::steel(230), 2));
        painter.setBrush(Qt::NoBrush);
        painter.drawEllipse(centerPos, centerRadius, centerRadius);
        const int crossLen = qRound(centerRadius * 1.5);
        const QPointF centerPoint(qRound(centerPos.x()), qRound(centerPos.y()));
        painter.drawLine(QPointF(centerPoint.x() - crossLen, centerPoint.y()),
                         QPointF(centerPoint.x() + crossLen, centerPoint.y()));
        painter.drawLine(QPointF(centerPoint.x(), centerPoint.y() - crossLen),
                         QPointF(centerPoint.x(), centerPoint.y() + crossLen));
        // 鼠标位于方向中心时，触摸落在轮盘中心（零偏移）
        painter.setPen(QPen(KeyMapOverlayColors::steel(140), 1, Qt::DotLine));
        painter.drawLine(centerPos, wheelPos);

        // 轮盘（摇杆）中心与按键标签
        const int radius = qRound(0.07 * ctx.shortSide);
        painter.setPen(Qt::NoPen);
        painter.setBrush(QBrush(KeyMapOverlayColors::ink(150)));
        painter.drawEllipse(wheelPos, radius, radius);

        QPen mobaPen(KeyMapOverlayColors::steel());
        mobaPen.setWidth(3);
        painter.setPen(mobaPen);
        painter.setBrush(Qt::NoBrush);
        painter.drawEllipse(wheelPos, radius, radius);

        // 中心点
        painter.setBrush(QBrush(KeyMapOverlayColors::steel()));
        painter.setPen(Qt::NoPen);
        painter.drawEllipse(wheelPos, 4, 4);

        QString label = KeyMapRenderer::keyNodeText(moba.keyNode);
        label += moba.mouseMode == KeyMap::MobaWheelMouseMode::Toggle ? QStringLiteral("\n切换")
                                                                      : QStringLiteral("\n按住");
        if (moba.mouseMode == KeyMap::MobaWheelMouseMode::Toggle) {
            if (moba.releaseKey.type != KeyMap::AT_INVALID) {
                label += QStringLiteral("\n弹起:") + KeyMapRenderer::keyNodeText(moba.releaseKey);
            }
            if (moba.latchKey.type != KeyMap::AT_INVALID) {
                label += QStringLiteral("\n锁存:") + KeyMapRenderer::keyNodeText(moba.latchKey);
            }
        }
        QRect textRect(qRound(wheelPos.x()) - radius, qRound(wheelPos.y()) - radius, 2 * radius, 2 * radius);
        const int flags = Qt::AlignCenter | Qt::TextWordWrap;
        painter.setPen(QPen(KeyMapOverlayColors::text(240)));
        painter.setBrush(Qt::NoBrush);
        painter.drawText(textRect, flags, label);

        QRect centerLabelRect(qRound(centerPoint.x()) - 60, qRound(centerPoint.y()) + centerRadius + 2, 120, 20);
        painter.setPen(QPen(KeyMapOverlayColors::steel(235)));
        painter.drawText(centerLabelRect, Qt::AlignCenter, QStringLiteral("方向中心"));

        // 技能取消落点：瞄准技能时取消施法的触摸目标
        if (moba.cancelSkill.type != KeyMap::AT_INVALID) {
            const QPointF cancelPos = KeyMapRenderer::normalizedToWidget(moba.cancelSkill.pos, size);
            const int cancelRadius = qMax(8, qRound(0.028 * ctx.shortSide));
            painter.setPen(QPen(KeyMapOverlayColors::coral(235), 2));
            painter.setBrush(QBrush(KeyMapOverlayColors::coral(40)));
            painter.drawEllipse(cancelPos, cancelRadius, cancelRadius);
            const QRect cancelTextRect(qRound(cancelPos.x()) - 80, qRound(cancelPos.y()) + cancelRadius + 2, 160, 38);
            painter.setPen(QPen(KeyMapOverlayColors::coralText(240)));
            painter.drawText(cancelTextRect, Qt::AlignCenter | Qt::TextWordWrap,
                             QStringLiteral("取消施法:") + KeyMapRenderer::keyNodeText(moba.cancelSkill));
        }
        break;
    }
    case KeyMap::KMT_MOBA_ATTACK: {
        const auto &attack = item.data.mobaAttack;
        drawKeyCircle(painter, size, attack.attackPos, ctx.clickRadius,
                      KeyMapRenderer::keyNodeText(attack.keyNode), KeyMapOverlayColors::brass());
        drawKeyCircle(painter, size, attack.minionPos, ctx.clickRadius, QStringLiteral("小兵"));
        drawKeyCircle(painter, size, attack.towerPos, ctx.clickRadius, QStringLiteral("拆塔"));
        break;
    }
    default:
        break;
    }
}

void paintKeyMap(QPainter &painter, const QSize &size, const KeyMap &keyMap,
                 const KeyMap::KeyMapNode *topNode, const KeyMapRenderer::RenderOptions &options)
{
    if (size.isEmpty()) {
        return;
    }

    painter.save();
    painter.setRenderHint(QPainter::Antialiasing);

    PaintContext ctx;
    ctx.size = size;
    ctx.shortSide = qMin(size.width(), size.height());
    ctx.maxSide = qMax(size.width(), size.height());
    ctx.clickRadius = qMax(6, qRound(0.015 * ctx.maxSide));

    static const KeyMap::KeyMapType kDrawOrder[] = {
        KeyMap::KMT_CLICK,          KeyMap::KMT_CLICK_TWICE, KeyMap::KMT_CLICK_MULTI,
        KeyMap::KMT_MOBA_SKILL,     KeyMap::KMT_BURST_CLICK, KeyMap::KMT_ROTARY_TABLE,
        KeyMap::KMT_DRAG,           KeyMap::KMT_PRESS_RELEASE, KeyMap::KMT_STEER_WHEEL,
        KeyMap::KMT_MOBA_WHEEL,     KeyMap::KMT_MOBA_ATTACK,
    };
    for (const KeyMap::KeyMapType type : kDrawOrder) {
        const QVector<const KeyMap::KeyMapNode *> list = keyMap.nodesOfType(type);
        for (int i = 0; i < list.size(); ++i) {
            if (list.at(i) == topNode) {
                continue;
            }
            paintNode(painter, ctx, *list.at(i), options);
        }
    }

    // 鼠标视角起点
    const KeyMap::MouseMoveSettings *mouseMove = keyMap.mouseMove();
    if (mouseMove) {
        const int labelRadius = qRound(0.018 * ctx.shortSide);
        const QPointF start = KeyMapRenderer::normalizedToWidget(mouseMove->startPos, size);
        drawCircle(painter, start, labelRadius, KeyMapOverlayColors::steel(), 2);
        painter.setPen(QPen(KeyMapOverlayColors::steel(235)));
        painter.drawText(QRect(qRound(start.x()) - 60, qRound(start.y()) + labelRadius + 2, 120, 20),
                         Qt::AlignCenter, QStringLiteral("视角起点"));
    }

    // 仅编辑态 UI 层级置顶：把选中节点从原绘制顺序中拿出最后绘制，不改变脚本节点顺序
    if (topNode) {
        paintNode(painter, ctx, *topNode, options);
    }

    painter.restore();
}

} // namespace

QString KeyMapRenderer::mouseButtonText(int button)
{
    switch (button) {
    case Qt::LeftButton:
        return QStringLiteral("左键");
    case Qt::RightButton:
        return QStringLiteral("右键");
    case Qt::MiddleButton:
        return QStringLiteral("中键");
    case Qt::BackButton:
        return QStringLiteral("侧键4");
    case Qt::ForwardButton:
        return QStringLiteral("侧键5");
    default:
        return QStringLiteral("鼠标键%1").arg(button);
    }
}

QString KeyMapRenderer::keyNodeText(const KeyMap::KeyNode &node)
{
    if (node.type == KeyMap::AT_KEY) {
        return QKeySequence(node.key).toString();
    }
    if (node.type == KeyMap::AT_MOUSE) {
        return mouseButtonText(node.key);
    }
    return QString();
}

QPointF KeyMapRenderer::normalizedToWidget(const QPointF &pos, const QSize &size)
{
    return QPointF(pos.x() * size.width(), pos.y() * size.height());
}

double KeyMapRenderer::rotaryTableRadiusPx(double normalizedRadius, const QSize &size)
{
    const double norm = normalizedRadius > 0.0 ? normalizedRadius : 0.005;
    const int maxSide = qMax(size.width(), size.height());
    return qMax(14.0, static_cast<double>(qRound(norm * maxSide)));
}

void KeyMapRenderer::paint(QPainter &painter, const QSize &size, const KeyMap &keyMap,
                           const RenderOptions &options)
{
    paintKeyMap(painter, size, keyMap, nullptr, options);
}

void KeyMapRenderer::paintWithTopNode(QPainter &painter, const QSize &size, const KeyMap &keyMap,
                                      const KeyMap::KeyMapNode *topNode, const RenderOptions &options)
{
    paintKeyMap(painter, size, keyMap, topNode, options);
}
