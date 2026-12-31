#include "keymapeditor.h"

#include <QCheckBox>
#include <QComboBox>
#include <QDoubleSpinBox>
#include <QFileInfo>
#include <QFocusEvent>
#include <QFormLayout>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QHideEvent>
#include <QJsonArray>
#include <QKeyEvent>
#include <QKeySequence>
#include <QLabel>
#include <QLineEdit>
#include <QLineF>
#include <QListWidget>
#include <QMessageBox>
#include <QMetaEnum>
#include <QMouseEvent>
#include <QPushButton>
#include <QScreen>
#include <QScrollArea>
#include <QShowEvent>
#include <QSignalBlocker>
#include <QSizePolicy>
#include <QSpinBox>
#include <QStringList>
#include <QTimer>
#include <QVBoxLayout>
#include <cstring>

#include "keymappanelgeometry.h"
#include "keymaprenderer.h"

namespace {

QString keyDisplayName(const QString &name)
{
    if (name.isEmpty()) {
        return QStringLiteral("未设置");
    }
    const QMetaEnum keyEnum = QMetaEnum::fromType<Qt::Key>();
    const int key = keyEnum.keyToValue(name.toLatin1().constData());
    if (key != -1) {
        return QKeySequence(key).toString();
    }
    const QMetaEnum mouseEnum = QMetaEnum::fromType<Qt::MouseButtons>();
    const int button = mouseEnum.keyToValue(name.toLatin1().constData());
    if (button != -1) {
        return KeyMapRenderer::mouseButtonText(button);
    }
    return name;
}

KeyMap::KeyMapType keyMapTypeFromName(const QString &name)
{
    const QMetaEnum typeEnum = QMetaEnum::fromType<KeyMap::KeyMapType>();
    return static_cast<KeyMap::KeyMapType>(typeEnum.keyToValue(name.toLatin1().constData()));
}

} // namespace

// 按键捕获按钮：点击进入捕获态，接收下一次键盘/鼠标按键并发出枚举名（如 Key_A / LeftButton）
class KeyCaptureButton : public QPushButton
{
    Q_OBJECT
public:
    explicit KeyCaptureButton(const QString &text, QWidget *parent = nullptr)
        : QPushButton(text, parent)
    {
        setFocusPolicy(Qt::StrongFocus);
        setToolTip(QStringLiteral("点击后按下要绑定的按键或鼠标键，Esc 取消"));
        connect(this, &QPushButton::clicked, this, [this]() { startCapture(); });
    }

    void setKeyName(const QString &name)
    {
        m_keyName = name;
        setText(keyDisplayName(name));
    }

protected:
    void keyPressEvent(QKeyEvent *event) override
    {
        if (!m_capturing) {
            QPushButton::keyPressEvent(event);
            return;
        }
        if (event->key() == Qt::Key_Escape) {
            stopCapture();
            event->accept();
            return;
        }
        const QString name = KeyMapDocument::capturedKeyName(event->key());
        if (!name.isEmpty()) {
            m_keyName = name;
            stopCapture();
            emit keyCaptured(m_keyName);
        }
        event->accept();
    }

    void mousePressEvent(QMouseEvent *event) override
    {
        if (!m_capturing) {
            QPushButton::mousePressEvent(event);
            return;
        }
        const QString name = KeyMapDocument::capturedMouseName(static_cast<int>(event->button()));
        if (!name.isEmpty()) {
            m_keyName = name;
            stopCapture();
            emit keyCaptured(m_keyName);
        }
        event->accept();
    }

    void focusOutEvent(QFocusEvent *event) override
    {
        if (m_capturing) {
            stopCapture();
        }
        QPushButton::focusOutEvent(event);
    }

signals:
    void keyCaptured(const QString &keyName);

private:
    void startCapture()
    {
        m_capturing = true;
        setText(QStringLiteral("请按键… (Esc 取消)"));
        setFocus(Qt::MouseFocusReason);
    }

    void stopCapture()
    {
        m_capturing = false;
        setText(keyDisplayName(m_keyName));
    }

    QString m_keyName;
    bool m_capturing = false;
};

