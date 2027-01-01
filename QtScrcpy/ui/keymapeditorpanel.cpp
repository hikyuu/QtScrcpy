#include "keymapeditorpanel.h"

#include <QComboBox>
#include <QFileInfo>
#include <QFormLayout>
#include <QFrame>
#include <QHBoxLayout>
#include <QJsonObject>
#include <QJsonValue>
#include <QLabel>
#include <QListWidget>
#include <QListWidgetItem>
#include <QPushButton>
#include <QScrollArea>
#include <QSignalBlocker>
#include <QSizePolicy>
#include <QSplitter>
#include <QStyle>
#include <QVBoxLayout>

#include "keymapdocument.h"
#include "keymapeditorform.h"
#include "keymapeditorhandles.h"
#include "keymapeditorsession.h"

namespace {

QString nodeItemText(int index, const QJsonObject &node)
{
    const QString comment = node.value(QStringLiteral("comment")).toString();
    const QString type = node.value(QStringLiteral("type")).toString();
    return QStringLiteral("%1. %2 [%3]")
        .arg(index + 1)
        .arg(comment.isEmpty() ? QStringLiteral("未命名") : comment, KeyMapDocument::typeText(type));
}

QString nodeItemToolTip(const QJsonObject &node)
{
    const QString comment = node.value(QStringLiteral("comment")).toString();
    const QString type = node.value(QStringLiteral("type")).toString();
    QStringList lines;
    lines << QStringLiteral("备注：%1").arg(comment.isEmpty() ? QStringLiteral("未命名") : comment);
    lines << QStringLiteral("类型：%1 (%2)").arg(KeyMapDocument::typeText(type), type);
    const QString key = node.value(QStringLiteral("key")).toString();
    if (!key.isEmpty()) {
        lines << QStringLiteral("按键：%1").arg(key);
    }
    return lines.join(QLatin1Char('\n'));
}

} // namespace

