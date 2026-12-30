#include <QWidget>
#include <QPainter>
#include <QPainterPath>
#include <QPointer>
#include <QStaticText>
#include <utility>

#include "keymap.h"
#include "attackgesture.h"
#include "maskwidget.h"

namespace {

QString mouseButtonText(int button)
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

QString keyNodeText(const KeyMap::KeyNode &node)
{
    if (node.type == KeyMap::AT_KEY) {
        return QKeySequence(node.key).toString();
    }
    if (node.type == KeyMap::AT_MOUSE) {
        return mouseButtonText(node.key);
    }
    return QString();
}

QPointF normalizedToWidget(const QPointF &pos, const QSize &size)
{
    return QPointF(pos.x() * size.width(), pos.y() * size.height());
}

// MOBA 轮盘的真实映射区域：鼠标在镜像画面内任意位置时，按输入转换同一算法
// （AttackGesture::calcPerspectiveSkillDistance）得到的手机端触摸落点集合。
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
        const QPointF point = normalizedToWidget(moba.wheelPos + offset, size);
        if (i == 0) {
            region.moveTo(point);
        } else {
            region.lineTo(point);
        }
    }
    region.closeSubpath();
    return region;
}

} // namespace

MaskWidget::MaskWidget(QWidget *parent, const KeyMap *keyMap) : QWidget(parent)
{
    m_keyMap = keyMap;
    setAttribute(Qt::WA_TransparentForMouseEvents);
    setAttribute(Qt::WA_TranslucentBackground);
}

void MaskWidget::setKeyMap(const KeyMap *keyMap)
{
    m_keyMap = keyMap;
}

void MaskWidget::updateMask() {}