KeyMapEditorOverlay::KeyMapEditorOverlay(QWidget *parent, const QString &filePath, const QString &scriptText)
    : QWidget(parent)
{
    m_filePath = filePath;
    setObjectName(QStringLiteral("KeyMapEditorOverlay"));
    setFocusPolicy(Qt::StrongFocus);
    setMouseTracking(true);

    QString error;
    if (!m_doc.loadJson(scriptText, &error)) {
        // 正常由调用方保证脚本可解析；兜底生成一份最小可编辑文档
        m_doc.loadJson(QStringLiteral("{\"switchKey\":\"Key_QuoteLeft\",\"keyMapNodes\":[]}"), nullptr);
    }
    m_savedRoot = m_doc.root();

    m_panel = new QWidget(this);
    m_panel->setObjectName(QStringLiteral("KeyMapEditorPanel"));
    m_panel->setAttribute(Qt::WA_StyledBackground, true);
    m_panel->setStyleSheet(QStringLiteral(
        "QWidget#KeyMapEditorPanel { background-color: rgba(28, 30, 36, 240); border: 1px solid #5a5f6a; border-radius: 6px; }"
        "QWidget#KeyMapEditorPanel QLabel { color: #f0f0f0; background: transparent; }"
        "QWidget#KeyMapEditorPanel QLineEdit, QWidget#KeyMapEditorPanel QDoubleSpinBox,"
        "QWidget#KeyMapEditorPanel QSpinBox, QWidget#KeyMapEditorPanel QComboBox {"
        " background: #20232a; color: #f0f0f0; border: 1px solid #555a64; padding: 2px; }"
        "QWidget#KeyMapEditorPanel QPushButton { background: #2f3440; color: #f0f0f0;"
        " border: 1px solid #5a6070; padding: 4px 8px; }"
        "QWidget#KeyMapEditorPanel QPushButton:hover { background: #3b4250; }"
        "QWidget#KeyMapEditorPanel QPushButton:disabled { color: #808080; }"
        "QWidget#KeyMapEditorPanel QListWidget { background: #20232a; color: #f0f0f0; border: 1px solid #555a64; }"
        "QWidget#KeyMapEditorPanel QScrollArea { border: none; background: transparent; }"
        "QWidget#KeyMapEditorPanel QCheckBox { color: #f0f0f0; }"));

    QVBoxLayout *panelLayout = new QVBoxLayout(m_panel);
    panelLayout->setContentsMargins(8, 8, 8, 8);
    panelLayout->setSpacing(6);
    panelLayout->setSizeConstraint(QLayout::SetNoConstraint);

    QHBoxLayout *titleRow = new QHBoxLayout();
    m_titleLabel = new QLabel(m_panel);
    m_titleLabel->setStyleSheet(QStringLiteral("font-weight: bold;"));
    m_titleLabel->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    m_titleLabel->setMinimumWidth(0);
    titleRow->addWidget(m_titleLabel, 1);
    m_collapseBtn = new QPushButton(QStringLiteral("收起"), m_panel);
    m_collapseBtn->setFixedWidth(52);
    titleRow->addWidget(m_collapseBtn);
    panelLayout->addLayout(titleRow);
    updatePanelTitle();

    m_body = new QWidget(m_panel);
    m_body->setStyleSheet(QStringLiteral("background: transparent;"));
    QVBoxLayout *bodyLayout = new QVBoxLayout(m_body);
    bodyLayout->setContentsMargins(0, 0, 0, 0);
    bodyLayout->setSpacing(6);
    panelLayout->addWidget(m_body, 1);

    m_nodeList = new QListWidget(m_body);
    m_nodeList->setFixedHeight(150);
    bodyLayout->addWidget(m_nodeList);

    QHBoxLayout *addRow = new QHBoxLayout();
    m_addType = new QComboBox(m_body);
    const QStringList types = KeyMapDocument::nodeTypeNames();
    for (int i = 0; i < types.size(); ++i) {
        m_addType->addItem(QStringLiteral("%1 (%2)").arg(KeyMapDocument::typeText(types.at(i)), types.at(i)), types.at(i));
    }
    addRow->addWidget(m_addType, 1);
    m_addBtn = new QPushButton(QStringLiteral("添加"), m_body);
    addRow->addWidget(m_addBtn);
    bodyLayout->addLayout(addRow);

    m_deleteBtn = new QPushButton(QStringLiteral("删除选中节点"), m_body);
    bodyLayout->addWidget(m_deleteBtn);

    m_scroll = new QScrollArea(m_body);
    m_scroll->setWidgetResizable(true);
    m_scroll->setFrameShape(QFrame::NoFrame);
    m_formWidget = new QWidget(m_scroll);
    m_formWidget->setStyleSheet(QStringLiteral("background: transparent;"));
    m_formLayout = new QFormLayout(m_formWidget);
    m_formLayout->setContentsMargins(0, 0, 0, 0);
    m_formLayout->setSpacing(6);
    m_scroll->setWidget(m_formWidget);
    bodyLayout->addWidget(m_scroll, 1);

    m_statusLabel = new QLabel(m_body);
    m_statusLabel->setWordWrap(true);
    bodyLayout->addWidget(m_statusLabel);

    QHBoxLayout *buttonRow = new QHBoxLayout();
    m_undoBtn = new QPushButton(QStringLiteral("撤销"), m_body);
    m_saveBtn = new QPushButton(QStringLiteral("保存"), m_body);
    m_closeBtn = new QPushButton(QStringLiteral("关闭"), m_body);
    buttonRow->addWidget(m_undoBtn);
    buttonRow->addWidget(m_saveBtn);
    buttonRow->addWidget(m_closeBtn);
    bodyLayout->addLayout(buttonRow);

    connect(m_collapseBtn, &QPushButton::clicked, this, [this]() {
        setPanelCollapsed(!m_panelCollapsed);
    });

    connect(m_nodeList, &QListWidget::itemClicked, this, [this](QListWidgetItem *item) {
        if (item) {
            onNodeSelected(item->data(Qt::UserRole).toInt());
        }
    });
    connect(m_addBtn, &QPushButton::clicked, this, [this]() {
        const QString type = m_addType->currentData().toString();
        if (type.isEmpty()) {
            return;
        }
        pushUndo();
        const int index = m_doc.addNode(type);
        refreshAfterMutation(false);
        rebuildNodeList();
        selectNode(index);
        refreshParseNow();
    });
    connect(m_deleteBtn, &QPushButton::clicked, this, [this]() {
        if (m_selected < 0 || m_selected >= m_doc.nodeCount()) {
            return;
        }
        pushUndo();
        m_doc.removeNode(m_selected);
        if (m_doc.nodeCount() == 0) {
            m_selected = -1;
        } else if (m_selected >= m_doc.nodeCount()) {
            m_selected = m_doc.nodeCount() - 1;
        }
        rebuildNodeList();
        selectNode(m_selected);
        refreshParseNow();
    });
    connect(m_undoBtn, &QPushButton::clicked, this, [this]() { undo(); });
    connect(m_saveBtn, &QPushButton::clicked, this, [this]() { onSave(); });
    connect(m_closeBtn, &QPushButton::clicked, this, [this]() { onClose(); });

    m_parseTimer = new QTimer(this);
    m_parseTimer->setSingleShot(true);
    m_parseTimer->setInterval(100);
    connect(m_parseTimer, &QTimer::timeout, this, [this]() { refreshParseNow(); });

    refreshParseNow();
    rebuildNodeList();
    selectNode(m_doc.nodeCount() > 0 ? 0 : -1);
    layoutPanel();
}

KeyMapEditorOverlay::~KeyMapEditorOverlay()
{
}

void KeyMapEditorOverlay::setVideoRect(const QRect &rect)
{
    m_videoRect = rect;
    layoutPanel();
    update();
}

bool KeyMapEditorOverlay::isDirty() const
{
    return m_doc.root() != m_savedRoot;
}

void KeyMapEditorOverlay::requestClose()
{
    onClose();
}

void KeyMapEditorOverlay::applyPanelMode(bool outside)
{
    if (!m_panel) {
        return;
    }
    m_panelOutside = outside;
    if (m_panel->isWindow() == outside) {
        return;
    }
    m_panel->hide();
    m_panel->setParent(this, outside ? (Qt::Tool | Qt::FramelessWindowHint) : Qt::Widget);
    if (outside) {
        m_panel->setObjectName(QStringLiteral("KeyMapEditorPanel"));
    }
}

void KeyMapEditorOverlay::setPanelCollapsed(bool collapsed)
{
    m_panelCollapsed = collapsed;
    if (m_collapseBtn) {
        m_collapseBtn->setText(collapsed ? QStringLiteral("展开") : QStringLiteral("收起"));
    }
    if (m_body) {
        m_body->setVisible(!collapsed);
    }
    if (m_panel && m_panel->layout()) {
        m_panel->layout()->activate();
    }
    updatePanelTitle();
    layoutPanel();
}