KeyMapEditorPanel::KeyMapEditorPanel(KeyMapEditorSession *session, QWidget *parent)
    : QWidget(parent)
    , m_session(session)
{
    setObjectName(QStringLiteral("KeyMapEditorPanel"));
    setAttribute(Qt::WA_StyledBackground, true);
    // 面板内各控件颜色由主题 QSS（studio.css / studio-light.css）按 #KeyMapEditorPanel 作用域提供

    QVBoxLayout *panelLayout = new QVBoxLayout(this);
    panelLayout->setContentsMargins(10, 8, 10, 10);
    panelLayout->setSpacing(8);
    panelLayout->setSizeConstraint(QLayout::SetNoConstraint);

    // 标题栏
    QHBoxLayout *titleRow = new QHBoxLayout();
    titleRow->setSpacing(6);
    m_titleLabel = new QLabel(this);
    m_titleLabel->setObjectName(QStringLiteral("keymapTitleLabel"));
    m_titleLabel->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
    m_titleLabel->setMinimumWidth(0);
    titleRow->addWidget(m_titleLabel, 1);
    m_collapseBtn = new QPushButton(QStringLiteral("收起"), this);
    m_collapseBtn->setObjectName(QStringLiteral("keymapCollapseBtn"));
    m_collapseBtn->setFixedWidth(56);
    m_collapseBtn->setAutoDefault(false);
    m_collapseBtn->setToolTip(QStringLiteral("折叠 / 展开属性面板"));
    titleRow->addWidget(m_collapseBtn);
    panelLayout->addLayout(titleRow);
    updatePanelTitle();

    m_body = new QWidget(this);
    QVBoxLayout *bodyLayout = new QVBoxLayout(m_body);
    bodyLayout->setContentsMargins(0, 0, 0, 0);
    bodyLayout->setSpacing(0);
    panelLayout->addWidget(m_body, 1);

    QSplitter *splitter = new QSplitter(Qt::Vertical, m_body);
    splitter->setObjectName(QStringLiteral("keymapSplitter"));
    splitter->setChildrenCollapsible(false);
    splitter->setHandleWidth(4);
    bodyLayout->addWidget(splitter, 1);

    // 节点区：标题 + 计数 + 列表 + 添加/删除工具行
    QWidget *nodeSection = new QWidget(splitter);
    nodeSection->setObjectName(QStringLiteral("keymapNodeSection"));
    QVBoxLayout *nodeLayout = new QVBoxLayout(nodeSection);
    nodeLayout->setContentsMargins(0, 0, 0, 0);
    nodeLayout->setSpacing(6);

    QHBoxLayout *nodeHeaderRow = new QHBoxLayout();
    nodeHeaderRow->setSpacing(6);
    QLabel *nodeSectionLabel = new QLabel(QStringLiteral("节点"), nodeSection);
    nodeSectionLabel->setObjectName(QStringLiteral("keymapSectionLabel"));
    m_countLabel = new QLabel(QStringLiteral("共 0 项"), nodeSection);
    m_countLabel->setObjectName(QStringLiteral("keymapCountLabel"));
    nodeHeaderRow->addWidget(nodeSectionLabel);
    nodeHeaderRow->addStretch(1);
    nodeHeaderRow->addWidget(m_countLabel);
    nodeLayout->addLayout(nodeHeaderRow);

    m_nodeList = new QListWidget(nodeSection);
    m_nodeList->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
    m_nodeList->setMinimumHeight(110);
    nodeLayout->addWidget(m_nodeList, 1);

    QHBoxLayout *addRow = new QHBoxLayout();
    addRow->setSpacing(6);
    m_addType = new QComboBox(nodeSection);
    m_addType->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Preferred);
    m_addType->setToolTip(QStringLiteral("选择新增键位的类型"));
    const QStringList types = KeyMapDocument::nodeTypeNames();
    for (int i = 0; i < types.size(); ++i) {
        m_addType->addItem(QStringLiteral("%1 (%2)").arg(KeyMapDocument::typeText(types.at(i)), types.at(i)), types.at(i));
    }
    addRow->addWidget(m_addType, 1);
    m_addBtn = new QPushButton(QStringLiteral("添加"), nodeSection);
    m_addBtn->setObjectName(QStringLiteral("keymapAddBtn"));
    m_addBtn->setAutoDefault(false);
    m_addBtn->setToolTip(QStringLiteral("按所选类型新建键位节点"));
    addRow->addWidget(m_addBtn);
    m_deleteBtn = new QPushButton(QStringLiteral("删除"), nodeSection);
    m_deleteBtn->setObjectName(QStringLiteral("keymapDeleteBtn"));
    m_deleteBtn->setAutoDefault(false);
    m_deleteBtn->setToolTip(QStringLiteral("删除选中的节点"));
    addRow->addWidget(m_deleteBtn);
    nodeLayout->addLayout(addRow);

    // 属性区：标题 + 表单卡片 + 校验状态 + 操作按钮
    QWidget *inspectorSection = new QWidget(splitter);
    inspectorSection->setObjectName(QStringLiteral("keymapInspectorSection"));
    QVBoxLayout *inspectorLayout = new QVBoxLayout(inspectorSection);
    inspectorLayout->setContentsMargins(0, 0, 0, 0);
    inspectorLayout->setSpacing(6);

    QHBoxLayout *inspectorHeaderRow = new QHBoxLayout();
    inspectorHeaderRow->setSpacing(6);
    m_inspectorTitle = new QLabel(QStringLiteral("属性"), inspectorSection);
    m_inspectorTitle->setObjectName(QStringLiteral("keymapSectionLabel"));
    inspectorHeaderRow->addWidget(m_inspectorTitle);
    inspectorHeaderRow->addStretch(1);
    inspectorLayout->addLayout(inspectorHeaderRow);

    QFrame *formCard = new QFrame(inspectorSection);
    formCard->setObjectName(QStringLiteral("keymapInspectorCard"));
    QVBoxLayout *cardLayout = new QVBoxLayout(formCard);
    cardLayout->setContentsMargins(10, 10, 10, 10);
    cardLayout->setSpacing(0);

    QScrollArea *scroll = new QScrollArea(formCard);
    scroll->setWidgetResizable(true);
    scroll->setFrameShape(QFrame::NoFrame);
    scroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    QWidget *formWidget = new QWidget(scroll);
    formWidget->setObjectName(QStringLiteral("keymapFormWidget"));
    formWidget->setStyleSheet(QStringLiteral("background: transparent;"));
    QFormLayout *formLayout = new QFormLayout(formWidget);
    formLayout->setContentsMargins(0, 0, 0, 0);
    formLayout->setHorizontalSpacing(10);
    formLayout->setVerticalSpacing(8);
    formLayout->setFieldGrowthPolicy(QFormLayout::AllNonFixedFieldsGrow);
    formLayout->setRowWrapPolicy(QFormLayout::WrapLongRows);
    formLayout->setLabelAlignment(Qt::AlignLeft | Qt::AlignVCenter);
    scroll->setWidget(formWidget);
    cardLayout->addWidget(scroll);
    inspectorLayout->addWidget(formCard, 1);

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

    m_statusLabel = new QLabel(inspectorSection);
    m_statusLabel->setObjectName(QStringLiteral("keymapStatusLabel"));
    m_statusLabel->setWordWrap(true);
    inspectorLayout->addWidget(m_statusLabel);

    QHBoxLayout *buttonRow = new QHBoxLayout();
    buttonRow->setSpacing(6);
    m_undoBtn = new QPushButton(QStringLiteral("撤销"), inspectorSection);
    m_undoBtn->setObjectName(QStringLiteral("keymapUndoBtn"));
    m_undoBtn->setAutoDefault(false);
    m_undoBtn->setToolTip(QStringLiteral("撤销上一步修改 (Ctrl+Z)"));
    m_saveBtn = new QPushButton(QStringLiteral("保存"), inspectorSection);
    m_saveBtn->setObjectName(QStringLiteral("keymapSaveBtn"));
    m_saveBtn->setAutoDefault(false);
    m_saveBtn->setToolTip(QStringLiteral("保存键位脚本"));
    m_closeBtn = new QPushButton(QStringLiteral("关闭"), inspectorSection);
    m_closeBtn->setObjectName(QStringLiteral("keymapCloseBtn"));
    m_closeBtn->setAutoDefault(false);
    m_closeBtn->setToolTip(QStringLiteral("关闭键位编辑器 (Esc)"));
    buttonRow->addWidget(m_undoBtn);
    buttonRow->addStretch(1);
    buttonRow->addWidget(m_saveBtn);
    buttonRow->addWidget(m_closeBtn);
    inspectorLayout->addLayout(buttonRow);

    splitter->addWidget(nodeSection);
    splitter->addWidget(inspectorSection);
    splitter->setStretchFactor(0, 2);
    splitter->setStretchFactor(1, 3);
    splitter->setSizes(QList<int>() << 200 << 320);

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
                item->setText(nodeItemText(selected, node));
                item->setToolTip(nodeItemToolTip(node));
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
    return QSize(qBound(330, frameWidth * 38 / 100, 430), 0);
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
    const QFileInfo fileInfo(m_session->filePath());
    const QString name = fileInfo.fileName();
    m_titleLabel->setText(m_collapsed ? QStringLiteral("键位：%1").arg(name)
                                      : QStringLiteral("键位编辑器：%1").arg(name));
    m_titleLabel->setToolTip(m_session->filePath());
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
    globalItem->setToolTip(QStringLiteral("映射开关与视角灵敏度等全局参数"));

    const int count = m_session->doc().nodeCount();
    for (int i = 0; i < count; ++i) {
        const QJsonObject node = m_session->doc().node(i);
        QListWidgetItem *item = new QListWidgetItem(nodeItemText(i, node), m_nodeList);
        item->setData(Qt::UserRole, i);
        item->setToolTip(nodeItemToolTip(node));
    }
    if (m_countLabel) {
        m_countLabel->setText(QStringLiteral("共 %1 项").arg(count));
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
    if (m_inspectorTitle) {
        if (selected == -2) {
            m_inspectorTitle->setText(QStringLiteral("属性 · 未选中"));
        } else if (selected == -1) {
            m_inspectorTitle->setText(QStringLiteral("属性 · 全局设置"));
        } else if (selected >= 0 && selected < m_session->doc().nodeCount()) {
            m_inspectorTitle->setText(QStringLiteral("属性 · 第 %1 项").arg(selected + 1));
        } else {
            m_inspectorTitle->setText(QStringLiteral("属性"));
        }
    }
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
    auto setStatusState = [this](const QString &state) {
        m_statusLabel->setProperty("state", state);
        m_statusLabel->style()->unpolish(m_statusLabel);
        m_statusLabel->style()->polish(m_statusLabel);
    };
    const KeyMap::ParseResult &parseResult = m_session->parseResult();
    if (!parseResult.ok) {
        setStatusState(QStringLiteral("error"));
        m_statusLabel->setText(QStringLiteral("校验失败：%1").arg(parseResult.error));
    } else if (!parseResult.warnings.isEmpty()) {
        setStatusState(QStringLiteral("warn"));
        m_statusLabel->setText(QStringLiteral("有 %1 条警告：%2")
                                   .arg(parseResult.warnings.size())
                                   .arg(parseResult.warnings.first()));
    } else {
        setStatusState(QStringLiteral("ok"));
        m_statusLabel->setText(m_session->isDirty() ? QStringLiteral("校验通过（未保存）") : QStringLiteral("校验通过"));
    }
}

void KeyMapEditorPanel::updateUndoButton()
{
    if (m_undoBtn) {
        m_undoBtn->setEnabled(m_session->canUndo());
    }
}
