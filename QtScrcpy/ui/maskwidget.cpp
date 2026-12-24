#include <QWidget>
#include <QPainter>
#include <QPainterPath>
#include <QPointer>
#include <QStaticText>
#include <utility>

#include "keymap.h"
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

    const QVector<const KeyMap::KeyMapNode *> clickList = m_keyMap->nodesOfType(KeyMap::KeyMapType::KMT_CLICK);
    qDebug()<<"绘制按键数量：" << clickList.size();
    painter.setRenderHint(QPainter::Antialiasing); // 抗锯齿
    for (const KeyMap::KeyMapNode *item: clickList) {
        // 归一化坐标转实际像素坐标
        QPointF pos = item->data.click.keyNode.pos;

        int x = qRound(pos.x() * width());
        int y = qRound(pos.y() * height());
        int radius = qRound(item->data.click.keyNode.radius * qMax(width(), height()));
//        qDebug() << item.data.click.keyNode.key << "半径：" << radius;

        // 设置半透明画刷
        painter.setBrush(QBrush(QColor(0,0,0,100))); // 黑色半透明
        painter.setPen(Qt::NoPen);
        // 绘制圆（圆心坐标需偏移半径值）
        painter.drawEllipse(QPointF(x, y), radius, radius);

        QPen greenPen(QColor(61, 220, 132,255)); // 纯绿色
        greenPen.setWidth(3);             // 边框宽度2像素
        painter.setPen(greenPen);
        painter.setBrush(Qt::NoBrush);     // 不填充
        painter.drawEllipse(QPointF(x, y), radius, radius);

        // 构造正方形 QRect (宽高=直径)
        QRect rect(x - radius, y - radius, 2 * radius, 2 * radius);
        int flags = Qt::AlignCenter | Qt::TextWordWrap;  // 居中+自动换行
        painter.drawText(rect, flags, QKeySequence(item->data.click.keyNode.key).toString());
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
    for (const KeyMap::KeyMapNode *item : mobaList) {
        const auto &moba = item->data.mobaWheel;
        const int x = qRound(moba.wheelPos.x() * width());
        const int y = qRound(moba.wheelPos.y() * height());
        const int radius = qRound(0.07 * qMin(width(), height()));

        painter.setPen(Qt::NoPen);
        painter.setBrush(QBrush(QColor(0, 0, 0, 100)));
        painter.drawEllipse(QPointF(x, y), radius, radius);

        QPen mobaPen(QColor(80, 180, 255, 255));
        mobaPen.setWidth(3);
        painter.setPen(mobaPen);
        painter.setBrush(Qt::NoBrush);
        painter.drawEllipse(QPointF(x, y), radius, radius);

        // 中心点
        painter.setBrush(QBrush(QColor(80, 180, 255, 255)));
        painter.setPen(Qt::NoPen);
        painter.drawEllipse(QPointF(x, y), 4, 4);

        QString label = keyNodeText(moba.keyNode);
        if (moba.releaseKey.type != KeyMap::AT_INVALID) {
            label += QStringLiteral("\n弹起:") + keyNodeText(moba.releaseKey);
        }
        if (moba.latchKey.type != KeyMap::AT_INVALID) {
            label += QStringLiteral("\n锁存:") + keyNodeText(moba.latchKey);
        }
        QRect textRect(x - radius, y - radius, 2 * radius, 2 * radius);
        const int flags = Qt::AlignCenter | Qt::TextWordWrap;
        painter.setPen(QPen(QColor(255, 255, 255, 230)));
        painter.drawText(textRect, flags, label);
    }
}