void KeyMapEditorOverlay::updatePanelTitle()
{
    if (!m_titleLabel) {
        return;
    }
    const QString name = QFileInfo(m_filePath).fileName();
    m_titleLabel->setText(m_panelCollapsed ? QStringLiteral("键位：%1").arg(name)
                                           : QStringLiteral("键位编辑器：%1").arg(name));
}

void KeyMapEditorOverlay::layoutPanel()
{
    if (!m_panel) {
        return;
    }
    QWidget *top = window();
    if (!top) {
        top = this;
    }
    const QPoint overlayOrigin = mapToGlobal(QPoint(0, 0));
    const QRect frameGlobal = top->frameGeometry();
    QRect videoGlobal = QRect(overlayOrigin + m_videoRect.topLeft(), m_videoRect.size());
    if (!m_videoRect.isValid() || m_videoRect.isEmpty()) {
        videoGlobal = top->geometry();
    }

    QScreen *screen = QGuiApplication::screenAt(frameGlobal.center());
    if (!screen) {
        screen = top->screen();
    }
    if (!screen) {
        screen = QGuiApplication::primaryScreen();
    }
    const QRect screenAvailable = screen ? screen->availableGeometry() : frameGlobal;

    KeyMapPanelGeometryInput input;
    input.frameGlobal = frameGlobal;
    input.videoGlobal = videoGlobal;
    input.screenAvailable = screenAvailable;
    input.gap = 8;
    input.margin = 8;
    input.allowOutside = !(top->isFullScreen() || top->isMaximized());
    if (m_panelCollapsed) {
        input.panelSize = QSize(220, 48);
    } else {
        input.panelSize = QSize(qBound(260, frameGlobal.width() * 35 / 100, 340), 0);
    }
    const QVector<Handle> handles = collectAllHandles();
    for (int i = 0; i < handles.size(); ++i) {
        input.handlePositions.append(handles.at(i).pos);
    }

    const KeyMapPanelGeometryResult result = computeKeyMapPanelGeometry(input);
    applyPanelMode(result.outside);
    if (result.outside) {
        m_panel->setGeometry(result.globalGeometry);
    } else {
        m_panel->setGeometry(result.globalGeometry.translated(-overlayOrigin));
    }
    if (isVisible()) {
        if (!m_panel->isVisible()) {
            m_panel->show();
        }
        if (!result.outside) {
            m_panel->raise();
        }
    } else {
        m_panel->hide();
    }
}

void KeyMapEditorOverlay::clearForm()
{
    while (m_formLayout->rowCount() > 0) {
        m_formLayout->removeRow(0);
    }
}

void KeyMapEditorOverlay::rebuildNodeList()
{
    const QSignalBlocker blocker(m_nodeList);
    m_nodeList->clear();

    QListWidgetItem *globalItem = new QListWidgetItem(QStringLiteral("全局设置"), m_nodeList);
    globalItem->setData(Qt::UserRole, -1);

    const int count = m_doc.nodeCount();
    for (int i = 0; i < count; ++i) {
        const QJsonObject node = m_doc.node(i);
        const QString comment = node.value(QStringLiteral("comment")).toString();
        const QString type = node.value(QStringLiteral("type")).toString();
        const QString text = QStringLiteral("%1. %2 [%3]")
                                 .arg(i + 1)
                                 .arg(comment.isEmpty() ? QStringLiteral("未命名") : comment,
                                      KeyMapDocument::typeText(type));
        QListWidgetItem *item = new QListWidgetItem(text, m_nodeList);
        item->setData(Qt::UserRole, i);
    }
    selectNode(m_selected);
}

void KeyMapEditorOverlay::selectNode(int nodeIndex)
{
    if (nodeIndex < -1 || nodeIndex >= m_doc.nodeCount()) {
        nodeIndex = -2;
    }
    m_selected = nodeIndex;
    if (m_nodeList) {
        const QSignalBlocker blocker(m_nodeList);
        m_nodeList->setCurrentRow(nodeIndex + 1);
    }
    m_deleteBtn->setEnabled(nodeIndex >= 0);
    rebuildForm();
    update();
}

void KeyMapEditorOverlay::onNodeSelected(int nodeIndex)
{
    if (nodeIndex != m_selected) {
        selectNode(nodeIndex);
    }
}

void KeyMapEditorOverlay::rebuildForm()
{
    if (!m_formLayout) {
        return;
    }
    clearForm();
    if (m_selected == -2) {
        m_formLayout->addRow(new QLabel(QStringLiteral("在画布或列表中选择一个节点"), m_formWidget));
        return;
    }
    if (m_selected == -1) {
        addGlobalForm();
        return;
    }
    if (m_selected < 0 || m_selected >= m_doc.nodeCount()) {
        m_formLayout->addRow(new QLabel(QStringLiteral("节点不存在"), m_formWidget));
        return;
    }
    addNodeForm(m_selected);
}

void KeyMapEditorOverlay::pushUndo()
{
    m_undoStack.append(m_doc.root());
    if (m_undoStack.size() > 50) {
        m_undoStack.removeFirst();
    }
    if (m_undoBtn) {
        m_undoBtn->setEnabled(!m_undoStack.isEmpty());
    }
}

void KeyMapEditorOverlay::undo()
{
    if (m_undoStack.isEmpty()) {
        return;
    }
    const QJsonObject root = m_undoStack.takeLast();
    m_doc.setRoot(root);
    if (m_selected >= m_doc.nodeCount()) {
        m_selected = m_doc.nodeCount() > 0 ? m_doc.nodeCount() - 1 : -1;
    }
    rebuildNodeList();
    selectNode(m_selected);
    refreshParseNow();
}

void KeyMapEditorOverlay::refreshAfterMutation(bool rebuildFormNeeded)
{
    m_parseDirty = true;
    scheduleParseRefresh();
    if (m_selected >= 0 && m_selected < m_doc.nodeCount() && m_nodeList) {
        const QSignalBlocker blocker(m_nodeList);
        QListWidgetItem *item = m_nodeList->item(m_selected + 1);
        if (item) {
            const QJsonObject node = m_doc.node(m_selected);
            const QString comment = node.value(QStringLiteral("comment")).toString();
            const QString type = node.value(QStringLiteral("type")).toString();
            item->setText(QStringLiteral("%1. %2 [%3]")
                              .arg(m_selected + 1)
                              .arg(comment.isEmpty() ? QStringLiteral("未命名") : comment,
                                   KeyMapDocument::typeText(type)));
        }
    }
    m_deleteBtn->setEnabled(m_selected >= 0);
    update();
    if (rebuildFormNeeded) {
        rebuildForm();
    }
}

