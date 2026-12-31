#include "keymapeditorform.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QJsonArray>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QSpinBox>
#include <QVector>

#include "keycapturebutton.h"
#include "keymapdocument.h"

KeyMapEditorForm::KeyMapEditorForm(QFormLayout *layout, QWidget *widgetParent, Callbacks callbacks, QObject *parent)
    : QObject(parent)
    , m_layout(layout)
    , m_widgetParent(widgetParent)
    , m_callbacks(std::move(callbacks))
{
}

void KeyMapEditorForm::clear()
{
    while (m_layout->rowCount() > 0) {
        m_layout->removeRow(0);
    }
}

void KeyMapEditorForm::addPlaceholder(const QString &text)
{
    m_layout->addRow(new QLabel(text, m_widgetParent));
}

void KeyMapEditorForm::buildGlobal(const KeyMapDocument &doc)
{
    addGlobalForm(doc);
}

void KeyMapEditorForm::buildNode(const KeyMapDocument &doc, int nodeIndex)
{
    addNodeForm(doc, nodeIndex);
}

QJsonValue KeyMapEditorForm::scalarValue(int nodeIndex, const QString &field) const
{
    return m_callbacks.readValue(nodeIndex, field);
}

void KeyMapEditorForm::setScalarValue(int nodeIndex, const QString &field, const QJsonValue &value)
{
    m_callbacks.writeValue(nodeIndex, field, value);
}

void KeyMapEditorForm::updateNode(int nodeIndex, const std::function<void(QJsonObject &)> &fn)
{
    m_callbacks.updateNode(nodeIndex, fn);
}

bool KeyMapEditorForm::handlePos(int nodeIndex, const QString &field, int subIndex, QPointF *pos) const
{
    return m_callbacks.readPoint(nodeIndex, field, subIndex, pos);
}

void KeyMapEditorForm::setHandlePos(int nodeIndex, const QString &field, int subIndex, const QPointF &pos,
                                    bool pushUndo)
{
    m_callbacks.writePoint(nodeIndex, field, subIndex, pos, pushUndo);
}

void KeyMapEditorForm::refreshParseNow()
{
    m_callbacks.refreshParse();
}

void KeyMapEditorForm::rebuildForm()
{
    m_callbacks.rebuildForm();
}

void KeyMapEditorForm::addTextRow(const QString &label, int nodeIndex, const QString &field)
{
    QLineEdit *edit = new QLineEdit(scalarValue(nodeIndex, field).toString(), m_widgetParent);
    connect(edit, &QLineEdit::textEdited, this, [this, nodeIndex, field](const QString &text) {
        setScalarValue(nodeIndex, field, text);
    });
    m_layout->addRow(label, edit);
}

void KeyMapEditorForm::addKeyRow(const QString &label, int nodeIndex, const QString &field, bool optional,
                                 const QString &fallback)
{
    const QJsonValue value = scalarValue(nodeIndex, field);
    QString current;
    if (value.isString()) {
        current = value.toString();
    } else if (!fallback.isEmpty()) {
        current = fallback;
    } else if (optional) {
        current = QString();
    }
    KeyCaptureButton *button = new KeyCaptureButton(KeyCaptureButton::displayName(current), m_widgetParent);
    connect(button, &KeyCaptureButton::keyCaptured, this, [this, nodeIndex, field](const QString &keyName) {
        setScalarValue(nodeIndex, field, keyName);
        refreshParseNow();
    });
    m_layout->addRow(label, button);
}

