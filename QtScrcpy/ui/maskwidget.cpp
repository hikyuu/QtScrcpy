#include <QWidget>
#include <QPainter>

#include "keymap.h"
#include "keymaprenderer.h"
#include "maskwidget.h"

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

void MaskWidget::updateMask()
{
    update();
}

void MaskWidget::paintEvent(QPaintEvent *event)
{
    Q_UNUSED(event)
    QPainter painter(this);
    // 半透明背景
    painter.fillRect(rect(), QColor(0, 0, 0, 0));

    if (!m_keyMap) {
        return;
    }
    KeyMapRenderer::paint(painter, size(), *m_keyMap);
}