QJsonValue KeyMapEditorOverlay::scalarValue(int nodeIndex, const QString &field) const
{
    if (nodeIndex == -1) {
        if (field == QStringLiteral("switchKey")) {
            return m_doc.root().value(QStringLiteral("switchKey"));
        }
        if (field.startsWith(QStringLiteral("mouseMoveMap."))) {
            const QString sub = field.mid(int(strlen("mouseMoveMap.")));
            return m_doc.mouseMoveMap().value(sub);
        }
        return QJsonValue();
    }
    return m_doc.node(nodeIndex).value(field);
}

void KeyMapEditorOverlay::setScalarValue(int nodeIndex, const QString &field, const QJsonValue &value)
{
    pushUndo();
    if (nodeIndex == -1) {
        if (field == QStringLiteral("switchKey")) {
            m_doc.setSwitchKey(value.toString());
        } else if (field.startsWith(QStringLiteral("mouseMoveMap."))) {
            const QString sub = field.mid(int(strlen("mouseMoveMap.")));
            QJsonObject mm = m_doc.mouseMoveMap();
            mm.insert(sub, value);
            m_doc.setMouseMoveMap(mm);
        }
    } else if (nodeIndex >= 0 && nodeIndex < m_doc.nodeCount()) {
        QJsonObject node = m_doc.node(nodeIndex);
        node.insert(field, value);
        m_doc.setNode(nodeIndex, node);
    }
    refreshAfterMutation(false);
}

void KeyMapEditorOverlay::updateNode(int nodeIndex, const std::function<void(QJsonObject &)> &fn)
{
    if (nodeIndex < 0 || nodeIndex >= m_doc.nodeCount()) {
        return;
    }
    pushUndo();
    QJsonObject node = m_doc.node(nodeIndex);
    fn(node);
    m_doc.setNode(nodeIndex, node);
    refreshAfterMutation(false);
}

QVector<KeyMapEditorOverlay::Handle> KeyMapEditorOverlay::collectHandles(int nodeIndex) const
{
    QVector<Handle> handles;
    if (nodeIndex == -1) {
        if (m_doc.hasMouseMoveMap()) {
            const QJsonObject mm = m_doc.mouseMoveMap();
            if (KeyMapDocument::hasPos(mm, QStringLiteral("startPos"))) {
                Handle h;
                h.nodeIndex = -1;
                h.field = QStringLiteral("mouseMoveMap.startPos");
                h.pos = KeyMapDocument::pos(mm, QStringLiteral("startPos"));
                handles.append(h);
            }
        }
        return handles;
    }
    if (nodeIndex < 0 || nodeIndex >= m_doc.nodeCount()) {
        return handles;
    }
    const QJsonObject node = m_doc.node(nodeIndex);
    const QString type = node.value(QStringLiteral("type")).toString();

    auto add = [&](const QString &field, int subIndex = -1) {
        QPointF p;
        if (handlePos(nodeIndex, field, subIndex, &p)) {
            Handle h;
            h.nodeIndex = nodeIndex;
            h.field = field;
            h.subIndex = subIndex;
            h.pos = p;
            handles.append(h);
        }
    };

    if (type == QStringLiteral("KMT_CLICK") || type == QStringLiteral("KMT_CLICK_TWICE")
        || type == QStringLiteral("KMT_ROTARY_TABLE") || type == QStringLiteral("KMT_BURST_CLICK")
        || type == QStringLiteral("KMT_MOBA_SKILL")) {
        add(QStringLiteral("pos"));
    } else if (type == QStringLiteral("KMT_CLICK_MULTI")) {
        const QJsonArray arr = node.value(QStringLiteral("clickNodes")).toArray();
        for (int i = 0; i < arr.size(); ++i) {
            add(QStringLiteral("clickNodes"), i);
        }
    } else if (type == QStringLiteral("KMT_STEER_WHEEL")) {
        add(QStringLiteral("centerPos"));
    } else if (type == QStringLiteral("KMT_DRAG")) {
        add(QStringLiteral("startPos"));
        add(QStringLiteral("endPos"));
    } else if (type == QStringLiteral("KMT_PRESS_RELEASE")) {
        add(QStringLiteral("pressPos"));
        add(QStringLiteral("releasePos"));
    } else if (type == QStringLiteral("KMT_MOBA_WHEEL")) {
        add(QStringLiteral("wheelCenterPos"));
        add(QStringLiteral("characterCenterPos"));
        add(QStringLiteral("skillCancelPos"));
    } else if (type == QStringLiteral("KMT_MOBA_ATTACK")) {
        add(KeyMapDocument::hasPos(node, QStringLiteral("attackPos")) || !KeyMapDocument::hasPos(node, QStringLiteral("pos"))
                ? QStringLiteral("attackPos")
                : QStringLiteral("pos"));
        add(QStringLiteral("minionPos"));
        add(QStringLiteral("towerPos"));
    }
    return handles;
}

QVector<KeyMapEditorOverlay::Handle> KeyMapEditorOverlay::collectAllHandles() const
{
    QVector<Handle> handles = collectHandles(-1);
    for (int i = 0; i < m_doc.nodeCount(); ++i) {
        handles += collectHandles(i);
    }
    return handles;
}

