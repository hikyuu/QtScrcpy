#include "keymapeditorpanel.h"

#include <QComboBox>
#include <QFileInfo>
#include <QFormLayout>
#include <QFrame>
#include <QHBoxLayout>
#include <QJsonValue>
#include <QLabel>
#include <QListWidget>
#include <QPushButton>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QSizePolicy>
#include <QVBoxLayout>

#include "keymapdocument.h"
#include "keymapeditorform.h"
#include "keymapeditorhandles.h"
#include "keymapeditorsession.h"

KeyMapEditorPanel::KeyMapEditorPanel(KeyMapEditorSession *session, QWidget *parent)
    : QWidget(parent)
    , m_session(session)
{
    setObjectName(QStringLiteral("KeyMapEditorPanel"));
    setAttribute(Qt::WA_StyledBackground, true);
    setStyleSheet(QStringLiteral(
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

    QVBoxLayout *panelLayout = new QVBoxLayout(this);
    panelLayout->setContentsMargins(8, 8, 8, 8);
    panelLayout->setSpacing(6);
    panelLayout->setSizeConstraint(QLayout::SetNoConstraint);

    QHBoxLayout *titleRow = new QHBoxLayout();
    m_titleLabel = new QLabel(this);
    m_titleLabel->setStyleSheet(QStringLiteral("font-weight: bold;"));
    m_titleLabel->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    m_titleLabel->setMinimumWidth(0);
    titleRow->addWidget(m_titleLabel, 1);
    m_collapseBtn = new QPushButton(QStringLiteral("收起"), this);
    m_collapseBtn->setFixedWidth(52);
    titleRow->addWidget(m_collapseBtn);
    panelLayout->addLayout(titleRow);
    updatePanelTitle();

    m_body = new QWidget(this);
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
    formCallbacks.readValue = [this](int nodeIndex, const QString &field) {
        return m_session->scalarValue(nodeIndex, field);
    };
    formCallbacks.writeValue = [this](int nodeIndex, const QString &field, const QJsonValue &value) {
        m_session->setScalarValue(nodeIndex, field, value);
    };
    formCallbacks.updateNode = [this](int nodeIndex, const std::function<void(QJsonObject &)> &fn) {
        m_session->updateNode(nodeIndex, fn);
    };
    formCallbacks.readPoint = [this](int nodeIndex, const QString &field, int subIndex, QPointF *pos) {
        return KeyMapEditorHandles::position(m_session->doc(), nodeIndex, field, subIndex, pos);
    };
    formCallbacks.writePoint = [this](int nodeIndex, const QString &field, int subIndex, const QPointF &pos,
                                      bool pushUndo) {
        m_session->setHandlePos(nodeIndex, field, subIndex, pos, pushUndo, false);
    };
    formCallbacks.refreshParse = [this]() { m_session->refreshParseNow(); };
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
        setPanelCollapsed(!m_collapsed);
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
        m_session->addNode(type);
    });
    connect(m_deleteBtn, &QPushButton::clicked, this, [this]() { m_session->removeSelectedNode(); });
    connect(m_undoBtn, &QPushButton::clicked, this, [this]() { m_session->undo(); });
    connect(m_saveBtn, &QPushButton::clicked, this, [this]() { emit saveRequested(); });
    connect(m_closeBtn, &QPushButton::clicked, this, [this]() { emit closeRequested(); });

    connect(m_session, &KeyMapEditorSession::selectionChanged, this, [this](int) {
        const int selected = m_session->selectedIndex();
        if (m_nodeList) {
            const QSignalBlocker blocker(m_nodeList);
            m_nodeList->setCurrentRow(selected + 1);
        }
        if (m_deleteBtn) {
            m_deleteBtn->setEnabled(selected >= 0);
        }
        rebuildForm();
    });
    connect(m_session, &KeyMapEditorSession::structureChanged, this, [this]() {
        rebuildNodeList();
        updateUndoButton();
    });
    connect(m_session, &KeyMapEditorSession::nodeChanged, this, [this](bool rebuildFormNeeded) {
        const int selected = m_session->selectedIndex();
        if (selected >= 0 && selected < m_session->doc().nodeCount() && m_nodeList) {
            const QSignalBlocker blocker(m_nodeList);
            QListWidgetItem *item = m_nodeList->item(selected + 1);
            if (item) {
                const QJsonObject node = m_session->doc().node(selected);
                const QString comment = node.value(QStringLiteral("comment")).toString();
                const QString type = node.value(QStringLiteral("type")).toString();
                item->setText(QStringLiteral("%1. %2 [%3]")
                                  .arg(selected + 1)
                                  .arg(comment.isEmpty() ? QStringLiteral("未命名") : comment,
                                       KeyMapDocument::typeText(type)));
            }
        }
        if (m_deleteBtn) {
            m_deleteBtn->setEnabled(selected >= 0);
        }
        updateUndoButton();
        if (rebuildFormNeeded) {
            rebuildForm();
        }
    });
    connect(m_session, &KeyMapEditorSession::parseChanged, this, [this]() { updateStatus(); });

    rebuildNodeList();
    updateStatus();
    updateUndoButton();
    m_session->selectNode(m_session->doc().nodeCount() > 0 ? 0 : -1);
}

