#include "keymapeditor.h"

#include <QComboBox>
#include <QAction>
#include <QEvent>
#include <QFileInfo>
#include <QFormLayout>
#include <QFrame>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QHideEvent>
#include <QKeyEvent>
#include <QKeySequence>
#include <QLabel>
#include <QLineF>
#include <QListWidget>
#include <QMenu>
#include <QMessageBox>
#include <QMouseEvent>
#include <QMetaEnum>
#include <QPushButton>
#include <QScreen>
#include <QScrollArea>
#include <QSet>
#include <QShowEvent>
#include <QSignalBlocker>
#include <QSizePolicy>
#include <QTimer>
#include <QVBoxLayout>
#include <cstring>

#include "keymapeditorform.h"
#include "keymapeditorhandles.h"
#include "keymappanelgeometry.h"
#include "keymaprenderer.h"

namespace {
const double kDragStartThreshold = 3.0;

KeyMap::KeyMapType keyMapTypeFromName(const QString &name)
{
    const QMetaEnum typeEnum = QMetaEnum::fromType<KeyMap::KeyMapType>();
    return static_cast<KeyMap::KeyMapType>(typeEnum.keyToValue(name.toLatin1().constData()));
}
}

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

    QScrollArea *scroll = new QScrollArea(m_body);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    QWidget *formWidget = new QWidget(scroll);
    formWidget->setStyleSheet(QStringLiteral("background: transparent;"));
    QFormLayout *formLayout = new QFormLayout(formWidget);
    formLayout->setContentsMargins(0, 0, 0, 0);
    formLayout->setSpacing(6);
    scroll->setWidget(formWidget);
    bodyLayout->addWidget(scroll, 1);

    KeyMapEditorForm::Callbacks formCallbacks;
    formCallbacks.readValue = [this](int nodeIndex, const QString &field) { return scalarValue(nodeIndex, field); };
    formCallbacks.writeValue = [this](int nodeIndex, const QString &field, const QJsonValue &value) {
        setScalarValue(nodeIndex, field, value);
    };
    formCallbacks.updateNode = [this](int nodeIndex, const std::function<void(QJsonObject &)> &fn) {
        updateNode(nodeIndex, fn);
    };
    formCallbacks.readPoint = [this](int nodeIndex, const QString &field, int subIndex, QPointF *pos) {
        return KeyMapEditorHandles::position(m_doc, nodeIndex, field, subIndex, pos);
    };
    formCallbacks.writePoint = [this](int nodeIndex, const QString &field, int subIndex, const QPointF &pos,
                                      bool pushUndo) {
        setHandlePos(nodeIndex, field, subIndex, pos, pushUndo);
    };
    formCallbacks.refreshParse = [this]() { refreshParseNow(); };
    formCallbacks.rebuildForm = [this]() { rebuildForm(); };
    m_form = std::make_unique<KeyMapEditorForm>(formLayout, formWidget, std::move(formCallbacks), this);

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
    const QVector<KeyMapEditorHandle> handles = KeyMapEditorHandles::collectAll(m_doc);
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
    if (!m_form) {
        return;
    }
    m_form->clear();
    if (m_selected == -2) {
        m_form->addPlaceholder(QStringLiteral("在画布或列表中选择一个节点"));
        return;
    }
    if (m_selected == -1) {
        m_form->buildGlobal(m_doc);
        return;
    }
    if (m_selected < 0 || m_selected >= m_doc.nodeCount()) {
        m_form->addPlaceholder(QStringLiteral("节点不存在"));
        return;
    }
    m_form->buildNode(m_doc, m_selected);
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