double KeyMapEditorOverlay::handleRadiusPx(const Handle &handle, const QSize &videoSize) const
{
    const double maxSide = qMax(videoSize.width(), videoSize.height());
    const double minSide = qMin(videoSize.width(), videoSize.height());
    double radius = 0.015 * maxSide;
    if (handle.nodeIndex == -1) {
        radius = 0.018 * minSide;
        return qMax<double>(14.0, qRound(radius));
    }
    if (handle.nodeIndex < 0 || handle.nodeIndex >= m_doc.nodeCount()) {
        return 14.0;
    }
    const QJsonObject node = m_doc.node(handle.nodeIndex);
    const QString type = node.value(QStringLiteral("type")).toString();
    if (type == QStringLiteral("KMT_CLICK")) {
        const double normRadius = node.value(QStringLiteral("radius")).toDouble(0.015);
        radius = (normRadius > 0.0 ? normRadius : 0.015) * maxSide;
    } else if (type == QStringLiteral("KMT_CLICK_TWICE") || type == QStringLiteral("KMT_MOBA_SKILL")
               || type == QStringLiteral("KMT_BURST_CLICK")) {
        radius = 0.015 * maxSide;
    } else if (type == QStringLiteral("KMT_CLICK_MULTI")) {
        radius = 0.015 * maxSide;
    } else if (type == QStringLiteral("KMT_STEER_WHEEL")) {
        const double maxOffset = qMax(qMax(node.value(QStringLiteral("leftOffset")).toDouble(0.0),
                                           node.value(QStringLiteral("rightOffset")).toDouble(0.0)),
                                      qMax(node.value(QStringLiteral("upOffset")).toDouble(0.0),
                                           node.value(QStringLiteral("downOffset")).toDouble(0.0)));
        radius = qBound(0.03, maxOffset, 0.2) * maxSide;
    } else if (type == QStringLiteral("KMT_DRAG") || type == QStringLiteral("KMT_PRESS_RELEASE")) {
        radius = 0.018 * maxSide;
    } else if (type == QStringLiteral("KMT_MOBA_WHEEL")) {
        if (handle.field == QStringLiteral("wheelCenterPos")) {
            radius = 0.07 * minSide;
        } else if (handle.field == QStringLiteral("characterCenterPos")) {
            radius = 0.018 * minSide;
        } else if (handle.field == QStringLiteral("skillCancelPos")) {
            radius = 0.028 * minSide;
        } else {
            radius = 0.07 * minSide;
        }
    } else if (type == QStringLiteral("KMT_MOBA_ATTACK")) {
        radius = 0.015 * maxSide;
    } else if (type == QStringLiteral("KMT_ROTARY_TABLE")) {
        const double normRadius = node.value(QStringLiteral("radius")).toDouble(0.005);
        radius = (normRadius > 0.0 ? normRadius : 0.005) * maxSide;
    }
    return qMax<double>(14.0, qRound(radius));
}

bool KeyMapEditorOverlay::handlePos(int nodeIndex, const QString &field, int subIndex, QPointF *pos) const
{
    if (!pos) {
        return false;
    }
    if (nodeIndex == -1) {
        if (field == QStringLiteral("mouseMoveMap.startPos") && m_doc.hasMouseMoveMap()) {
            const QJsonObject mm = m_doc.mouseMoveMap();
            if (!KeyMapDocument::hasPos(mm, QStringLiteral("startPos"))) {
                return false;
            }
            *pos = KeyMapDocument::pos(mm, QStringLiteral("startPos"));
            return true;
        }
        return false;
    }
    if (nodeIndex < 0 || nodeIndex >= m_doc.nodeCount()) {
        return false;
    }
    const QJsonObject node = m_doc.node(nodeIndex);
    if (field == QStringLiteral("clickNodes")) {
        const QJsonArray arr = node.value(QStringLiteral("clickNodes")).toArray();
        if (subIndex < 0 || subIndex >= arr.size()) {
            return false;
        }
        const QJsonObject clickNode = arr.at(subIndex).toObject();
        if (!KeyMapDocument::hasPos(clickNode, QStringLiteral("pos"))) {
            return false;
        }
        *pos = KeyMapDocument::pos(clickNode, QStringLiteral("pos"));
        return true;
    }
    if (!KeyMapDocument::hasPos(node, field)) {
        return false;
    }
    *pos = KeyMapDocument::pos(node, field);
    return true;
}

bool KeyMapEditorOverlay::beginDragPreview(int nodeIndex)
{
    m_dragBaseResult = KeyMap::ParseResult();
    m_dragNodeResult = KeyMap::ParseResult();
    if (nodeIndex == -1) {
        QJsonObject root = m_doc.root();
        if (!root.contains(QStringLiteral("switchKey"))) {
            return false;
        }
        root.remove(QStringLiteral("mouseMoveMap"));
        KeyMapDocument baseDoc;
        baseDoc.setRoot(root);
        m_dragBaseResult = KeyMap::parse(baseDoc.toJson());
        return m_dragBaseResult.ok;
    }
    if (nodeIndex < 0 || nodeIndex >= m_doc.nodeCount()) {
        return false;
    }

    KeyMapDocument baseDoc;
    baseDoc.setRoot(m_doc.root());
    baseDoc.removeNode(nodeIndex);
    m_dragBaseResult = KeyMap::parse(baseDoc.toJson());

    QJsonObject root = m_doc.root();
    QJsonObject singleRoot;
    if (root.contains(QStringLiteral("switchKey"))) {
        singleRoot.insert(QStringLiteral("switchKey"), root.value(QStringLiteral("switchKey")));
    }
    QJsonArray singleNodes;
    singleNodes.append(m_doc.node(nodeIndex));
    singleRoot.insert(QStringLiteral("keyMapNodes"), singleNodes);
    KeyMapDocument nodeDoc;
    nodeDoc.setRoot(singleRoot);
    m_dragNodeResult = KeyMap::parse(nodeDoc.toJson());
    return m_dragBaseResult.ok && m_dragNodeResult.ok;
}