void KeyMapEditorForm::addPointRow(const QString &label, int nodeIndex, const QString &field, int subIndex)
{
    QPointF point(0.5, 0.5);
    if (!handlePos(nodeIndex, field, subIndex, &point)) {
        point = QPointF(0.5, 0.5);
    }
    QWidget *container = new QWidget(m_widgetParent);
    QHBoxLayout *layout = new QHBoxLayout(container);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(4);

    QDoubleSpinBox *spinX = new QDoubleSpinBox(container);
    QDoubleSpinBox *spinY = new QDoubleSpinBox(container);
    QDoubleSpinBox *spins[2] = { spinX, spinY };
    for (int i = 0; i < 2; ++i) {
        spins[i]->setDecimals(4);
        spins[i]->setRange(0.0, 1.0);
        spins[i]->setSingleStep(0.01);
        spins[i]->setKeyboardTracking(false);
        spins[i]->setMinimumWidth(70);
        layout->addWidget(spins[i]);
    }
    spinX->setValue(point.x());
    spinY->setValue(point.y());
    connect(spinX, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this,
            [this, nodeIndex, field, subIndex, spinX, spinY](double) {
                setHandlePos(nodeIndex, field, subIndex, QPointF(spinX->value(), spinY->value()), true);
            });
    connect(spinY, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this,
            [this, nodeIndex, field, subIndex, spinX, spinY](double) {
                setHandlePos(nodeIndex, field, subIndex, QPointF(spinX->value(), spinY->value()), true);
            });
    m_layout->addRow(label, container);
}

void KeyMapEditorForm::addDoubleRow(const QString &label, int nodeIndex, const QString &field, double defaultValue,
                                    int decimals)
{
    QDoubleSpinBox *spin = new QDoubleSpinBox(m_widgetParent);
    spin->setDecimals(decimals);
    spin->setRange(-10000.0, 10000.0);
    spin->setSingleStep(0.1);
    spin->setKeyboardTracking(false);
    const QJsonValue value = scalarValue(nodeIndex, field);
    spin->setValue(value.isDouble() ? value.toDouble() : defaultValue);
    connect(spin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this,
            [this, nodeIndex, field](double v) { setScalarValue(nodeIndex, field, v); });
    m_layout->addRow(label, spin);
}

void KeyMapEditorForm::addIntRow(const QString &label, int nodeIndex, const QString &field, int defaultValue)
{
    QSpinBox *spin = new QSpinBox(m_widgetParent);
    spin->setRange(-100000, 100000);
    spin->setKeyboardTracking(false);
    const QJsonValue value = scalarValue(nodeIndex, field);
    spin->setValue(value.isDouble() ? int(value.toDouble()) : defaultValue);
    connect(spin, QOverload<int>::of(&QSpinBox::valueChanged), this,
            [this, nodeIndex, field](int v) { setScalarValue(nodeIndex, field, v); });
    m_layout->addRow(label, spin);
}

void KeyMapEditorForm::addBoolRow(const QString &label, int nodeIndex, const QString &field, bool defaultValue)
{
    QCheckBox *check = new QCheckBox(m_widgetParent);
    const QJsonValue value = scalarValue(nodeIndex, field);
    check->setChecked(value.isBool() ? value.toBool() : defaultValue);
    connect(check, &QCheckBox::toggled, this,
            [this, nodeIndex, field](bool checked) { setScalarValue(nodeIndex, field, checked); });
    m_layout->addRow(label, check);
}

void KeyMapEditorForm::addComboRow(const QString &label, int nodeIndex, const QString &field,
                                   const QStringList &values, const QString &defaultValue)
{
    QComboBox *combo = new QComboBox(m_widgetParent);
    combo->addItems(values);
    const QJsonValue value = scalarValue(nodeIndex, field);
    const QString current = value.isString() ? value.toString() : defaultValue;
    const int index = combo->findText(current);
    combo->setCurrentIndex(index >= 0 ? index : 0);
    connect(combo, &QComboBox::currentTextChanged, this,
            [this, nodeIndex, field](const QString &text) { setScalarValue(nodeIndex, field, text); });
    m_layout->addRow(label, combo);
}

