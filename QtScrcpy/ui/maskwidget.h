#ifndef MASKWIDGET_H
#define MASKWIDGET_H

#include <QWidget>
#include <QPainter>
#include <QPaintEvent>

#include "keymap.h"

class MaskWidget : public QWidget {
Q_OBJECT
public:
    MaskWidget(QWidget *parent, const KeyMap *keyMap);

private:
    void paintEvent(QPaintEvent* event) override;

public:
    void setKeyMap(const KeyMap *keyMap);
    void updateMask();
private:
    const KeyMap *m_keyMap = nullptr;
};

#endif // MASKWIDGET_H