void KeyMapEditorOverlay::updateDragPreview(int nodeIndex, const QString &field, int subIndex)
{
    if (nodeIndex < 0 || nodeIndex >= m_doc.nodeCount() || !m_dragNodeResult.ok) {
        return;
    }
    QPointF pos;
    if (!handlePos(nodeIndex, field, subIndex, &pos)) {
        return;
    }
    const QJsonObject node = m_doc.node(nodeIndex);
    const KeyMap::KeyMapType type = keyMapTypeFromName(node.value(QStringLiteral("type")).toString());
    const QVector<const KeyMap::KeyMapNode *> nodes = m_dragNodeResult.keyMap.nodesOfType(type);
    if (nodes.isEmpty()) {
        return;
    }
    // m_dragNodeResult 是编辑器自己持有的解析结果副本，仅用于拖拽期实时预览；
    // 位置改动不影响 KeyMap 的反查表，拖拽结束后仍以重新 parse 的结果为准。
    KeyMap::KeyMapNode *parsed = const_cast<KeyMap::KeyMapNode *>(nodes.first());
    switch (parsed->type) {
    case KeyMap::KMT_CLICK:
        parsed->data.click.keyNode.pos = pos;
        break;
    case KeyMap::KMT_CLICK_TWICE:
        parsed->data.clickTwice.keyNode.pos = pos;
        break;
    case KeyMap::KMT_CLICK_MULTI:
        if (field == QStringLiteral("clickNodes") && subIndex >= 0
            && subIndex < parsed->data.clickMulti.keyNode.delayClickNodesCount) {
            parsed->data.clickMulti.keyNode.delayClickNodes[subIndex].pos = pos;
        }
        break;
    case KeyMap::KMT_STEER_WHEEL:
        parsed->data.steerWheel.centerPos = pos;
        break;
    case KeyMap::KMT_DRAG:
        if (field == QStringLiteral("startPos")) {
            parsed->data.drag.keyNode.pos = pos;
        } else if (field == QStringLiteral("endPos")) {
            parsed->data.drag.keyNode.extendPos = pos;
        }
        break;
    case KeyMap::KMT_ROTARY_TABLE:
        parsed->data.rotaryTable.keyNode.pos = pos;
        break;
    case KeyMap::KMT_PRESS_RELEASE:
        if (field == QStringLiteral("pressPos")) {
            parsed->data.pressRelease.pressPos = pos;
        } else if (field == QStringLiteral("releasePos")) {
            parsed->data.pressRelease.releasePos = pos;
        }
        break;
    case KeyMap::KMT_MOBA_WHEEL:
        if (field == QStringLiteral("wheelCenterPos")) {
            parsed->data.mobaWheel.wheelPos = pos;
        } else if (field == QStringLiteral("characterCenterPos")) {
            parsed->data.mobaWheel.centerPos = pos;
        } else if (field == QStringLiteral("skillCancelPos")) {
            parsed->data.mobaWheel.cancelSkill.pos = pos;
        }
        break;
    case KeyMap::KMT_MOBA_SKILL:
        parsed->data.mobaSkill.keyNode.pos = pos;
        break;
    case KeyMap::KMT_BURST_CLICK:
        parsed->data.burstClick.keyNode.pos = pos;
        break;
    case KeyMap::KMT_MOBA_ATTACK:
        if (field == QStringLiteral("attackPos") || field == QStringLiteral("pos")) {
            parsed->data.mobaAttack.attackPos = pos;
        } else if (field == QStringLiteral("minionPos")) {
            parsed->data.mobaAttack.minionPos = pos;
        } else if (field == QStringLiteral("towerPos")) {
            parsed->data.mobaAttack.towerPos = pos;
        }
        break;
    default:
        break;
    }
}

void KeyMapEditorOverlay::setHandlePos(int nodeIndex, const QString &field, int subIndex, const QPointF &pos,
                                       bool pushUndoFlag)
{
    const QPointF clamped = KeyMapDocument::clampPos(pos);
    if (pushUndoFlag) {
        pushUndo();
    }
    if (nodeIndex == -1) {
        if (field == QStringLiteral("mouseMoveMap.startPos")) {
            QJsonObject mm = m_doc.mouseMoveMap();
            mm.insert(QStringLiteral("startPos"), KeyMapDocument::makePos(clamped));
            m_doc.setMouseMoveMap(mm);
        }
    } else if (nodeIndex >= 0 && nodeIndex < m_doc.nodeCount()) {
        QJsonObject node = m_doc.node(nodeIndex);
        if (field == QStringLiteral("clickNodes")) {
            QJsonArray arr = node.value(QStringLiteral("clickNodes")).toArray();
            if (subIndex >= 0 && subIndex < arr.size()) {
                QJsonObject clickNode = arr.at(subIndex).toObject();
                clickNode.insert(QStringLiteral("pos"), KeyMapDocument::makePos(clamped));
                arr.replace(subIndex, clickNode);
                node.insert(QStringLiteral("clickNodes"), arr);
            }
        } else {
            KeyMapDocument::setPos(node, field, clamped);
        }
        m_doc.setNode(nodeIndex, node);
    }
    if (m_dragging) {
        if (!m_dragPreviewActive) {
            refreshParseNow();
        } else {
            update();
        }
    } else {
        refreshAfterMutation(false);
    }
}

QLineEdit *KeyMapEditorOverlay::addTextRow(const QString &label, int nodeIndex, const QString &field)
{
    QLineEdit *edit = new QLineEdit(scalarValue(nodeIndex, field).toString(), m_formWidget);
    connect(edit, &QLineEdit::textEdited, this, [this, nodeIndex, field](const QString &text) {
        setScalarValue(nodeIndex, field, text);
    });
    m_formLayout->addRow(label, edit);
    return edit;
}

void KeyMapEditorOverlay::addKeyRow(const QString &label, int nodeIndex, const QString &field, bool optional,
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
    KeyCaptureButton *button = new KeyCaptureButton(keyDisplayName(current), m_formWidget);
    connect(button, &KeyCaptureButton::keyCaptured, this, [this, nodeIndex, field](const QString &keyName) {
        setScalarValue(nodeIndex, field, keyName);
        refreshParseNow();
    });
    m_formLayout->addRow(label, button);
}

void KeyMapEditorOverlay::addPointRow(const QString &label, int nodeIndex, const QString &field, int subIndex)
{
    QPointF point(0.5, 0.5);
    if (!handlePos(nodeIndex, field, subIndex, &point)) {
        point = QPointF(0.5, 0.5);
    }
    QWidget *container = new QWidget(m_formWidget);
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
    m_formLayout->addRow(label, container);
}

void KeyMapEditorOverlay::addDoubleRow(const QString &label, int nodeIndex, const QString &field, double defaultValue,
                                       int decimals)
{
    QDoubleSpinBox *spin = new QDoubleSpinBox(m_formWidget);
    spin->setDecimals(decimals);
    spin->setRange(-10000.0, 10000.0);
    spin->setSingleStep(0.1);
    spin->setKeyboardTracking(false);
    const QJsonValue value = scalarValue(nodeIndex, field);
    spin->setValue(value.isDouble() ? value.toDouble() : defaultValue);
    connect(spin, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this,
            [this, nodeIndex, field](double v) { setScalarValue(nodeIndex, field, v); });
    m_formLayout->addRow(label, spin);
}