void KeyMapEditorForm::addModifierRow(const QString &label, int nodeIndex, const QString &field)
{
    const QJsonValue value = scalarValue(nodeIndex, field);
    QStringList current;
    if (value.isString()) {
        current << value.toString();
    } else if (value.isArray()) {
        const QJsonArray array = value.toArray();
        for (const QJsonValue &item : array) {
            if (item.isString()) {
                current << item.toString();
            }
        }
    }

    QWidget *container = new QWidget(m_widgetParent);
    QHBoxLayout *layout = new QHBoxLayout(container);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(8);

    const QStringList keyNames = { QStringLiteral("Key_Shift"), QStringLiteral("Key_Control"), QStringLiteral("Key_Alt") };
    const QStringList texts = { QStringLiteral("Shift"), QStringLiteral("Ctrl"), QStringLiteral("Alt") };
    QVector<QCheckBox *> boxes;
    for (int i = 0; i < keyNames.size(); ++i) {
        QCheckBox *box = new QCheckBox(texts.at(i), container);
        box->setChecked(current.contains(keyNames.at(i)));
        layout->addWidget(box);
        boxes.append(box);
        connect(box, &QCheckBox::toggled, this, [this, nodeIndex, field, boxes, keyNames](bool) {
            QStringList selected;
            for (int j = 0; j < boxes.size(); ++j) {
                if (boxes.at(j)->isChecked()) {
                    selected << keyNames.at(j);
                }
            }
            updateNode(nodeIndex, [field, selected](QJsonObject &n) {
                if (selected.isEmpty()) {
                    n.remove(field);
                } else if (selected.size() == 1) {
                    n.insert(field, selected.first());
                } else {
                    QJsonArray arr;
                    for (const QString &name : selected) {
                        arr.append(name);
                    }
                    n.insert(field, arr);
                }
            });
            refreshParseNow();
        });
    }
    m_layout->addRow(label, container);
}

void KeyMapEditorForm::addGlobalForm(const KeyMapDocument &doc)
{
    m_layout->addRow(new QLabel(QStringLiteral("全局设置"), m_widgetParent));
    addKeyRow(QStringLiteral("映射开关 switchKey"), -1, QStringLiteral("switchKey"), false);
    if (doc.hasMouseMoveMap()) {
        addPointRow(QStringLiteral("视角起点 startPos"), -1, QStringLiteral("mouseMoveMap.startPos"));
        addDoubleRow(QStringLiteral("水平灵敏度 speedRatioX"), -1, QStringLiteral("mouseMoveMap.speedRatioX"), 1.0);
        addDoubleRow(QStringLiteral("垂直灵敏度 speedRatioY"), -1, QStringLiteral("mouseMoveMap.speedRatioY"), 1.0);
    } else {
        m_layout->addRow(new QLabel(QStringLiteral("当前脚本未配置 mouseMoveMap"), m_widgetParent));
    }
}