void MaskWidget::paintEvent(QPaintEvent* event) {
//    qDebug() << "绘制键盘布局";
    QPainter painter(this);
    // 半透明背景
    painter.fillRect(rect(), QColor(0, 0, 0, 0));

    if (!m_keyMap) return;

    painter.setRenderHint(QPainter::Antialiasing); // 抗锯齿
    auto drawClickCircle = [&painter, this](const QPointF &pos, int radius, int key) {
        const int x = qRound(pos.x() * width());
        const int y = qRound(pos.y() * height());
        const int r = radius;
        // 设置半透明画刷
        painter.setBrush(QBrush(QColor(0,0,0,100))); // 黑色半透明
        painter.setPen(Qt::NoPen);
        // 绘制圆（圆心坐标需偏移半径值）
        painter.drawEllipse(QPointF(x, y), r, r);

        QPen greenPen(QColor(61, 220, 132,255)); // 纯绿色
        greenPen.setWidth(3);             // 边框宽度2像素
        painter.setPen(greenPen);
        painter.setBrush(Qt::NoBrush);     // 不填充
        painter.drawEllipse(QPointF(x, y), r, r);

        // 构造正方形 QRect (宽高=直径)
        QRect rect(x - r, y - r, 2 * r, 2 * r);
        int flags = Qt::AlignCenter | Qt::TextWordWrap;  // 居中+自动换行
        painter.drawText(rect, flags, QKeySequence(key).toString());
    };

    const QVector<const KeyMap::KeyMapNode *> clickList = m_keyMap->nodesOfType(KeyMap::KeyMapType::KMT_CLICK);
    qDebug()<<"绘制按键数量：" << clickList.size();
    for (const KeyMap::KeyMapNode *item: clickList) {
        const auto &clickKey = item->data.click.keyNode;
        drawClickCircle(clickKey.pos, qRound(clickKey.radius * qMax(width(), height())), clickKey.key);
    }

    // KMT_CLICK_MULTI（召唤师技能、主动装备等）落点在 delayClickNodes 中，keyNode.pos 无效
    const QVector<const KeyMap::KeyMapNode *> clickMultiList = m_keyMap->nodesOfType(KeyMap::KeyMapType::KMT_CLICK_MULTI);
    const int clickMultiRadius = qRound(0.015 * qMax(width(), height()));
    for (const KeyMap::KeyMapNode *item : clickMultiList) {
        const auto &multiKey = item->data.clickMulti.keyNode;
        for (int i = 0; i < multiKey.delayClickNodesCount; ++i) {
            drawClickCircle(multiKey.delayClickNodes[i].pos, clickMultiRadius, multiKey.key);
        }
    }

    // KMT_MOBA_SKILL（回城、召唤师技能、插眼等）落点在 keyNode.pos
    const QVector<const KeyMap::KeyMapNode *> mobaSkillList = m_keyMap->nodesOfType(KeyMap::KeyMapType::KMT_MOBA_SKILL);
    for (const KeyMap::KeyMapNode *item : mobaSkillList) {
        const auto &skillKey = item->data.mobaSkill.keyNode;
        drawClickCircle(skillKey.pos, clickMultiRadius, skillKey.key);
    }

    // 绘制方向盘（KMT_STEER_WHEEL）
    const QVector<const KeyMap::KeyMapNode *> steerList = m_keyMap->nodesOfType(KeyMap::KeyMapType::KMT_STEER_WHEEL);
    const int screenMax = qMax(width(), height());
    for (const KeyMap::KeyMapNode *item : steerList) {
        const auto &steer = item->data.steerWheel;
        const int x = qRound(steer.centerPos.x() * width());
        const int y = qRound(steer.centerPos.y() * height());
        const double maxOffset = qMax(qMax(steer.left.extendOffset, steer.right.extendOffset),
                                      qMax(steer.up.extendOffset, steer.down.extendOffset));
        const int radius = qRound(qBound(0.03, maxOffset, 0.2) * screenMax);

        painter.setPen(Qt::NoPen);
        painter.setBrush(QBrush(QColor(0, 0, 0, 100)));
        painter.drawEllipse(QPointF(x, y), radius, radius);

        QPen steerPen(QColor(61, 220, 132, 255));
        steerPen.setWidth(3);
        painter.setPen(steerPen);
        painter.setBrush(Qt::NoBrush);
        painter.drawEllipse(QPointF(x, y), radius, radius);

        // 四个方向按键标签
        const int labelRadius = qRound(radius * 0.72);
        const QRect upRect(x - radius / 2, y - labelRadius - radius / 3, radius, radius * 2 / 3);
        const QRect downRect(x - radius / 2, y + labelRadius - radius / 3, radius, radius * 2 / 3);
        const QRect leftRect(x - labelRadius - radius / 3, y - radius / 3, radius * 2 / 3, radius * 2 / 3);
        const QRect rightRect(x + labelRadius - radius / 3, y - radius / 3, radius * 2 / 3, radius * 2 / 3);
        const int flags = Qt::AlignCenter | Qt::TextWordWrap;
        painter.drawText(upRect, flags, keyNodeText(steer.up));
        painter.drawText(downRect, flags, keyNodeText(steer.down));
        painter.drawText(leftRect, flags, keyNodeText(steer.left));
        painter.drawText(rightRect, flags, keyNodeText(steer.right));
    }

    // 绘制 MOBA 轮盘（KMT_MOBA_WHEEL）
    const QVector<const KeyMap::KeyMapNode *> mobaList = m_keyMap->nodesOfType(KeyMap::KeyMapType::KMT_MOBA_WHEEL);
    const QSize canvasSize = size();
    const int shortSide = qMin(canvasSize.width(), canvasSize.height());
    for (const KeyMap::KeyMapNode *item : mobaList) {
        const auto &moba = item->data.mobaWheel;
        const QPointF wheelPos = normalizedToWidget(moba.wheelPos, canvasSize);
        const QPointF centerPos = normalizedToWidget(moba.centerPos, canvasSize);

        // 真实映射区域：鼠标在镜像画面内移动时，手机端轮盘触摸点的可达范围
        const QPainterPath region = mobaWheelMappingRegion(*item, canvasSize);
        painter.setPen(QPen(QColor(80, 180, 255, 180), 2, Qt::DashLine));
        painter.setBrush(QBrush(QColor(80, 180, 255, 36)));
        painter.drawPath(region);

        // 方向映射基准点：鼠标相对 characterCenterPos 的方位换算为轮盘拨动方向
        const int centerRadius = qMax(6, qRound(0.018 * shortSide));
        painter.setPen(QPen(QColor(80, 180, 255, 220), 2));
        painter.setBrush(Qt::NoBrush);
        painter.drawEllipse(centerPos, centerRadius, centerRadius);
        const int crossLen = qRound(centerRadius * 1.5);
        const QPointF centerPoint(qRound(centerPos.x()), qRound(centerPos.y()));
        painter.drawLine(QPointF(centerPoint.x() - crossLen, centerPoint.y()),
                         QPointF(centerPoint.x() + crossLen, centerPoint.y()));
        painter.drawLine(QPointF(centerPoint.x(), centerPoint.y() - crossLen),
                         QPointF(centerPoint.x(), centerPoint.y() + crossLen));
        // 鼠标位于方向中心时，触摸落在轮盘中心（零偏移）
        painter.setPen(QPen(QColor(80, 180, 255, 140), 1, Qt::DotLine));
        painter.drawLine(centerPos, wheelPos);

        // 轮盘（摇杆）中心与按键标签
        const int radius = qRound(0.07 * shortSide);
        painter.setPen(Qt::NoPen);
        painter.setBrush(QBrush(QColor(0, 0, 0, 100)));
        painter.drawEllipse(wheelPos, radius, radius);

        QPen mobaPen(QColor(80, 180, 255, 255));
        mobaPen.setWidth(3);
        painter.setPen(mobaPen);
        painter.setBrush(Qt::NoBrush);
        painter.drawEllipse(wheelPos, radius, radius);

        // 中心点
        painter.setBrush(QBrush(QColor(80, 180, 255, 255)));
        painter.setPen(Qt::NoPen);
        painter.drawEllipse(wheelPos, 4, 4);

        QString label = keyNodeText(moba.keyNode);
        label += moba.mouseMode == KeyMap::MobaWheelMouseMode::Toggle ? QStringLiteral("\n切换")
                                                                      : QStringLiteral("\n按住");
        if (moba.mouseMode == KeyMap::MobaWheelMouseMode::Toggle) {
            if (moba.releaseKey.type != KeyMap::AT_INVALID) {
                label += QStringLiteral("\n弹起:") + keyNodeText(moba.releaseKey);
            }
            if (moba.latchKey.type != KeyMap::AT_INVALID) {
                label += QStringLiteral("\n锁存:") + keyNodeText(moba.latchKey);
            }
        }
        QRect textRect(qRound(wheelPos.x()) - radius, qRound(wheelPos.y()) - radius, 2 * radius, 2 * radius);
        const int flags = Qt::AlignCenter | Qt::TextWordWrap;
        painter.setPen(QPen(QColor(255, 255, 255, 230)));
        painter.setBrush(Qt::NoBrush);
        painter.drawText(textRect, flags, label);

        QRect centerLabelRect(centerPoint.x() - 60, centerPoint.y() + centerRadius + 2, 120, 20);
        painter.setPen(QPen(QColor(80, 180, 255, 230)));
        painter.drawText(centerLabelRect, Qt::AlignCenter, QStringLiteral("方向中心"));

        // 技能取消落点：瞄准技能时取消施法的触摸目标
        if (moba.cancelSkill.type != KeyMap::AT_INVALID) {
            const QPointF cancelPos = normalizedToWidget(moba.cancelSkill.pos, canvasSize);
            const int cancelRadius = qMax(8, qRound(0.028 * shortSide));
            painter.setPen(QPen(QColor(255, 120, 120, 230), 2));
            painter.setBrush(QBrush(QColor(255, 120, 120, 36)));
            painter.drawEllipse(cancelPos, cancelRadius, cancelRadius);
            const QRect cancelTextRect(qRound(cancelPos.x()) - 80,
                                       qRound(cancelPos.y()) + cancelRadius + 2, 160, 38);
            painter.setPen(QPen(QColor(255, 190, 190, 230)));
            painter.drawText(cancelTextRect, Qt::AlignCenter | Qt::TextWordWrap,
                             QStringLiteral("取消施法:") + keyNodeText(moba.cancelSkill));
        }
    }
}