void KeyMapEditorOverlay::addIntRow(const QString &label, int nodeIndex, const QString &field, int defaultValue)
{
    QSpinBox *spin = new QSpinBox(m_formWidget);
    spin->setRange(-100000, 100000);
    spin->setKeyboardTracking(false);
    const QJsonValue value = scalarValue(nodeIndex, field);
    spin->setValue(value.isDouble() ? int(value.toDouble()) : defaultValue);
    connect(spin, QOverload<int>::of(&QSpinBox::valueChanged), this,
            [this, nodeIndex, field](int v) { setScalarValue(nodeIndex, field, v); });
    m_formLayout->addRow(label, spin);
}

void KeyMapEditorOverlay::addBoolRow(const QString &label, int nodeIndex, const QString &field, bool defaultValue)
{
    QCheckBox *check = new QCheckBox(m_formWidget);
    const QJsonValue value = scalarValue(nodeIndex, field);
    check->setChecked(value.isBool() ? value.toBool() : defaultValue);
    connect(check, &QCheckBox::toggled, this,
            [this, nodeIndex, field](bool checked) { setScalarValue(nodeIndex, field, checked); });
    m_formLayout->addRow(label, check);
}

void KeyMapEditorOverlay::addComboRow(const QString &label, int nodeIndex, const QString &field,
                                      const QStringList &values, const QString &defaultValue)
{
    QComboBox *combo = new QComboBox(m_formWidget);
    combo->addItems(values);
    const QJsonValue value = scalarValue(nodeIndex, field);
    const QString current = value.isString() ? value.toString() : defaultValue;
    const int index = combo->findText(current);
    combo->setCurrentIndex(index >= 0 ? index : 0);
    connect(combo, &QComboBox::currentTextChanged, this,
            [this, nodeIndex, field](const QString &text) { setScalarValue(nodeIndex, field, text); });
    m_formLayout->addRow(label, combo);
}

void KeyMapEditorOverlay::addGlobalForm()
{
    m_formLayout->addRow(new QLabel(QStringLiteral("全局设置"), m_formWidget));
    addKeyRow(QStringLiteral("映射开关 switchKey"), -1, QStringLiteral("switchKey"), false);
    if (m_doc.hasMouseMoveMap()) {
        addPointRow(QStringLiteral("视角起点 startPos"), -1, QStringLiteral("mouseMoveMap.startPos"));
        addDoubleRow(QStringLiteral("水平灵敏度 speedRatioX"), -1, QStringLiteral("mouseMoveMap.speedRatioX"), 1.0);
        addDoubleRow(QStringLiteral("垂直灵敏度 speedRatioY"), -1, QStringLiteral("mouseMoveMap.speedRatioY"), 1.0);
    } else {
        m_formLayout->addRow(new QLabel(QStringLiteral("当前脚本未配置 mouseMoveMap"), m_formWidget));
    }
}

void KeyMapEditorOverlay::addNodeForm(int nodeIndex)
{
    const QJsonObject node = m_doc.node(nodeIndex);
    const QString type = node.value(QStringLiteral("type")).toString();

    addTextRow(QStringLiteral("备注 comment"), nodeIndex, QStringLiteral("comment"));
    m_formLayout->addRow(new QLabel(QStringLiteral("类型：%1").arg(KeyMapDocument::typeText(type)), m_formWidget));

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
            QDoubleSpinBox *spin = new QDoubleSpinBox(m_formWidget);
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
            m_formLayout->addRow(QStringLiteral("延迟 %1 (ms)").arg(i + 1), spin);
        }
        QPushButton *addClickBtn = new QPushButton(QStringLiteral("添加点击点"), m_formWidget);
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
        m_formLayout->addRow(QString(), addClickBtn);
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
        m_formLayout->addRow(new QLabel(
            QStringLiteral("该节点类型暂不支持图形化子字段，除备注外请直接编辑 JSON。"), m_formWidget));
    }
}

void KeyMapEditorOverlay::updateStatus()
{
    if (!m_statusLabel) {
        return;
    }
    if (!m_parseResult.ok) {
        m_statusLabel->setStyleSheet(QStringLiteral("color: #ff6b6b;"));
        m_statusLabel->setText(QStringLiteral("校验失败：%1").arg(m_parseResult.error));
    } else if (!m_parseResult.warnings.isEmpty()) {
        m_statusLabel->setStyleSheet(QStringLiteral("color: #ffd166;"));
        m_statusLabel->setText(QStringLiteral("有 %1 条警告：%2")
                                   .arg(m_parseResult.warnings.size())
                                   .arg(m_parseResult.warnings.first()));
    } else {
        m_statusLabel->setStyleSheet(QStringLiteral("color: #6fe3a1;"));
        m_statusLabel->setText(isDirty() ? QStringLiteral("校验通过（未保存）") : QStringLiteral("校验通过"));
    }
}

void KeyMapEditorOverlay::refreshParseNow()
{
    if (m_parseTimer) {
        m_parseTimer->stop();
    }
    m_parseDirty = false;
    m_parseRoot = m_doc.root();
    m_parseResult = KeyMap::parse(m_doc.toJson());
    updateStatus();
    update();
}

void KeyMapEditorOverlay::scheduleParseRefresh()
{
    if (m_parseTimer && !m_parseTimer->isActive()) {
        m_parseTimer->start();
    }
}

void KeyMapEditorOverlay::onSave()
{
    QString error;
    if (!m_doc.saveFile(m_filePath, &error)) {
        QMessageBox::warning(this, QStringLiteral("保存失败"), error);
        return;
    }
    m_savedRoot = m_doc.root();
    refreshParseNow();
    updateStatus();
    emit scriptSaved(m_filePath, m_doc.toJson());
}