KeyMapEditorPanel::~KeyMapEditorPanel()
{
}

QSize KeyMapEditorPanel::preferredSize(int frameWidth) const
{
    if (m_collapsed) {
        return QSize(220, 48);
    }
    return QSize(qBound(260, frameWidth * 35 / 100, 340), 0);
}

void KeyMapEditorPanel::setPanelCollapsed(bool collapsed)
{
    m_collapsed = collapsed;
    if (m_collapseBtn) {
        m_collapseBtn->setText(collapsed ? QStringLiteral("展开") : QStringLiteral("收起"));
    }
    if (m_body) {
        m_body->setVisible(!collapsed);
    }
    if (layout()) {
        layout()->activate();
    }
    updatePanelTitle();
    emit collapsedChanged();
}

void KeyMapEditorPanel::updatePanelTitle()
{
    if (!m_titleLabel) {
        return;
    }
    const QString name = QFileInfo(m_session->filePath()).fileName();
    m_titleLabel->setText(m_collapsed ? QStringLiteral("键位：%1").arg(name)
                                      : QStringLiteral("键位编辑器：%1").arg(name));
}

void KeyMapEditorPanel::onNodeSelected(int nodeIndex)
{
    if (nodeIndex != m_session->selectedIndex()) {
        m_session->selectNode(nodeIndex);
    }
}

void KeyMapEditorPanel::rebuildNodeList()
{
    const QSignalBlocker blocker(m_nodeList);
    m_nodeList->clear();

    QListWidgetItem *globalItem = new QListWidgetItem(QStringLiteral("全局设置"), m_nodeList);
    globalItem->setData(Qt::UserRole, -1);

    const int count = m_session->doc().nodeCount();
    for (int i = 0; i < count; ++i) {
        const QJsonObject node = m_session->doc().node(i);
        const QString comment = node.value(QStringLiteral("comment")).toString();
        const QString type = node.value(QStringLiteral("type")).toString();
        const QString text = QStringLiteral("%1. %2 [%3]")
                                 .arg(i + 1)
                                 .arg(comment.isEmpty() ? QStringLiteral("未命名") : comment,
                                      KeyMapDocument::typeText(type));
        QListWidgetItem *item = new QListWidgetItem(text, m_nodeList);
        item->setData(Qt::UserRole, i);
    }
    m_nodeList->setCurrentRow(m_session->selectedIndex() + 1);
}

void KeyMapEditorPanel::rebuildForm()
{
    if (!m_form) {
        return;
    }
    m_form->clear();
    const int selected = m_session->selectedIndex();
    if (selected == -2) {
        m_form->addPlaceholder(QStringLiteral("在画布或列表中选择一个节点"));
        return;
    }
    if (selected == -1) {
        m_form->buildGlobal(m_session->doc());
        return;
    }
    if (selected < 0 || selected >= m_session->doc().nodeCount()) {
        m_form->addPlaceholder(QStringLiteral("节点不存在"));
        return;
    }
    m_form->buildNode(m_session->doc(), selected);
}

void KeyMapEditorPanel::updateStatus()
{
    if (!m_statusLabel) {
        return;
    }
    const KeyMap::ParseResult &parseResult = m_session->parseResult();
    if (!parseResult.ok) {
        m_statusLabel->setStyleSheet(QStringLiteral("color: #ff6b6b;"));
        m_statusLabel->setText(QStringLiteral("校验失败：%1").arg(parseResult.error));
    } else if (!parseResult.warnings.isEmpty()) {
        m_statusLabel->setStyleSheet(QStringLiteral("color: #ffd166;"));
        m_statusLabel->setText(QStringLiteral("有 %1 条警告：%2")
                                   .arg(parseResult.warnings.size())
                                   .arg(parseResult.warnings.first()));
    } else {
        m_statusLabel->setStyleSheet(QStringLiteral("color: #6fe3a1;"));
        m_statusLabel->setText(m_session->isDirty() ? QStringLiteral("校验通过（未保存）") : QStringLiteral("校验通过"));
    }
}

void KeyMapEditorPanel::updateUndoButton()
{
    if (m_undoBtn) {
        m_undoBtn->setEnabled(m_session->canUndo());
    }
}