void KeyMapEditorForm::addNodeForm(const KeyMapDocument &doc, int nodeIndex)
{
    const QJsonObject node = doc.node(nodeIndex);
    const QString type = node.value(QStringLiteral("type")).toString();

    addTextRow(QStringLiteral("备注 comment"), nodeIndex, QStringLiteral("comment"));
    m_layout->addRow(new QLabel(QStringLiteral("类型：%1").arg(KeyMapDocument::typeText(type)), m_widgetParent));

    if (type == QStringLiteral("KMT_CLICK")) {
        addKeyRow(QStringLiteral("绑定按键 key"), nodeIndex, QStringLiteral("key"), false);
        addKeyRow(QStringLiteral("修饰键 modifier"), nodeIndex, QStringLiteral("modifier"), true);
        addPointRow(QStringLiteral("位置 pos"), nodeIndex, QStringLiteral("pos"));
        addDoubleRow(QStringLiteral("触摸半径 radius"), nodeIndex, QStringLiteral("radius"), 0.015, 4);
        addBoolRow(QStringLiteral("释放鼠标 switchMap"), nodeIndex, QStringLiteral("switchMap"));
    } else if (type == QStringLiteral("KMT_CLICK_TWICE")) {
        addKeyRow(QStringLiteral("绑定按键 key"), nodeIndex, QStringLiteral("key"), false);
        addPointRow(QStringLiteral("位置 pos"), nodeIndex, QStringLiteral("pos"));
    } else if (type == QStringLiteral("KMT_CLICK_MULTI")) {
        addKeyRow(QStringLiteral("绑定按键 key"), nodeIndex, QStringLiteral("key"), false);
        addDoubleRow(QStringLiteral("按下时长 pressTime"), nodeIndex, QStringLiteral("pressTime"), 0.0, 2);
        const QJsonArray arr = node.value(QStringLiteral("clickNodes")).toArray();
        for (int i = 0; i < arr.size(); ++i) {
            addPointRow(QStringLiteral("点击点 %1").arg(i + 1), nodeIndex, QStringLiteral("clickNodes"), i);
            const QJsonObject clickNode = arr.at(i).toObject();
            QDoubleSpinBox *spin = new QDoubleSpinBox(m_widgetParent);
            spin->setDecimals(2);
            spin->setRange(-10000.0, 10000.0);
            spin->setSingleStep(10.0);
            spin->setKeyboardTracking(false);
            spin->setValue(clickNode.value(QStringLiteral("delay")).toDouble());
            connect(spin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this,
                    [this, nodeIndex, i](double v) {
                        updateNode(nodeIndex, [i, v](QJsonObject &n) {
                            QJsonArray clicks = n.value(QStringLiteral("clickNodes")).toArray();
                            if (i >= 0 && i < clicks.size()) {
                                QJsonObject c = clicks.at(i).toObject();
                                c.insert(QStringLiteral("delay"), v);
                                clicks.replace(i, c);
                                n.insert(QStringLiteral("clickNodes"), clicks);
                            }
                        });
                    });
            m_layout->addRow(QStringLiteral("延迟 %1 (ms)").arg(i + 1), spin);
        }
        QPushButton *addClickBtn = new QPushButton(QStringLiteral("添加点击点"), m_widgetParent);
        connect(addClickBtn, &QPushButton::clicked, this, [this, nodeIndex]() {
            updateNode(nodeIndex, [](QJsonObject &n) {
                QJsonArray clicks = n.value(QStringLiteral("clickNodes")).toArray();
                QJsonObject c;
                c.insert(QStringLiteral("delay"), 0);
                c.insert(QStringLiteral("pos"), KeyMapDocument::makePos(QPointF(0.5, 0.5)));
                clicks.append(c);
                n.insert(QStringLiteral("clickNodes"), clicks);
            });
            rebuildForm();
        });
        m_layout->addRow(QString(), addClickBtn);
    } else if (type == QStringLiteral("KMT_STEER_WHEEL")) {
        addPointRow(QStringLiteral("中心 centerPos"), nodeIndex, QStringLiteral("centerPos"));
        addKeyRow(QStringLiteral("左键 leftKey"), nodeIndex, QStringLiteral("leftKey"), false);
        addKeyRow(QStringLiteral("右键 rightKey"), nodeIndex, QStringLiteral("rightKey"), false);
        addKeyRow(QStringLiteral("上键 upKey"), nodeIndex, QStringLiteral("upKey"), false);
        addKeyRow(QStringLiteral("下键 downKey"), nodeIndex, QStringLiteral("downKey"), false);
        addDoubleRow(QStringLiteral("左偏移 leftOffset"), nodeIndex, QStringLiteral("leftOffset"), 0.1, 4);
        addDoubleRow(QStringLiteral("右偏移 rightOffset"), nodeIndex, QStringLiteral("rightOffset"), 0.1, 4);
        addDoubleRow(QStringLiteral("上偏移 upOffset"), nodeIndex, QStringLiteral("upOffset"), 0.1, 4);
        addDoubleRow(QStringLiteral("下偏移 downOffset"), nodeIndex, QStringLiteral("downOffset"), 0.1, 4);
        addDoubleRow(QStringLiteral("缩放 scaleRatio"), nodeIndex, QStringLiteral("scaleRatio"), 0.6, 3);
        addBoolRow(QStringLiteral("模拟摇杆 simulateWheel"), nodeIndex, QStringLiteral("simulateWheel"), true);
        addBoolRow(QStringLiteral("持续移动 keepMove"), nodeIndex, QStringLiteral("keepMove"), false);
        addBoolRow(QStringLiteral("固定摇杆 fixedStick"), nodeIndex, QStringLiteral("fixedStick"), false);
        addKeyRow(QStringLiteral("固定键 fixedKey"), nodeIndex, QStringLiteral("fixedKey"), true);
    } else if (type == QStringLiteral("KMT_DRAG")) {
        addKeyRow(QStringLiteral("绑定按键 key"), nodeIndex, QStringLiteral("key"), false);
        addPointRow(QStringLiteral("起点 startPos"), nodeIndex, QStringLiteral("startPos"));
        addPointRow(QStringLiteral("终点 endPos"), nodeIndex, QStringLiteral("endPos"));
    } else if (type == QStringLiteral("KMT_ANDROID_KEY")) {
        addKeyRow(QStringLiteral("绑定按键 key"), nodeIndex, QStringLiteral("key"), false);
        addIntRow(QStringLiteral("安卓键码 androidKey"), nodeIndex, QStringLiteral("androidKey"), 4);
    } else if (type == QStringLiteral("KMT_ROTARY_TABLE")) {
        addKeyRow(QStringLiteral("绑定按键 key"), nodeIndex, QStringLiteral("key"), false);
        addPointRow(QStringLiteral("位置 pos"), nodeIndex, QStringLiteral("pos"));
        addDoubleRow(QStringLiteral("灵敏度 speedRatio"), nodeIndex, QStringLiteral("speedRatio"), 1.0, 3);
        addIntRow(QStringLiteral("延迟 delay"), nodeIndex, QStringLiteral("delay"), 0);
        addDoubleRow(QStringLiteral("触摸半径 radius"), nodeIndex, QStringLiteral("radius"), 0.005, 4);
    } else if (type == QStringLiteral("KMT_PRESS_RELEASE")) {
        addKeyRow(QStringLiteral("绑定按键 key"), nodeIndex, QStringLiteral("key"), false);
        addPointRow(QStringLiteral("按下位置 pressPos"), nodeIndex, QStringLiteral("pressPos"));
        addPointRow(QStringLiteral("抬起位置 releasePos"), nodeIndex, QStringLiteral("releasePos"));
        addBoolRow(QStringLiteral("释放鼠标 switchMap"), nodeIndex, QStringLiteral("switchMap"), true);
    } else if (type == QStringLiteral("KMT_MOBA_WHEEL")) {
        addKeyRow(QStringLiteral("绑定按键 key"), nodeIndex, QStringLiteral("key"), false, QStringLiteral("RightButton"));
        addPointRow(QStringLiteral("轮盘中心 wheelCenterPos"), nodeIndex, QStringLiteral("wheelCenterPos"));
        addPointRow(QStringLiteral("方向中心 characterCenterPos"), nodeIndex,
                    QStringLiteral("characterCenterPos"));
        addPointRow(QStringLiteral("取消施法 skillCancelPos"), nodeIndex, QStringLiteral("skillCancelPos"));
        addKeyRow(QStringLiteral("取消施法键 skillCancelKey"), nodeIndex, QStringLiteral("skillCancelKey"), false);
        addDoubleRow(QStringLiteral("灵敏度 speedRatio"), nodeIndex, QStringLiteral("speedRatio"), 5.0, 3);
        addDoubleRow(QStringLiteral("技能偏移 skillOffset"), nodeIndex, QStringLiteral("skillOffset"), 1.0, 3);
        addComboRow(QStringLiteral("鼠标模式 mouseControlMode"), nodeIndex, QStringLiteral("mouseControlMode"),
                    QStringList() << QStringLiteral("hold") << QStringLiteral("toggle"), QStringLiteral("hold"));
        addKeyRow(QStringLiteral("弹起键 releaseKey"), nodeIndex, QStringLiteral("releaseKey"), true);
        addKeyRow(QStringLiteral("锁存键 latchKey"), nodeIndex, QStringLiteral("latchKey"), true);
        addIntRow(QStringLiteral("方向合并延迟 directionCombineDelay"), nodeIndex,
                  QStringLiteral("directionCombineDelay"), 100);
    } else if (type == QStringLiteral("KMT_MOBA_SKILL")) {
        addKeyRow(QStringLiteral("绑定按键 key"), nodeIndex, QStringLiteral("key"), false);
        addPointRow(QStringLiteral("位置 pos"), nodeIndex, QStringLiteral("pos"));
        const QString ratioField = node.contains(QStringLiteral("speedRatio"))
                                       ? QStringLiteral("speedRatio")
                                       : (node.contains(QStringLiteral("skillRatio")) ? QStringLiteral("skillRatio")
                                                                                      : QStringLiteral("speedRatio"));
        addDoubleRow(QStringLiteral("灵敏度 %1").arg(ratioField), nodeIndex, ratioField, 3.3, 3);
        addBoolRow(QStringLiteral("停止移动 stopMove"), nodeIndex, QStringLiteral("stopMove"));
        addBoolRow(QStringLiteral("快速施法 quickCast"), nodeIndex, QStringLiteral("quickCast"));
        addKeyRow(QStringLiteral("快速施法键 quickCastKey"), nodeIndex, QStringLiteral("quickCastKey"), true);
        addModifierRow(QStringLiteral("快速施法修饰键 quickCastModifier"), nodeIndex, QStringLiteral("quickCastModifier"));
    } else if (type == QStringLiteral("KMT_BURST_CLICK")) {
        addKeyRow(QStringLiteral("绑定按键 key"), nodeIndex, QStringLiteral("key"), false);
        addPointRow(QStringLiteral("位置 pos"), nodeIndex, QStringLiteral("pos"));
        addDoubleRow(QStringLiteral("频率 rate"), nodeIndex, QStringLiteral("rate"), 10.0, 2);
    } else if (type == QStringLiteral("KMT_MOBA_ATTACK")) {
        addKeyRow(QStringLiteral("绑定按键 key"), nodeIndex, QStringLiteral("key"), false, QStringLiteral("LeftButton"));
        const QString attackField = KeyMapDocument::hasPos(node, QStringLiteral("attackPos"))
                                        ? QStringLiteral("attackPos")
                                        : (KeyMapDocument::hasPos(node, QStringLiteral("pos"))
                                               ? QStringLiteral("pos")
                                               : QStringLiteral("attackPos"));
        addPointRow(QStringLiteral("普攻位置 %1").arg(attackField), nodeIndex, attackField);
        addPointRow(QStringLiteral("小兵位置 minionPos"), nodeIndex, QStringLiteral("minionPos"));
        addPointRow(QStringLiteral("拆塔位置 towerPos"), nodeIndex, QStringLiteral("towerPos"));
        addDoubleRow(QStringLiteral("频率 rate"), nodeIndex, QStringLiteral("rate"), 10.0, 2);
        const QString ratioField = node.contains(QStringLiteral("attackRatio"))
                                       ? QStringLiteral("attackRatio")
                                       : (node.contains(QStringLiteral("speedRatio"))
                                              ? QStringLiteral("speedRatio")
                                              : (node.contains(QStringLiteral("skillRatio"))
                                                     ? QStringLiteral("skillRatio")
                                                     : QStringLiteral("skillRatio")));
        addDoubleRow(QStringLiteral("方位灵敏度 %1").arg(ratioField), nodeIndex, ratioField, 3.3, 3);
        const QString dirField = node.contains(QStringLiteral("directionKey"))
                                     ? QStringLiteral("directionKey")
                                     : (node.contains(QStringLiteral("lockKey"))
                                            ? QStringLiteral("lockKey")
                                            : (node.contains(QStringLiteral("mouseDirectionKey"))
                                                   ? QStringLiteral("mouseDirectionKey")
                                                   : QStringLiteral("directionKey")));
        addKeyRow(QStringLiteral("方向键 %1").arg(dirField), nodeIndex, dirField, false,
                  QStringLiteral("Key_Space"));
    } else {
        m_layout->addRow(new QLabel(
            QStringLiteral("该节点类型暂不支持图形化子字段，除备注外请直接编辑 JSON。"), m_widgetParent));
    }
}