void KeyMapEditorOverlay::onClose()
{
    if (isDirty()) {
        const QMessageBox::StandardButton button = QMessageBox::question(
            this, QStringLiteral("关闭编辑器"), QStringLiteral("有未保存的修改，确定放弃吗？"),
            QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
        if (button != QMessageBox::Yes) {
            return;
        }
    }
    emit closed();
}

void KeyMapEditorOverlay::resizeEvent(QResizeEvent *event)
{
    QWidget::resizeEvent(event);
    layoutPanel();
}

void KeyMapEditorOverlay::showEvent(QShowEvent *event)
{
    QWidget::showEvent(event);
    layoutPanel();
}

void KeyMapEditorOverlay::hideEvent(QHideEvent *event)
{
    QWidget::hideEvent(event);
    if (m_panel) {
        m_panel->hide();
    }
}

void KeyMapEditorOverlay::paintEvent(QPaintEvent *event)
{
    Q_UNUSED(event)
    QPainter painter(this);
    if (m_videoRect.isEmpty()) {
        return;
    }
    painter.fillRect(m_videoRect, QColor(0, 0, 0, 55));

    painter.save();
    painter.setClipRect(m_videoRect);
    painter.translate(m_videoRect.topLeft());
    const QSize videoSize = m_videoRect.size();
    if (m_dragPreviewActive) {
        // 拖拽中：其余节点用不含选中节点的底图，选中节点用原地更新位置的预览层，
        // 避免每次鼠标移动都整份 parse + 写日志，保证绘制与选中圈同步刷新
        if (m_dragBaseResult.ok) {
            KeyMapRenderer::paint(painter, videoSize, m_dragBaseResult.keyMap);
        }
        if (m_dragNode >= 0 && m_dragNodeResult.ok) {
            KeyMapRenderer::paint(painter, videoSize, m_dragNodeResult.keyMap);
        }
        if (m_dragNode == -1) {
            QPointF pos;
            if (handlePos(-1, m_dragField, -1, &pos)) {
                const QPointF center(pos.x() * videoSize.width(), pos.y() * videoSize.height());
                const int radius = qMax(6, qRound(0.018 * qMin(videoSize.width(), videoSize.height())));
                painter.setPen(QPen(QColor(80, 180, 255, 255), 2));
                painter.setBrush(QBrush(QColor(0, 0, 0, 100)));
                painter.drawEllipse(center, radius, radius);
                painter.setPen(QPen(QColor(80, 180, 255, 230)));
                painter.setBrush(Qt::NoBrush);
                painter.drawText(QRect(qRound(center.x()) - 60, qRound(center.y()) + radius + 2, 120, 20),
                                 Qt::AlignCenter, QStringLiteral("视角起点"));
            }
        }
    } else if (m_parseResult.ok) {
        KeyMapRenderer::paint(painter, videoSize, m_parseResult.keyMap);
    }
    painter.restore();

    painter.save();
    painter.setRenderHint(QPainter::Antialiasing);
    // 选中态高亮直接贴合节点自身的可点击区域，不再叠画同心小圆点
    if (m_selected >= -1) {
        const QVector<Handle> selectedHandles = collectHandles(m_selected);
        const QSize videoSize = m_videoRect.size();
        for (int i = 0; i < selectedHandles.size(); ++i) {
            const Handle &h = selectedHandles.at(i);
            const QPointF p = m_videoRect.topLeft()
                              + QPointF(h.pos.x() * m_videoRect.width(), h.pos.y() * m_videoRect.height());
            const double radius = handleRadiusPx(h, videoSize) + 1.0;
            painter.setPen(QPen(QColor(255, 214, 10, 255), 3));
            painter.setBrush(QBrush(QColor(255, 214, 10, 36)));
            painter.drawEllipse(p, radius, radius);
        }
    }
    painter.restore();

    // 顶部提示
    painter.save();
    painter.setPen(QPen(QColor(255, 255, 255, 230)));
    painter.setBrush(QBrush(QColor(0, 0, 0, 150)));
    const QRect hintRect(m_videoRect.left() + 8, m_videoRect.top() + 8, 460, 26);
    painter.drawRect(hintRect);
    painter.drawText(hintRect.adjusted(6, 0, -6, 0), Qt::AlignVCenter | Qt::AlignLeft,
                     QStringLiteral("编辑模式：点击或拖动按键区域调整位置，右侧面板绑定按键与参数"));
    painter.restore();
}

void KeyMapEditorOverlay::mousePressEvent(QMouseEvent *event)
{
    event->accept();
    if (event->button() != Qt::LeftButton || !m_videoRect.contains(event->pos())) {
        return;
    }

    const QVector<Handle> handles = collectAllHandles();
    const QPointF mousePos = event->pos();
    const QSize videoSize = m_videoRect.size();
    int best = -1;
    double bestDistance = 0.0;
    for (int i = 0; i < handles.size(); ++i) {
        const Handle &h = handles.at(i);
        const QPointF p = m_videoRect.topLeft()
                          + QPointF(h.pos.x() * m_videoRect.width(), h.pos.y() * m_videoRect.height());
        const double distance = QLineF(mousePos, p).length();
        if (distance > handleRadiusPx(h, videoSize)) {
            continue;
        }
        if (best < 0 || distance < bestDistance) {
            bestDistance = distance;
            best = i;
        }
    }
    if (best < 0) {
        selectNode(-2);
        event->accept();
        return;
    }
    const Handle hit = handles.at(best);
    const QPointF norm((mousePos.x() - m_videoRect.left()) / double(m_videoRect.width()),
                       (mousePos.y() - m_videoRect.top()) / double(m_videoRect.height()));
    m_dragging = true;
    m_dragUndoPushed = false;
    m_dragPreviewPrepared = false;
    m_dragPreviewActive = false;
    m_dragNode = hit.nodeIndex;
    m_dragField = hit.field;
    m_dragSubIndex = hit.subIndex;
    m_dragOffset = hit.pos - norm;
    if (m_selected != m_dragNode) {
        selectNode(m_dragNode);
    }
    event->accept();
}

void KeyMapEditorOverlay::mouseMoveEvent(QMouseEvent *event)
{
    event->accept();
    if (!m_dragging) {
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
        m_dragPreviewActive = beginDragPreview(m_dragNode);
    }
    setHandlePos(m_dragNode, m_dragField, m_dragSubIndex, target, !m_dragUndoPushed);
    if (m_dragPreviewActive && m_dragNode >= 0) {
        updateDragPreview(m_dragNode, m_dragField, m_dragSubIndex);
    }
    update();
    m_dragUndoPushed = true;
    event->accept();
}

void KeyMapEditorOverlay::mouseReleaseEvent(QMouseEvent *event)
{
    event->accept();
    if (m_dragging && event->button() == Qt::LeftButton) {
        m_dragging = false;
        m_dragPreviewPrepared = false;
        m_dragPreviewActive = false;
        rebuildForm();
        refreshParseNow();
    }
}

void KeyMapEditorOverlay::keyPressEvent(QKeyEvent *event)
{
    if (event->key() == Qt::Key_Escape) {
        onClose();
        event->accept();
        return;
    }
    if (event->matches(QKeySequence::Undo)) {
        undo();
        event->accept();
        return;
    }
    QWidget::keyPressEvent(event);
}

QString KeyMapEditorOverlay::displayKeyName(const QString &name)
{
    return keyDisplayName(name);
}

#include "keymapeditor.moc"