void KeyMapEditorOverlay::setHandlePos(int nodeIndex, const QString &field, int subIndex, const QPointF &pos,
                                       bool pushUndoFlag)
{
    if (pushUndoFlag) {
        pushUndo();
    }
    KeyMapEditorHandles::setPosition(m_doc, nodeIndex, field, subIndex, pos);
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

void KeyMapEditorOverlay::leaveEvent(QEvent *event)
{
    QWidget::leaveEvent(event);
    clearHoverState();
}

QVector<KeyMapEditorHandle> KeyMapEditorOverlay::hitTestAnchors(const QPointF &widgetPos) const
{
    const QVector<KeyMapEditorHandle> handles = KeyMapEditorHandles::collectAll(m_doc);
    const QSize videoSize = m_videoRect.size();
    QVector<KeyMapHitAnchor> anchors;
    anchors.reserve(handles.size());
    for (int i = 0; i < handles.size(); ++i) {
        KeyMapHitAnchor anchor;
        anchor.nodeIndex = handles.at(i).nodeIndex;
        anchor.field = handles.at(i).field;
        anchor.subIndex = handles.at(i).subIndex;
        anchor.pos = handles.at(i).pos;
        anchor.radiusPx = KeyMapEditorHandles::radiusPx(m_doc, handles.at(i), videoSize);
        anchor.order = i;
        anchors.append(anchor);
    }

    const QVector<KeyMapHitCandidate> candidates =
        keyMapHitCandidates(widgetPos, m_videoRect, anchors, m_selected);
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

void KeyMapEditorOverlay::updateHoverState(const QPointF &widgetPos)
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

void KeyMapEditorOverlay::clearHoverState()
{
    if (m_hasHover || m_hoverCount != 0) {
        m_hasHover = false;
        m_hoverCount = 0;
        update();
    }
}

const KeyMap::KeyMapNode *KeyMapEditorOverlay::selectedTopNode() const
{
    if (m_selected < 0 || m_selected >= m_doc.nodeCount() || !m_parseResult.ok) {
        return nullptr;
    }
    const QString typeName = m_doc.node(m_selected).value(QStringLiteral("type")).toString();
    const KeyMap::KeyMapType type = keyMapTypeFromName(typeName);
    if (type == KeyMap::KMT_INVALID || type == KeyMap::KMT_MOUSE_MOVE) {
        return nullptr;
    }
    // KeyMap 解析时按 JSON 顺序收集同类型节点；若该类型全部校验通过，可按同类型序号定位节点
    int ordinal = 0;
    int total = 0;
    const int count = m_doc.nodeCount();
    for (int i = 0; i < count; ++i) {
        if (m_doc.node(i).value(QStringLiteral("type")).toString() == typeName) {
            if (i < m_selected) {
                ++ordinal;
            }
            ++total;
        }
    }
    const QVector<const KeyMap::KeyMapNode *> list = m_parseResult.keyMap.nodesOfType(type);
    if (list.size() != total || ordinal < 0 || ordinal >= list.size()) {
        return nullptr;
    }
    return list.at(ordinal);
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
            if (KeyMapEditorHandles::position(m_doc, -1, m_dragField, -1, &pos)) {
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
        const KeyMap::KeyMapNode *topNode = selectedTopNode();
        if (topNode) {
            KeyMapRenderer::paintWithTopNode(painter, videoSize, m_parseResult.keyMap, topNode);
        } else {
            KeyMapRenderer::paint(painter, videoSize, m_parseResult.keyMap);
        }
    }
    painter.restore();

    painter.save();
    painter.setRenderHint(QPainter::Antialiasing);
    // 选中态高亮直接贴合节点自身的可点击区域，不再叠画同心小圆点
    if (m_selected >= -1) {
        const QVector<KeyMapEditorHandle> selectedHandles = KeyMapEditorHandles::collect(m_doc, m_selected);
        const QSize videoSize = m_videoRect.size();
        for (int i = 0; i < selectedHandles.size(); ++i) {
            const KeyMapEditorHandle &h = selectedHandles.at(i);
            const QPointF p = m_videoRect.topLeft()
                              + QPointF(h.pos.x() * m_videoRect.width(), h.pos.y() * m_videoRect.height());
            const double radius = KeyMapEditorHandles::radiusPx(m_doc, h, videoSize) + 1.0;
            painter.setPen(QPen(QColor(255, 214, 10, 255), 3));
            painter.setBrush(QBrush(QColor(255, 214, 10, 36)));
            painter.drawEllipse(p, radius, radius);
        }
    }
    painter.restore();

    // 悬停预览：高亮当前第一候选，重叠时显示候选数量徽标
    if (m_hasHover && !m_dragging && !m_pressed) {
        const QPointF hoverPoint = m_videoRect.topLeft()
                                   + QPointF(m_hoverHandle.pos.x() * m_videoRect.width(),
                                             m_hoverHandle.pos.y() * m_videoRect.height());
        const double hoverRadius = KeyMapEditorHandles::radiusPx(m_doc, m_hoverHandle, m_videoRect.size()) + 2.0;
        painter.save();
        painter.setRenderHint(QPainter::Antialiasing);
        painter.setPen(QPen(QColor(120, 220, 255, 220), 2));
        painter.setBrush(Qt::NoBrush);
        painter.drawEllipse(hoverPoint, hoverRadius, hoverRadius);
        if (m_hoverCount > 1) {
            const QPointF badgeCenter(hoverPoint.x() + hoverRadius * 0.72, hoverPoint.y() - hoverRadius * 0.72);
            painter.setPen(QPen(QColor(40, 40, 40, 255), 1));
            painter.setBrush(QBrush(QColor(255, 214, 10, 235)));
            painter.drawEllipse(badgeCenter, 11, 11);
            painter.setPen(QPen(QColor(20, 20, 20, 255)));
            painter.drawText(QRect(qRound(badgeCenter.x()) - 11, qRound(badgeCenter.y()) - 11, 22, 22),
                             Qt::AlignCenter, QString::number(m_hoverCount));
        }
        painter.restore();
    }

    // 顶部提示
    painter.save();
    painter.setPen(QPen(QColor(255, 255, 255, 230)));
    painter.setBrush(QBrush(QColor(0, 0, 0, 150)));
    const QRect hintRect(m_videoRect.left() + 8, m_videoRect.top() + 8, 460, 26);
    painter.drawRect(hintRect);
    painter.drawText(hintRect.adjusted(6, 0, -6, 0), Qt::AlignVCenter | Qt::AlignLeft,
                     QStringLiteral("编辑模式：点击或拖动按键区域调整位置，右侧面板绑定按键与参数"));
    if (m_hasHover && m_hoverCount > 1) {
        const QRect overlapRect(hintRect.left(), hintRect.bottom() + 4, 360, 26);
        painter.setPen(QPen(QColor(255, 214, 10, 230)));
        painter.setBrush(QBrush(QColor(0, 0, 0, 170)));
        painter.drawRect(overlapRect);
        painter.drawText(overlapRect.adjusted(6, 0, -6, 0), Qt::AlignVCenter | Qt::AlignLeft,
                         QStringLiteral("此处有 %1 个重叠按键，再次点击或 Alt+点击切换").arg(m_hoverCount));
    }
    painter.restore();
}

void KeyMapEditorOverlay::mousePressEvent(QMouseEvent *event)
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
            const QJsonObject node = m_doc.node(nodeIndex);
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
            selectNode(selected->data().toInt());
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
        selectNode(-2);
        return;
    }

    // 同一位置重复点击时，在当前重叠候选之间循环切换；否则按优先级选首候选
    const bool sameSpot = m_hasLastClick && QLineF(mousePos, m_lastClickPos).length() <= 8.0
                          && m_cycleHandles.size() > 1 && m_cycleIndex >= 0
                          && m_cycleIndex < m_cycleHandles.size()
                          && m_cycleHandles.at(m_cycleIndex).nodeIndex == m_selected;
    int chosenIndex = 0;
    KeyMapEditorHandle chosen;
    if (sameSpot) {
        chosenIndex = m_cycleIndex;
        chosen = m_cycleHandles.at(chosenIndex);
        m_cycleAdvanceOnRelease = true;
    } else {
        m_cycleAdvanceOnRelease = false;
        if ((event->modifiers() & (Qt::AltModifier | Qt::ControlModifier)) && m_selected != -2) {
            int current = -1;
            for (int i = 0; i < ordered.size(); ++i) {
                if (ordered.at(i).nodeIndex == m_selected) {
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
    if (m_selected != chosen.nodeIndex) {
        selectNode(chosen.nodeIndex);
    } else {
        update();
    }
    event->accept();
}

void KeyMapEditorOverlay::mouseMoveEvent(QMouseEvent *event)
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
        m_dragPreviewActive = KeyMapEditorHandles::beginDragPreview(m_doc, m_dragNode, &m_dragBaseResult,
                                                                    &m_dragNodeResult);
    }
    setHandlePos(m_dragNode, m_dragField, m_dragSubIndex, target, !m_dragUndoPushed);
    if (m_dragPreviewActive && m_dragNode >= 0) {
        KeyMapEditorHandles::updateDragPreview(m_doc, m_dragNode, m_dragField, m_dragSubIndex, m_dragNodeResult);
    }
    update();
    m_dragUndoPushed = true;
    event->accept();
}

void KeyMapEditorOverlay::mouseReleaseEvent(QMouseEvent *event)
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
        rebuildForm();
        refreshParseNow();
    } else if (m_pressed) {
        m_pressed = false;
        if (m_cycleAdvanceOnRelease && m_cycleHandles.size() > 1) {
            m_cycleIndex = (m_cycleIndex + 1) % m_cycleHandles.size();
            const KeyMapEditorHandle next = m_cycleHandles.at(m_cycleIndex);
            if (m_selected != next.nodeIndex) {
                selectNode(next.nodeIndex);
            }
        }
        m_cycleAdvanceOnRelease = false;
        m_hasLastClick = true;
        m_lastClickPos = event->pos();
        updateHoverState(event->pos());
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
