#include "VisualScriptPanel.h"

#include "flashreborn/core/Uuid.h"
#include "flashreborn/document/Geometry.h"
#include "flashreborn/scripting/VisualScriptCompile.h"

#include <QAbstractItemView>
#include <QButtonGroup>
#include <QComboBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QInputDialog>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMessageBox>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPlainTextEdit>
#include <QPushButton>
#include <QSplitter>
#include <QStackedWidget>
#include <QTableWidget>
#include <QTimer>
#include <QToolButton>
#include <QTreeWidget>
#include <QTreeWidgetItemIterator>
#include <QVBoxLayout>

#include <algorithm>
#include <cmath>
#include <map>
#include <set>
#include <cctype>
#include <functional>

namespace fbr::studio {

namespace {

QString kindLabel(VisualScriptKind kind) {
    switch (kind) {
    case VisualScriptKind::EventSheet: return QStringLiteral("Event Sheet");
    case VisualScriptKind::Blocks: return QStringLiteral("Blocks");
    case VisualScriptKind::Nodes: return QStringLiteral("Nodes");
    }
    return QStringLiteral("Script");
}

QString notesText(const std::vector<std::string>& notes) {
    QStringList lines;
    for (const auto& note : notes) lines << QStringLiteral("• ") + QString::fromStdString(note);
    return lines.join('\n');
}

QString summarizeConditions(const std::vector<EventCondition>& conditions) {
    if (conditions.empty()) return QStringLiteral("always");
    QStringList parts;
    for (const auto& c : conditions) {
        QString p = QString::fromStdString(c.type);
        QStringList args;
        if (c.type == "variableCompare") {
            args << QString::fromStdString(c.subject) << QString::fromStdString(c.op) << QString::fromStdString(c.value);
        } else if (c.type == "collision") {
            args << QString::fromStdString(c.subject) << QString::fromStdString(c.value);
        } else if (c.type == "timer" || c.type == "expression") {
            args << (c.type == "timer" ? QString::fromStdString(c.subject) : QString::fromStdString(c.value));
        } else if (!c.subject.empty()) {
            args << QString::fromStdString(c.subject);
        }
        if (!args.isEmpty()) p += QLatin1Char('(') + args.join(QStringLiteral(", ")) + QLatin1Char(')');
        parts << p;
    }
    return parts.join(QStringLiteral(" && "));
}

QString summarizeActions(const std::vector<EventAction>& actions) {
    if (actions.empty()) return QStringLiteral("(no actions)");
    QStringList parts;
    for (const auto& a : actions) {
        QString p = QString::fromStdString(a.type);
        QStringList args;
        if (a.type == "setProperty") {
            args << QString::fromStdString(a.target) + QLatin1Char('.') + QString::fromStdString(a.property)
                 << QString::fromStdString(a.value);
        } else if (!a.target.empty()) {
            args << QString::fromStdString(a.target);
            if (!a.value.empty()) args << QString::fromStdString(a.value);
            if (!a.value2.empty()) args << QString::fromStdString(a.value2);
        } else if (!a.value.empty()) {
            args << QString::fromStdString(a.value);
        }
        if (!args.isEmpty()) p += QLatin1Char('(') + args.join(QStringLiteral(", ")) + QLatin1Char(')');
        parts << p;
    }
    return parts.join(QStringLiteral("; "));
}

QString rowLabel(const EventRow& row) {
    return QStringLiteral("IF %1  THEN  %2").arg(summarizeConditions(row.conditions), summarizeActions(row.actions));
}

int countStatements(const std::vector<scripting::IrStmt>& statements) {
    int total = 0;
    for (const auto& stmt : statements) {
        ++total;
        total += countStatements(stmt.body);
        total += countStatements(stmt.elseBody);
    }
    return total;
}

} // namespace

// ============================================================================
// EventSheetEditor
// ============================================================================

EventSheetEditor::EventSheetEditor(DocumentController* controller, QWidget* parent)
    : QWidget(parent), controller_(controller) {
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(6, 6, 6, 6);
    root->setSpacing(5);

    auto* toolbar = new QHBoxLayout();
    auto* addGroupButton = new QPushButton(QStringLiteral("Add Group"), this);
    auto* addRowButton = new QPushButton(QStringLiteral("Add Event"), this);
    auto* addCondButton = new QPushButton(QStringLiteral("Add Condition"), this);
    auto* addActionButton = new QPushButton(QStringLiteral("Add Action"), this);
    auto* deleteButton = new QPushButton(QStringLiteral("Delete"), this);
    toolbar->addWidget(addGroupButton);
    toolbar->addWidget(addRowButton);
    toolbar->addWidget(addCondButton);
    toolbar->addWidget(addActionButton);
    toolbar->addStretch(1);
    toolbar->addWidget(deleteButton);
    root->addLayout(toolbar);

    auto* splitter = new QSplitter(Qt::Vertical, this);
    tree_ = new QTreeWidget(splitter);
    tree_->setHeaderHidden(true);
    tree_->setIndentation(14);
    tree_->setSelectionMode(QAbstractItemView::SingleSelection);
    tree_->setEditTriggers(QAbstractItemView::DoubleClicked | QAbstractItemView::EditKeyPressed);
    tree_->setMinimumHeight(90);
    splitter->addWidget(tree_);

    auto* bottom = new QWidget(splitter);
    auto* bottomLayout = new QVBoxLayout(bottom);
    bottomLayout->setContentsMargins(0, 4, 0, 0);
    bottomLayout->setSpacing(4);
    selectionLabel_ = new QLabel(QStringLiteral("Select an event row to edit its conditions and actions."), bottom);
    selectionLabel_->setWordWrap(true);
    bottomLayout->addWidget(selectionLabel_);

    auto* condHeader = new QHBoxLayout();
    auto* condTitle = new QLabel(QStringLiteral("CONDITIONS  (triple-click a cell to edit)"), bottom);
    QFont smallFont = condTitle->font();
    smallFont.setPointSizeF(smallFont.pointSizeF() - 1.0);
    smallFont.setBold(true);
    condTitle->setFont(smallFont);
    condTitle->setStyleSheet(QStringLiteral("color: palette(mid);"));
    auto* addCondSmall = new QPushButton(QStringLiteral("+"), bottom);
    auto* removeCondSmall = new QPushButton(QStringLiteral("-"), bottom);
    addCondSmall->setFixedWidth(26);
    removeCondSmall->setFixedWidth(26);
    addCondSmall->setToolTip(QStringLiteral("Add condition to the selected row"));
    removeCondSmall->setToolTip(QStringLiteral("Remove selected condition"));
    condHeader->addWidget(condTitle);
    condHeader->addStretch(1);
    condHeader->addWidget(addCondSmall);
    condHeader->addWidget(removeCondSmall);
    bottomLayout->addLayout(condHeader);

    condTable_ = new QTableWidget(0, 4, bottom);
    condTable_->setHorizontalHeaderLabels({QStringLiteral("Type"), QStringLiteral("Subject"), QStringLiteral("Op"),
                                           QStringLiteral("Value")});
    condTable_->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    condTable_->verticalHeader()->setVisible(false);
    condTable_->setMinimumHeight(76);
    condTable_->setMaximumHeight(120);
    condTable_->setEditTriggers(QAbstractItemView::DoubleClicked | QAbstractItemView::SelectedClicked |
                                QAbstractItemView::EditKeyPressed);
    bottomLayout->addWidget(condTable_);

    auto* actionHeader = new QHBoxLayout();
    auto* actionTitle = new QLabel(QStringLiteral("ACTIONS"), bottom);
    actionTitle->setFont(smallFont);
    actionTitle->setStyleSheet(QStringLiteral("color: palette(mid);"));
    auto* addActionSmall = new QPushButton(QStringLiteral("+"), bottom);
    auto* removeActionSmall = new QPushButton(QStringLiteral("-"), bottom);
    addActionSmall->setFixedWidth(26);
    removeActionSmall->setFixedWidth(26);
    actionHeader->addWidget(actionTitle);
    actionHeader->addStretch(1);
    actionHeader->addWidget(addActionSmall);
    actionHeader->addWidget(removeActionSmall);
    bottomLayout->addLayout(actionHeader);

    actionTable_ = new QTableWidget(0, 5, bottom);
    actionTable_->setHorizontalHeaderLabels({QStringLiteral("Action"), QStringLiteral("Target"), QStringLiteral("Property"),
                                             QStringLiteral("Value"), QStringLiteral("Value 2")});
    actionTable_->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    actionTable_->verticalHeader()->setVisible(false);
    actionTable_->setMinimumHeight(90);
    actionTable_->setEditTriggers(QAbstractItemView::DoubleClicked | QAbstractItemView::SelectedClicked |
                                  QAbstractItemView::EditKeyPressed);
    bottomLayout->addWidget(actionTable_);
    splitter->addWidget(bottom);
    splitter->setStretchFactor(0, 3);
    splitter->setStretchFactor(1, 4);
    root->addWidget(splitter, 1);

    auto* legend = new QLabel(QStringLiteral(
        "Condition types: start, update, keyPressed, keyReleased, collision (Subject=A, Value=B), objectClicked, "
        "message, timer (Subject=seconds), variableCompare (Subject=variable, Op, Value=expression), expression (Value), always.\n"
        "Action types: set, add (Target=variable, Value), setProperty (Target, Property, Value), destroy, spawn (Target, Value=x, Value2=y), "
        "gotoScene, nextScene, gotoFrame, playSound, log, emit."), this);
    legend->setWordWrap(true);
    legend->setStyleSheet(QStringLiteral("color: palette(mid); font-size: 11px;"));
    root->addWidget(legend);

    connect(tree_, &QTreeWidget::currentItemChanged, this, [this](QTreeWidgetItem*, QTreeWidgetItem*) { onTreeSelection(); });
    connect(tree_, &QTreeWidget::itemChanged, this, &EventSheetEditor::onTreeItemChanged);
    connect(condTable_, &QTableWidget::itemChanged, this, &EventSheetEditor::onCondChanged);
    connect(actionTable_, &QTableWidget::itemChanged, this, &EventSheetEditor::onActionChanged);

    connect(addGroupButton, &QPushButton::clicked, this, &EventSheetEditor::addGroup);
    connect(addRowButton, &QPushButton::clicked, this, &EventSheetEditor::addRow);
    connect(addCondButton, &QPushButton::clicked, this, &EventSheetEditor::addCondition);
    connect(addCondSmall, &QPushButton::clicked, this, &EventSheetEditor::addCondition);
    connect(removeCondSmall, &QPushButton::clicked, this, &EventSheetEditor::removeCondition);
    connect(addActionButton, &QPushButton::clicked, this, &EventSheetEditor::addAction);
    connect(addActionSmall, &QPushButton::clicked, this, &EventSheetEditor::addAction);
    connect(removeActionSmall, &QPushButton::clicked, this, &EventSheetEditor::removeAction);
    connect(deleteButton, &QPushButton::clicked, this, &EventSheetEditor::deleteSelected);

    refresh();
}

VisualScript* EventSheetEditor::script() {
    if (scriptId_.empty()) return nullptr;
    return findVisualScript(controller_->project(), scriptId_);
}

EventRow* EventSheetEditor::currentRowPtr() {
    VisualScript* s = script();
    if (!s) return nullptr;
    if (currentGroup_ < 0 || currentGroup_ >= static_cast<int>(s->eventSheet.groups.size())) return nullptr;
    auto& rows = s->eventSheet.groups[static_cast<size_t>(currentGroup_)].rows;
    if (currentRow_ < 0 || currentRow_ >= static_cast<int>(rows.size())) return nullptr;
    return &rows[static_cast<size_t>(currentRow_)];
}

void EventSheetEditor::refresh() {
    VisualScript* s = script();
    if (!s) {
        currentGroup_ = -1;
        currentRow_ = -1;
    } else if (currentGroup_ >= static_cast<int>(s->eventSheet.groups.size())) {
        currentGroup_ = -1;
        currentRow_ = -1;
    }
    refreshTree();
}

void EventSheetEditor::refreshTree() {
    VisualScript* s = script();
    const int keepGroup = currentGroup_;
    const int keepRow = currentRow_;
    updating_ = true;
    tree_->clear();
    if (s) {
        for (size_t g = 0; g < s->eventSheet.groups.size(); ++g) {
            const EventGroup& group = s->eventSheet.groups[g];
            auto* groupItem = new QTreeWidgetItem(tree_);
            groupItem->setText(0, QString::fromStdString(group.name));
            groupItem->setData(0, Qt::UserRole, QStringLiteral("group"));
            groupItem->setData(0, Qt::UserRole + 1, static_cast<int>(g));
            groupItem->setData(0, Qt::UserRole + 2, -1);
            Qt::ItemFlags flags = Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsEditable;
            groupItem->setFlags(flags);
            QFont bold = groupItem->font(0);
            bold.setBold(true);
            groupItem->setFont(0, bold);
            groupItem->setForeground(0, palette().mid());
            for (size_t r = 0; r < group.rows.size(); ++r) {
                const EventRow& row = group.rows[r];
                auto* rowItem = new QTreeWidgetItem(groupItem);
                rowItem->setText(0, rowLabel(row));
                rowItem->setData(0, Qt::UserRole, QStringLiteral("row"));
                rowItem->setData(0, Qt::UserRole + 1, static_cast<int>(g));
                rowItem->setData(0, Qt::UserRole + 2, static_cast<int>(r));
                rowItem->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable | Qt::ItemIsUserCheckable);
                rowItem->setCheckState(0, row.enabled ? Qt::Checked : Qt::Unchecked);
                if (!row.comment.empty()) rowItem->setToolTip(0, QString::fromStdString(row.comment));
            }
            groupItem->setExpanded(true);
        }
    }
    updating_ = false;

    // Restore selection.
    QTreeWidgetItem* selectItem = nullptr;
    if (s && keepGroup >= 0 && keepGroup < static_cast<int>(s->eventSheet.groups.size())) {
        QTreeWidgetItem* groupItem = tree_->topLevelItem(keepGroup);
        if (groupItem) {
            selectItem = groupItem;
            if (keepRow >= 0 && keepRow < groupItem->childCount()) selectItem = groupItem->child(keepRow);
        }
    }
    if (selectItem) {
        updating_ = true;
        tree_->setCurrentItem(selectItem);
        updating_ = false;
    }
    onTreeSelection();
}

void EventSheetEditor::onTreeSelection() {
    QTreeWidgetItem* item = tree_->currentItem();
    if (!item) {
        currentGroup_ = -1;
        currentRow_ = -1;
    } else {
        const QString role = item->data(0, Qt::UserRole).toString();
        currentGroup_ = item->data(0, Qt::UserRole + 1).toInt();
        currentRow_ = (role == "row") ? item->data(0, Qt::UserRole + 2).toInt() : -1;
    }
    loadRow();
}

void EventSheetEditor::loadRow() {
    const bool wasUpdating = updating_;
    updating_ = true;
    condTable_->setRowCount(0);
    actionTable_->setRowCount(0);
    EventRow* row = currentRowPtr();
    bool editable = row != nullptr;
    condTable_->setEnabled(editable);
    actionTable_->setEnabled(editable);
    if (row) {
        selectionLabel_->setText(QStringLiteral("Editing: ") + rowLabel(*row));
        condTable_->setRowCount(static_cast<int>(row->conditions.size()));
        for (size_t r = 0; r < row->conditions.size(); ++r) {
            const auto& c = row->conditions[r];
            const QString values[4] = {QString::fromStdString(c.type), QString::fromStdString(c.subject),
                                       QString::fromStdString(c.op), QString::fromStdString(c.value)};
            for (int col = 0; col < 4; ++col) condTable_->setItem(static_cast<int>(r), col, new QTableWidgetItem(values[col]));
        }
        actionTable_->setRowCount(static_cast<int>(row->actions.size()));
        for (size_t r = 0; r < row->actions.size(); ++r) {
            const auto& a = row->actions[r];
            const QString values[5] = {QString::fromStdString(a.type), QString::fromStdString(a.target),
                                       QString::fromStdString(a.property), QString::fromStdString(a.value),
                                       QString::fromStdString(a.value2)};
            for (int col = 0; col < 5; ++col) actionTable_->setItem(static_cast<int>(r), col, new QTableWidgetItem(values[col]));
        }
    } else {
        QTreeWidgetItem* item = tree_->currentItem();
        if (item && item->data(0, Qt::UserRole).toString() == "group") {
            selectionLabel_->setText(QStringLiteral("Group selected. Use Add Event to add a row, or double-click the group to rename it."));
        } else {
            selectionLabel_->setText(QStringLiteral("Select an event row to edit its conditions and actions."));
        }
    }
    updating_ = wasUpdating;
}

void EventSheetEditor::onTreeItemChanged(QTreeWidgetItem* item, int column) {
    if (updating_ || !item || column != 0) return;
    VisualScript* s = script();
    if (!s) return;
    const QString role = item->data(0, Qt::UserRole).toString();
    const int g = item->data(0, Qt::UserRole + 1).toInt();
    if (role == "group") {
        if (g < 0 || g >= static_cast<int>(s->eventSheet.groups.size())) return;
        const std::string name = item->text(0).trimmed().toStdString();
        if (name.empty() || name == s->eventSheet.groups[static_cast<size_t>(g)].name) {
            updating_ = true;
            item->setText(0, QString::fromStdString(s->eventSheet.groups[static_cast<size_t>(g)].name));
            updating_ = false;
            return;
        }
        controller_->beginEdit("Rename Event Group");
        s->eventSheet.groups[static_cast<size_t>(g)].name = name;
        controller_->endEdit();
    } else if (role == "row") {
        const int r = item->data(0, Qt::UserRole + 2).toInt();
        if (g < 0 || g >= static_cast<int>(s->eventSheet.groups.size())) return;
        auto& rows = s->eventSheet.groups[static_cast<size_t>(g)].rows;
        if (r < 0 || r >= static_cast<int>(rows.size())) return;
        const bool enabled = item->checkState(0) == Qt::Checked;
        if (rows[static_cast<size_t>(r)].enabled == enabled) return;
        controller_->beginEdit("Toggle Event Row");
        rows[static_cast<size_t>(r)].enabled = enabled;
        controller_->endEdit();
    }
}

void EventSheetEditor::onCondChanged(QTableWidgetItem* item) {
    if (updating_ || !item) return;
    EventRow* row = currentRowPtr();
    if (!row) return;
    const int r = item->row();
    const int col = item->column();
    if (r < 0 || r >= static_cast<int>(row->conditions.size())) return;
    const std::string value = item->text().toStdString();
    controller_->beginEdit("Edit Condition", "vs.cond");
    EventCondition& c = row->conditions[static_cast<size_t>(r)];
    switch (col) {
    case 0: c.type = value; break;
    case 1: c.subject = value; break;
    case 2: c.op = value; break;
    case 3: c.value = value; break;
    default: break;
    }
    controller_->endEdit();
    updateRowSummary();
}

void EventSheetEditor::onActionChanged(QTableWidgetItem* item) {
    if (updating_ || !item) return;
    EventRow* row = currentRowPtr();
    if (!row) return;
    const int r = item->row();
    const int col = item->column();
    if (r < 0 || r >= static_cast<int>(row->actions.size())) return;
    const std::string value = item->text().toStdString();
    controller_->beginEdit("Edit Action", "vs.action");
    EventAction& a = row->actions[static_cast<size_t>(r)];
    switch (col) {
    case 0: a.type = value; break;
    case 1: a.target = value; break;
    case 2: a.property = value; break;
    case 3: a.value = value; break;
    case 4: a.value2 = value; break;
    default: break;
    }
    controller_->endEdit();
    updateRowSummary();
}

void EventSheetEditor::updateRowSummary() {
    EventRow* row = currentRowPtr();
    if (!row) return;
    if (QTreeWidgetItem* groupItem = tree_->topLevelItem(currentGroup_)) {
        if (QTreeWidgetItem* rowItem = groupItem->child(currentRow_)) {
            updating_ = true;
            rowItem->setText(0, rowLabel(*row));
            updating_ = false;
        }
    }
    selectionLabel_->setText(QStringLiteral("Editing: ") + rowLabel(*row));
}

void EventSheetEditor::addGroup() {
    VisualScript* s = script();
    if (!s) return;
    controller_->beginEdit("Add Event Group");
    EventGroup group;
    group.name = "Events " + std::to_string(s->eventSheet.groups.size() + 1);
    s->eventSheet.groups.push_back(group);
    currentGroup_ = static_cast<int>(s->eventSheet.groups.size()) - 1;
    currentRow_ = -1;
    controller_->endEdit();
    refreshTree();
}

void EventSheetEditor::addRow() {
    VisualScript* s = script();
    if (!s) return;
    controller_->beginEdit("Add Event Row");
    if (s->eventSheet.groups.empty()) {
        EventGroup group;
        group.name = "Events";
        s->eventSheet.groups.push_back(group);
    }
    int g = currentGroup_;
    if (g < 0 || g >= static_cast<int>(s->eventSheet.groups.size())) g = static_cast<int>(s->eventSheet.groups.size()) - 1;
    EventRow row;
    EventCondition condition;
    condition.type = "always";
    row.conditions.push_back(condition);
    EventAction action;
    action.type = "log";
    action.value = "\"Hello\"";
    row.actions.push_back(action);
    auto& rows = s->eventSheet.groups[static_cast<size_t>(g)].rows;
    rows.push_back(row);
    currentGroup_ = g;
    currentRow_ = static_cast<int>(rows.size()) - 1;
    controller_->endEdit();
    refreshTree();
}

void EventSheetEditor::deleteSelected() {
    VisualScript* s = script();
    if (!s || currentGroup_ < 0 || currentGroup_ >= static_cast<int>(s->eventSheet.groups.size())) return;
    if (currentRow_ >= 0) {
        controller_->beginEdit("Delete Event Row");
        auto& rows = s->eventSheet.groups[static_cast<size_t>(currentGroup_)].rows;
        if (currentRow_ < static_cast<int>(rows.size())) rows.erase(rows.begin() + currentRow_);
        controller_->endEdit();
        currentRow_ = -1;
    } else {
        controller_->beginEdit("Delete Event Group");
        s->eventSheet.groups.erase(s->eventSheet.groups.begin() + currentGroup_);
        controller_->endEdit();
        currentGroup_ = -1;
    }
    refreshTree();
}

void EventSheetEditor::addCondition() {
    EventRow* row = currentRowPtr();
    if (!row) return;
    controller_->beginEdit("Add Condition");
    EventCondition condition;
    condition.type = "variableCompare";
    condition.subject = "score";
    condition.op = ">=";
    condition.value = "1";
    row->conditions.push_back(condition);
    controller_->endEdit();
    refreshTree();
}

void EventSheetEditor::removeCondition() {
    EventRow* row = currentRowPtr();
    if (!row) return;
    int index = condTable_->currentRow();
    if (index < 0 || index >= static_cast<int>(row->conditions.size())) return;
    controller_->beginEdit("Remove Condition");
    row->conditions.erase(row->conditions.begin() + index);
    controller_->endEdit();
    refreshTree();
}

void EventSheetEditor::addAction() {
    EventRow* row = currentRowPtr();
    if (!row) return;
    controller_->beginEdit("Add Action");
    EventAction action;
    action.type = "log";
    action.value = "\"Hello\"";
    row->actions.push_back(action);
    controller_->endEdit();
    refreshTree();
}

void EventSheetEditor::removeAction() {
    EventRow* row = currentRowPtr();
    if (!row) return;
    int index = actionTable_->currentRow();
    if (index < 0 || index >= static_cast<int>(row->actions.size())) return;
    controller_->beginEdit("Remove Action");
    row->actions.erase(row->actions.begin() + index);
    controller_->endEdit();
    refreshTree();
}

// ============================================================================
// BlockEditor
// ============================================================================

namespace {

struct BlockTypeInfo {
    const char* type;
    const char* label;
    bool container;
};

const BlockTypeInfo kBlockTypes[] = {
    {"event_when_started", "When Started", true},
    {"event_every_update", "Every Update", true},
    {"event_when_key", "When Key Pressed", true},
    {"event_when_clicked", "When Object Clicked", true},
    {"event_when_collision", "When Collision", true},
    {"event_when_message", "When Message Received", true},
    {"event_every_seconds", "Every N Seconds", true},
    {"function_define", "Define Function", true},
    {"variables_set", "Set Variable", false},
    {"variables_change", "Change Variable", false},
    {"object_set_property", "Set Object Property", false},
    {"object_move_by", "Move Object By", false},
    {"object_spawn", "Spawn Object", false},
    {"object_destroy", "Destroy Object", false},
    {"scene_goto", "Go To Scene", false},
    {"scene_next", "Next Scene", false},
    {"sound_play", "Play Sound", false},
    {"event_emit", "Emit Message", false},
    {"debug_log", "Log", false},
    {"function_call", "Call Function", false},
    {"control_if", "If ... Then", true},
    {"control_repeat", "Repeat N Times", true},
    {"control_return", "Return", false},
    {"control_break", "Break", false},
    {"control_continue", "Continue", false},
};

const BlockTypeInfo* findBlockType(const std::string& type) {
    for (const auto& info : kBlockTypes) {
        if (type == info.type) return &info;
    }
    return nullptr;
}

bool isContainerBlock(const std::string& type) {
    const BlockTypeInfo* info = findBlockType(type);
    return info && info->container;
}

QString blockLabel(const std::string& type) {
    const BlockTypeInfo* info = findBlockType(type);
    return info ? QString::fromLatin1(info->label) : QString::fromStdString(type);
}

VisualBlock makeBlockTemplate(const std::string& type) {
    VisualBlock block;
    block.id = ids::generate("blk");
    block.type = type;
    if (type == "event_when_key") block.inputs["key"] = "Space";
    else if (type == "event_when_collision") { block.inputs["a"] = "ObjectA"; block.inputs["b"] = "ObjectB"; }
    else if (type == "event_when_message") block.inputs["message"] = "message";
    else if (type == "event_every_seconds") block.inputs["seconds"] = "1";
    else if (type == "function_define") block.inputs["name"] = "MyFunction";
    else if (type == "variables_set") { block.inputs["variable"] = "score"; block.inputs["value"] = "0"; }
    else if (type == "variables_change") { block.inputs["variable"] = "score"; block.inputs["value"] = "1"; }
    else if (type == "object_set_property") { block.inputs["object"] = ""; block.inputs["property"] = "x"; block.inputs["value"] = "0"; }
    else if (type == "object_move_by") { block.inputs["object"] = ""; block.inputs["dx"] = "10"; block.inputs["dy"] = "0"; }
    else if (type == "object_spawn") { block.inputs["name"] = ""; block.inputs["x"] = "0"; block.inputs["y"] = "0"; }
    else if (type == "object_destroy") block.inputs["object"] = "";
    else if (type == "scene_goto") block.inputs["scene"] = "";
    else if (type == "sound_play") block.inputs["sound"] = "";
    else if (type == "event_emit") { block.inputs["message"] = "ping"; block.inputs["payload"] = "\"\""; }
    else if (type == "debug_log") block.inputs["value"] = "\"Hello\"";
    else if (type == "function_call") { block.inputs["name"] = "MyFunction"; block.inputs["args"] = ""; }
    else if (type == "control_if") block.inputs["condition"] = "true";
    else if (type == "control_repeat") block.inputs["times"] = "3";
    else if (type == "control_return") block.inputs["value"] = "";
    return block;
}

QString blockSummary(const VisualBlock& block) {
    QString text = blockLabel(block.type);
    if (!block.inputs.empty()) {
        QStringList parts;
        for (const auto& [key, value] : block.inputs) {
            parts << QString::fromStdString(key + "=" + value);
        }
        text += QStringLiteral("  [") + parts.join(QStringLiteral(", ")) + QStringLiteral("]");
    }
    return text;
}

VisualBlock* resolveBlockAt(VisualScript& script, const std::string& path) {
    size_t pos = 0;
    auto readNumber = [&](size_t& p) -> int {
        size_t start = p;
        while (p < path.size() && std::isdigit(static_cast<unsigned char>(path[p]))) ++p;
        if (start == p) return -1;
        return std::stoi(path.substr(start, p - start));
    };
    if (path.empty()) return nullptr;
    int index = readNumber(pos);
    if (index < 0 || index >= static_cast<int>(script.blocks.size())) return nullptr;
    VisualBlock* current = &script.blocks[static_cast<size_t>(index)];
    while (pos < path.size()) {
        char branch = path[pos++];
        int childIndex = readNumber(pos);
        if (childIndex < 0) return nullptr;
        std::vector<VisualBlock>* list = nullptr;
        if (branch == 'b') list = &current->body;
        else if (branch == 'e' && current->type == "control_if") list = &current->elseBody;
        if (!list || childIndex >= static_cast<int>(list->size())) return nullptr;
        current = &(*list)[static_cast<size_t>(childIndex)];
    }
    return current;
}

// Finds the list that contains the block at path and its index in that list.
bool locateBlock(VisualScript& script, const std::string& path, std::vector<VisualBlock>*& list, int& index) {
    if (path.empty()) return false;
    int branchPos = -1;
    for (int i = static_cast<int>(path.size()) - 1; i >= 0; --i) {
        if (path[static_cast<size_t>(i)] == 'b' || path[static_cast<size_t>(i)] == 'e') {
            branchPos = i;
            break;
        }
    }
    if (branchPos < 0) {
        list = &script.blocks;
        index = std::stoi(path);
        return index >= 0 && index < static_cast<int>(list->size());
    }
    VisualBlock* parent = resolveBlockAt(script, path.substr(0, static_cast<size_t>(branchPos)));
    if (!parent) return false;
    char branch = path[static_cast<size_t>(branchPos)];
    list = branch == 'b' ? &parent->body : &parent->elseBody;
    index = std::stoi(path.substr(static_cast<size_t>(branchPos) + 1));
    return index >= 0 && index < static_cast<int>(list->size());
}

QTreeWidgetItem* findBlockItem(QTreeWidget* tree, const QString& path) {
    QTreeWidgetItemIterator it(tree);
    while (*it) {
        if ((*it)->data(0, Qt::UserRole).toString() == path) return *it;
        ++it;
    }
    return nullptr;
}

} // namespace

BlockEditor::BlockEditor(DocumentController* controller, QWidget* parent)
    : QWidget(parent), controller_(controller) {
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(6, 6, 6, 6);
    root->setSpacing(5);

    auto* toolbar = new QHBoxLayout();
    typeCombo_ = new QComboBox(this);
    for (const auto& info : kBlockTypes) {
        typeCombo_->addItem(QStringLiteral("%1  (%2)").arg(QString::fromLatin1(info.label), QString::fromLatin1(info.type)),
                            QString::fromLatin1(info.type));
    }
    auto* addButton = new QPushButton(QStringLiteral("Add Block"), this);
    auto* addElseButton = new QPushButton(QStringLiteral("Add to Else"), this);
    auto* deleteButton = new QPushButton(QStringLiteral("Delete"), this);
    toolbar->addWidget(new QLabel(QStringLiteral("Block:"), this));
    toolbar->addWidget(typeCombo_, 1);
    toolbar->addWidget(addButton);
    toolbar->addWidget(addElseButton);
    toolbar->addWidget(deleteButton);
    root->addLayout(toolbar);

    auto* splitter = new QSplitter(Qt::Vertical, this);
    tree_ = new QTreeWidget(splitter);
    tree_->setHeaderHidden(true);
    tree_->setIndentation(16);
    tree_->setSelectionMode(QAbstractItemView::SingleSelection);
    tree_->setMinimumHeight(110);
    splitter->addWidget(tree_);

    auto* bottom = new QWidget(splitter);
    auto* bottomLayout = new QVBoxLayout(bottom);
    bottomLayout->setContentsMargins(0, 4, 0, 0);
    bottomLayout->setSpacing(4);
    auto* headerRow = new QHBoxLayout();
    selectedLabel_ = new QLabel(QStringLiteral("Select a block to edit its inputs."), bottom);
    selectedLabel_->setWordWrap(true);
    auto* addInputButton = new QPushButton(QStringLiteral("+ Input"), bottom);
    auto* removeInputButton = new QPushButton(QStringLiteral("- Input"), bottom);
    headerRow->addWidget(selectedLabel_, 1);
    headerRow->addWidget(addInputButton);
    headerRow->addWidget(removeInputButton);
    bottomLayout->addLayout(headerRow);

    inputs_ = new QTableWidget(0, 2, bottom);
    inputs_->setHorizontalHeaderLabels({QStringLiteral("Input"), QStringLiteral("Value (expression or raw text)")});
    inputs_->horizontalHeader()->setSectionResizeMode(0, QHeaderView::ResizeToContents);
    inputs_->horizontalHeader()->setSectionResizeMode(1, QHeaderView::Stretch);
    inputs_->verticalHeader()->setVisible(false);
    inputs_->setEditTriggers(QAbstractItemView::DoubleClicked | QAbstractItemView::SelectedClicked |
                             QAbstractItemView::EditKeyPressed);
    inputs_->setMinimumHeight(80);
    bottomLayout->addWidget(inputs_);
    splitter->addWidget(bottom);
    splitter->setStretchFactor(0, 3);
    splitter->setStretchFactor(1, 2);
    root->addWidget(splitter, 1);

    auto* hint = new QLabel(QStringLiteral(
        "Blocks run top to bottom. Event blocks and Define Function are top-level containers. "
        "Select a container and press Add Block to put statements inside it. \"Add to Else\" fills the else "
        "branch of a selected If block."), this);
    hint->setWordWrap(true);
    hint->setStyleSheet(QStringLiteral("color: palette(mid); font-size: 11px;"));
    root->addWidget(hint);

    connect(addButton, &QPushButton::clicked, this, [this]() { addBlock(false); });
    connect(addElseButton, &QPushButton::clicked, this, [this]() { addBlock(true); });
    connect(deleteButton, &QPushButton::clicked, this, &BlockEditor::deleteBlock);
    connect(addInputButton, &QPushButton::clicked, this, &BlockEditor::addInput);
    connect(removeInputButton, &QPushButton::clicked, this, &BlockEditor::removeInput);
    connect(inputs_, &QTableWidget::itemChanged, this, &BlockEditor::onInputChanged);
    connect(tree_, &QTreeWidget::currentItemChanged, this, [this](QTreeWidgetItem*, QTreeWidgetItem*) { refreshInputs(); });

    refresh();
}

VisualScript* BlockEditor::script() {
    if (scriptId_.empty()) return nullptr;
    return findVisualScript(controller_->project(), scriptId_);
}

VisualBlock* BlockEditor::selectedBlock(QString* pathOut) {
    VisualScript* s = script();
    if (!s) return nullptr;
    QTreeWidgetItem* item = tree_->currentItem();
    if (!item) return nullptr;
    const QString path = item->data(0, Qt::UserRole).toString();
    if (pathOut) *pathOut = path;
    return resolveBlockAt(*s, path.toStdString());
}

void BlockEditor::refresh() { refreshTree(); }

void BlockEditor::refreshTree() {
    VisualScript* s = script();
    const QString keepPath = tree_->currentItem() ? tree_->currentItem()->data(0, Qt::UserRole).toString() : QString();
    updating_ = true;
    tree_->clear();
    if (s) {
        std::function<void(QTreeWidgetItem*, const std::vector<VisualBlock>&, const QString&, bool)> addList =
            [&](QTreeWidgetItem* parent, const std::vector<VisualBlock>& blocks, const QString& parentPath, bool isElse) {
                for (size_t i = 0; i < blocks.size(); ++i) {
                    const VisualBlock& block = blocks[i];
                    const QString path = parentPath + QString::number(i);
                    QTreeWidgetItem* item = parent ? new QTreeWidgetItem(parent) : new QTreeWidgetItem(tree_);
                    QString text = blockSummary(block);
                    if (isElse) text = QStringLiteral("else ▸ ") + text;
                    item->setText(0, text);
                    item->setData(0, Qt::UserRole, path);
                    item->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable);
                    bool container = isContainerBlock(block.type);
                    if (container || block.type == "control_if") {
                        addList(item, block.body, path + "b", false);
                        if (block.type == "control_if") addList(item, block.elseBody, path + "e", true);
                        item->setExpanded(true);
                    }
                    if (container) {
                        QFont font = item->font(0);
                        font.setBold(true);
                        item->setFont(0, font);
                    }
                }
            };
        addList(nullptr, s->blocks, QString(), false);
    }
    updating_ = false;
    if (!keepPath.isEmpty()) {
        if (QTreeWidgetItem* item = findBlockItem(tree_, keepPath)) tree_->setCurrentItem(item);
    }
    refreshInputs();
}

void BlockEditor::refreshInputs() {
    updating_ = true;
    inputs_->setRowCount(0);
    VisualBlock* block = selectedBlock();
    inputs_->setEnabled(block != nullptr);
    if (block) {
        selectedLabel_->setText(QStringLiteral("%1  —  id %2").arg(blockLabel(block->type), QString::fromStdString(block->id)));
        int row = 0;
        for (const auto& [key, value] : block->inputs) {
            inputs_->insertRow(row);
            auto* keyItem = new QTableWidgetItem(QString::fromStdString(key));
            keyItem->setFlags(Qt::ItemIsEnabled | Qt::ItemIsSelectable);
            inputs_->setItem(row, 0, keyItem);
            inputs_->setItem(row, 1, new QTableWidgetItem(QString::fromStdString(value)));
            ++row;
        }
    } else {
        selectedLabel_->setText(QStringLiteral("Select a block to edit its inputs."));
    }
    updating_ = false;
}

void BlockEditor::addBlock(bool toElse) {
    VisualScript* s = script();
    if (!s) return;
    const std::string type = typeCombo_->currentData().toString().toStdString();
    QTreeWidgetItem* currentItem = tree_->currentItem();
    const QString selectedPath = currentItem ? currentItem->data(0, Qt::UserRole).toString() : QString();
    VisualBlock block = makeBlockTemplate(type);

    controller_->beginEdit("Add Block");
    std::vector<VisualBlock>* list = nullptr;
    int insertIndex = 0;
    QString newPath;
    VisualBlock* selected = selectedPath.isEmpty() ? nullptr : resolveBlockAt(*s, selectedPath.toStdString());
    if (selected) {
        if (toElse) {
            if (selected->type != "control_if") {
                controller_->endEdit();
                emit controller_->logMessage(QStringLiteral("\"Add to Else\" needs a selected If block."));
                return;
            }
            list = &selected->elseBody;
            insertIndex = static_cast<int>(list->size());
            newPath = selectedPath + "e" + QString::number(insertIndex);
        } else if (isContainerBlock(selected->type)) {
            list = &selected->body;
            insertIndex = static_cast<int>(list->size());
            newPath = selectedPath + "b" + QString::number(insertIndex);
        } else {
            std::vector<VisualBlock>* parentList = nullptr;
            int index = 0;
            if (!locateBlock(*s, selectedPath.toStdString(), parentList, index)) {
                controller_->endEdit();
                return;
            }
            list = parentList;
            insertIndex = index + 1;
            newPath = selectedPath.left(selectedPath.size() - QString::number(index).size()) + QString::number(insertIndex);
        }
    } else {
        list = &s->blocks;
        insertIndex = static_cast<int>(list->size());
        newPath = QString::number(insertIndex);
    }
    list->insert(list->begin() + insertIndex, block);
    controller_->endEdit();
    refreshTree();
    if (QTreeWidgetItem* item = findBlockItem(tree_, newPath)) tree_->setCurrentItem(item);
    refreshInputs();
}

void BlockEditor::deleteBlock() {
    VisualScript* s = script();
    if (!s) return;
    QTreeWidgetItem* currentItem = tree_->currentItem();
    if (!currentItem) return;
    const QString path = currentItem->data(0, Qt::UserRole).toString();
    std::vector<VisualBlock>* list = nullptr;
    int index = 0;
    if (!locateBlock(*s, path.toStdString(), list, index)) return;
    controller_->beginEdit("Delete Block");
    list->erase(list->begin() + index);
    controller_->endEdit();
    refreshTree();
}

void BlockEditor::addInput() {
    VisualBlock* block = selectedBlock();
    if (!block) return;
    bool ok = false;
    const QString text = QInputDialog::getText(this, QStringLiteral("Add Block Input"),
                                               QStringLiteral("Input as name=value (for example value=10):"),
                                               QLineEdit::Normal, QStringLiteral("value="), &ok);
    if (!ok) return;
    const int eq = text.indexOf('=');
    if (eq <= 0) return;
    const std::string key = text.left(eq).trimmed().toStdString();
    const std::string value = text.mid(eq + 1).toStdString();
    if (key.empty()) return;
    QString path;
    selectedBlock(&path);
    controller_->beginEdit("Add Block Input");
    if (VisualBlock* target = resolveBlockAt(*script(), path.toStdString())) target->inputs[key] = value;
    controller_->endEdit();
    refreshTree();
    if (QTreeWidgetItem* item = findBlockItem(tree_, path)) tree_->setCurrentItem(item);
    refreshInputs();
}

void BlockEditor::removeInput() {
    QTableWidgetItem* item = inputs_->currentItem();
    if (!item) return;
    const std::string key = inputs_->item(item->row(), 0)->text().toStdString();
    QString path;
    selectedBlock(&path);
    if (path.isEmpty()) return;
    controller_->beginEdit("Remove Block Input");
    if (VisualBlock* target = resolveBlockAt(*script(), path.toStdString())) target->inputs.erase(key);
    controller_->endEdit();
    refreshTree();
    if (QTreeWidgetItem* treeItem = findBlockItem(tree_, path)) tree_->setCurrentItem(treeItem);
    refreshInputs();
}

void BlockEditor::onInputChanged(QTableWidgetItem* item) {
    if (updating_ || !item || item->column() != 1) return;
    QString path;
    VisualBlock* block = selectedBlock(&path);
    if (!block) return;
    QTableWidgetItem* keyItem = inputs_->item(item->row(), 0);
    if (!keyItem) return;
    const std::string key = keyItem->text().toStdString();
    const std::string value = item->text().toStdString();
    controller_->beginEdit("Edit Block Input", "vs.blockinput");
    if (VisualBlock* target = resolveBlockAt(*script(), path.toStdString())) target->inputs[key] = value;
    controller_->endEdit();
    if (QTreeWidgetItem* treeItem = findBlockItem(tree_, path)) {
        updating_ = true;
        treeItem->setText(0, blockSummary(*resolveBlockAt(*script(), path.toStdString())));
        updating_ = false;
    }
}

// ============================================================================
// NodeGraphView (defined here, used by NodeEditor)
// ============================================================================

class NodeGraphView : public QWidget {
public:
    explicit NodeGraphView(DocumentController* controller, QWidget* parent = nullptr)
        : QWidget(parent), controller_(controller) {
        setFocusPolicy(Qt::StrongFocus);
        setMinimumSize(320, 220);
        setMouseTracking(true);
        setAttribute(Qt::WA_OpaquePaintEvent, true);
    }

    void setScriptId(const std::string& id) {
        scriptId_ = id;
        selectedNode_.clear();
        selectedLink_.clear();
        update();
        notifySelection();
    }

    std::string selectedNodeId() const { return selectedNode_; }
    void selectNode(const std::string& id) {
        selectedNode_ = id;
        selectedLink_.clear();
        update();
        notifySelection();
    }
    void setSelectionCallback(std::function<void()> cb) { selectionCb_ = std::move(cb); }

    void deleteSelection() {
        VisualScript* s = script();
        if (!s) return;
        if (!selectedNode_.empty()) {
            const std::string id = selectedNode_;
            controller_->beginEdit("Delete Node");
            s->links.erase(std::remove_if(s->links.begin(), s->links.end(),
                                          [&](const VisualLink& l) { return l.fromNode == id || l.toNode == id; }),
                           s->links.end());
            s->nodes.erase(std::remove_if(s->nodes.begin(), s->nodes.end(),
                                          [&](const VisualNode& n) { return n.id == id; }),
                           s->nodes.end());
            controller_->endEdit();
            selectedNode_.clear();
            update();
            notifySelection();
            return;
        }
        if (!selectedLink_.empty()) {
            const std::string id = selectedLink_;
            controller_->beginEdit("Delete Link");
            s->links.erase(std::remove_if(s->links.begin(), s->links.end(),
                                          [&](const VisualLink& l) { return l.id == id; }),
                           s->links.end());
            controller_->endEdit();
            selectedLink_.clear();
            update();
        }
    }

protected:
    void paintEvent(QPaintEvent*) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;

private:
    struct PinRef {
        bool valid = false;
        std::string nodeId;
        std::string pin;
        bool isOutput = false;
        bool isExec = false;
        QPointF pos;
    };
    struct NodeGeom {
        const VisualNode* node = nullptr;
        const scripting::NodeTypeDesc* desc = nullptr;
        QRectF rect;
        std::vector<std::pair<const scripting::NodePinDesc*, QPointF>> inputs;
        std::vector<std::pair<const scripting::NodePinDesc*, QPointF>> outputs;
    };

    static constexpr double kNodeW = 178.0;
    static constexpr double kHeaderH = 26.0;
    static constexpr double kRowH = 19.0;

    DocumentController* controller_;
    std::string scriptId_;
    std::string selectedNode_;
    std::string selectedLink_;
    std::function<void()> selectionCb_;
    bool panning_ = false;
    bool draggingNode_ = false;
    bool linking_ = false;
    double panX_ = 0.0;
    double panY_ = 0.0;
    QPointF pressPos_;
    QPointF lastPos_;
    QPointF mousePos_;
    QPointF nodeDragOffset_;
    PinRef linkFrom_;

    VisualScript* script() {
        if (scriptId_.empty()) return nullptr;
        return findVisualScript(controller_->project(), scriptId_);
    }
    const VisualScript* script() const {
        if (scriptId_.empty()) return nullptr;
        return findVisualScript(controller_->project(), scriptId_);
    }
    void notifySelection() {
        if (selectionCb_) selectionCb_();
    }

    std::vector<NodeGeom> geometry() const {
        std::vector<NodeGeom> out;
        const VisualScript* s = script();
        if (!s) return out;
        for (const VisualNode& node : s->nodes) {
            NodeGeom geom;
            geom.node = &node;
            geom.desc = scripting::findNodeType(node.type);
            int inputCount = 0;
            int outputCount = 0;
            if (geom.desc) {
                for (const auto& pin : geom.desc->pins) {
                    if (pin.isOutput) ++outputCount;
                    else ++inputCount;
                }
            }
            int rows = std::max({1, inputCount, outputCount});
            double height = kHeaderH + rows * kRowH + 8.0;
            geom.rect = QRectF(node.x + panX_, node.y + panY_, kNodeW, height);
            int inRow = 0;
            int outRow = 0;
            if (geom.desc) {
                for (const auto& pin : geom.desc->pins) {
                    if (pin.isOutput) {
                        QPointF p(geom.rect.right(), geom.rect.top() + kHeaderH + kRowH * 0.5 + outRow * kRowH);
                        geom.outputs.push_back({&pin, p});
                        ++outRow;
                    } else {
                        QPointF p(geom.rect.left(), geom.rect.top() + kHeaderH + kRowH * 0.5 + inRow * kRowH);
                        geom.inputs.push_back({&pin, p});
                        ++inRow;
                    }
                }
            }
            out.push_back(std::move(geom));
        }
        return out;
    }

    PinRef pinAt(const QPointF& pos) const {
        auto geoms = geometry();
        for (auto it = geoms.rbegin(); it != geoms.rend(); ++it) {
            auto check = [&](const std::vector<std::pair<const scripting::NodePinDesc*, QPointF>>& pins, bool output) -> PinRef {
                for (const auto& [pin, p] : pins) {
                    if (QLineF(p, pos).length() <= 8.0) {
                        PinRef ref;
                        ref.valid = true;
                        ref.nodeId = it->node->id;
                        ref.pin = pin->name;
                        ref.isOutput = output;
                        ref.isExec = pin->kind == scripting::NodePinDesc::Kind::Exec;
                        ref.pos = p;
                        return ref;
                    }
                }
                return PinRef{};
            };
            PinRef found = check(it->outputs, true);
            if (found.valid) return found;
            found = check(it->inputs, false);
            if (found.valid) return found;
        }
        return PinRef{};
    }

    std::string linkAt(const QPointF& pos) const {
        const VisualScript* s = script();
        if (!s) return {};
        auto geoms = geometry();
        auto pinPos = [&](const std::string& nodeId, const std::string& pinName, bool output, QPointF& out) -> bool {
            for (const auto& geom : geoms) {
                if (geom.node->id != nodeId) continue;
                const auto& pins = output ? geom.outputs : geom.inputs;
                for (const auto& [pin, p] : pins) {
                    if (pin->name == pinName) {
                        out = p;
                        return true;
                    }
                }
            }
            return false;
        };
        for (const auto& link : s->links) {
            QPointF a, b;
            if (!pinPos(link.fromNode, link.fromPin, true, a) || !pinPos(link.toNode, link.toPin, false, b)) continue;
            QPainterPath path;
            path.moveTo(a);
            double dx = std::max(40.0, std::abs(b.x() - a.x()) * 0.5);
            path.cubicTo(a + QPointF(dx, 0), b - QPointF(dx, 0), b);
            for (int i = 0; i <= 24; ++i) {
                QPointF sample = path.pointAtPercent(i / 24.0);
                if (QLineF(sample, pos).length() <= 6.0) return link.id;
            }
        }
        return {};
    }
};

static QColor categoryColor(const std::string& category) {
    if (category == "Events") return QColor("#c9822b");
    if (category == "Actions") return QColor("#3d7fd1");
    if (category == "Flow") return QColor("#7a5cd6");
    if (category == "Functions") return QColor("#2e9e6b");
    return QColor("#5a6270");
}

void NodeGraphView::paintEvent(QPaintEvent*) {
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing, true);
    const QColor base = palette().base().color();
    const QColor text = palette().text().color();
    const QColor highlight = palette().highlight().color();
    const QColor mid = palette().mid().color();
    p.fillRect(rect(), base);

    // Dotted grid, shifted by the pan offset.
    p.setPen(QPen(mid, 1.0));
    double spacing = 24.0;
    double offX = std::fmod(panX_, spacing);
    double offY = std::fmod(panY_, spacing);
    if (offX > 0) offX -= spacing;
    if (offY > 0) offY -= spacing;
    for (double y = offY; y < height(); y += spacing) {
        for (double x = offX; x < width(); x += spacing) {
            p.drawPoint(QPointF(x, y));
        }
    }

    const VisualScript* s = script();
    if (!s) {
        p.setPen(mid);
        p.drawText(rect(), Qt::AlignCenter, QStringLiteral("Select or create a node script."));
        return;
    }

    auto geoms = geometry();
    auto findGeom = [&](const std::string& id) -> const NodeGeom* {
        for (const auto& geom : geoms) {
            if (geom.node->id == id) return &geom;
        }
        return nullptr;
    };
    auto pinPos = [&](const NodeGeom* geom, const std::string& pinName, bool output, QPointF& out) -> bool {
        if (!geom) return false;
        const auto& pins = output ? geom->outputs : geom->inputs;
        for (const auto& [pin, pos] : pins) {
            if (pin->name == pinName) {
                out = pos;
                return true;
            }
        }
        return false;
    };

    // Links.
    for (const auto& link : s->links) {
        const NodeGeom* from = findGeom(link.fromNode);
        const NodeGeom* to = findGeom(link.toNode);
        QPointF a, b;
        if (!pinPos(from, link.fromPin, true, a) || !pinPos(to, link.toPin, false, b)) continue;
        bool exec = false;
        for (const auto& [pin, pos] : from->outputs) {
            if (pin->name == link.fromPin) exec = pin->kind == scripting::NodePinDesc::Kind::Exec;
        }
        QPainterPath path;
        path.moveTo(a);
        double dx = std::max(40.0, std::abs(b.x() - a.x()) * 0.5);
        path.cubicTo(a + QPointF(dx, 0), b - QPointF(dx, 0), b);
        if (link.id == selectedLink_) {
            p.setPen(QPen(QColor("#ffd166"), 3.0));
        } else {
            p.setPen(QPen(exec ? QColor(200, 204, 212) : highlight, 2.0));
        }
        p.setBrush(Qt::NoBrush);
        p.drawPath(path);
    }

    // Nodes.
    for (const auto& geom : geoms) {
        const bool selected = geom.node->id == selectedNode_;
        QColor bodyColor = palette().window().color();
        if (bodyColor.lightness() < 128) bodyColor = bodyColor.lighter(112);
        p.setPen(QPen(selected ? highlight : mid, selected ? 2.0 : 1.0));
        p.setBrush(bodyColor);
        p.drawRoundedRect(geom.rect, 6, 6);
        QRectF header(geom.rect.left(), geom.rect.top(), geom.rect.width(), kHeaderH);
        QPainterPath headerPath;
        headerPath.addRoundedRect(header, 6, 6);
        // Square off the bottom corners of the header strip.
        QPainterPath square;
        square.addRect(QRectF(header.left(), header.bottom() - 6, header.width(), 6));
        headerPath = headerPath.united(square);
        p.setPen(Qt::NoPen);
        p.setBrush(geom.desc ? categoryColor(geom.desc->category) : QColor("#666666"));
        p.drawPath(headerPath);
        p.setPen(QColor("#ffffff"));
        QFont font = p.font();
        font.setBold(true);
        p.setFont(font);
        p.drawText(header.adjusted(8, 0, -8, 0), Qt::AlignVCenter | Qt::AlignLeft,
                   geom.desc ? QString::fromStdString(geom.desc->label) : QString::fromStdString(geom.node->type));
        font.setBold(false);
        font.setPointSizeF(std::max(7.0, font.pointSizeF() - 1.0));
        p.setFont(font);

        auto drawPins = [&](const std::vector<std::pair<const scripting::NodePinDesc*, QPointF>>& pins, bool output) {
            for (const auto& [pin, pos] : pins) {
                bool exec = pin->kind == scripting::NodePinDesc::Kind::Exec;
                QColor color = exec ? QColor(230, 232, 236) : highlight;
                p.setPen(QPen(color.darker(140), 1.0));
                p.setBrush(color);
                if (exec) p.drawEllipse(pos, 4.0, 4.0);
                else p.drawRect(QRectF(pos.x() - 4.0, pos.y() - 4.0, 8.0, 8.0));
                p.setPen(text);
                QRectF labelRect = output ? QRectF(geom.rect.left() + 6, pos.y() - kRowH * 0.5, kNodeW - 18, kRowH)
                                          : QRectF(geom.rect.left() + 12, pos.y() - kRowH * 0.5, kNodeW - 18, kRowH);
                p.drawText(labelRect, (output ? Qt::AlignVCenter | Qt::AlignRight : Qt::AlignVCenter | Qt::AlignLeft),
                           QString::fromStdString(pin->name));
            }
        };
        drawPins(geom.inputs, false);
        drawPins(geom.outputs, true);
    }

    if (s->nodes.empty()) {
        p.setPen(mid);
        p.drawText(rect().adjusted(20, 20, -20, -20), Qt::AlignCenter,
                   QStringLiteral("No nodes yet.\nPick a node type above and press Add Node."));
    }

    // Link preview.
    if (linking_ && linkFrom_.valid) {
        QPainterPath path;
        path.moveTo(linkFrom_.pos);
        double dx = std::max(40.0, std::abs(mousePos_.x() - linkFrom_.pos.x()) * 0.5);
        path.cubicTo(linkFrom_.pos + QPointF(dx, 0), mousePos_ - QPointF(dx, 0), mousePos_);
        p.setPen(QPen(highlight, 2.0, Qt::DashLine));
        p.setBrush(Qt::NoBrush);
        p.drawPath(path);
    }
}

void NodeGraphView::mousePressEvent(QMouseEvent* event) {
    setFocus();
    const QPointF pos = event->position();
    mousePos_ = pos;
    lastPos_ = pos;
    if (event->button() == Qt::MiddleButton) {
        panning_ = true;
        setCursor(Qt::ClosedHandCursor);
        return;
    }
    if (event->button() != Qt::LeftButton) return;

    PinRef pin = pinAt(pos);
    if (pin.valid) {
        if (pin.isOutput) {
            linking_ = true;
            linkFrom_ = pin;
            update();
            return;
        }
        // Clicking a connected input disconnects it.
        VisualScript* s = script();
        if (!s) return;
        for (size_t i = 0; i < s->links.size(); ++i) {
            if (s->links[i].toNode == pin.nodeId && s->links[i].toPin == pin.pin) {
                controller_->beginEdit("Disconnect Link");
                s->links.erase(s->links.begin() + static_cast<std::ptrdiff_t>(i));
                controller_->endEdit();
                update();
                return;
            }
        }
        return;
    }

    auto geoms = geometry();
    for (auto it = geoms.rbegin(); it != geoms.rend(); ++it) {
        if (!it->rect.contains(pos)) continue;
        selectedNode_ = it->node->id;
        selectedLink_.clear();
        draggingNode_ = true;
        nodeDragOffset_ = pos - it->rect.topLeft();
        controller_->beginEdit("Move Node", "vs.nodemove");
        notifySelection();
        update();
        return;
    }

    const std::string hitLink = linkAt(pos);
    if (!hitLink.empty()) {
        selectedLink_ = hitLink;
        selectedNode_.clear();
        notifySelection();
        update();
        return;
    }

    selectedNode_.clear();
    selectedLink_.clear();
    panning_ = true;
    notifySelection();
    update();
}

void NodeGraphView::mouseMoveEvent(QMouseEvent* event) {
    const QPointF pos = event->position();
    mousePos_ = pos;
    if (draggingNode_) {
        VisualScript* s = script();
        if (s) {
            for (auto& node : s->nodes) {
                if (node.id != selectedNode_) continue;
                node.x = pos.x() - panX_ - nodeDragOffset_.x();
                node.y = pos.y() - panY_ - nodeDragOffset_.y();
                break;
            }
            controller_->notifyChanged();
        }
        update();
    } else if (panning_) {
        panX_ += pos.x() - lastPos_.x();
        panY_ += pos.y() - lastPos_.y();
        update();
    } else if (linking_) {
        update();
    }
    lastPos_ = pos;
}

void NodeGraphView::mouseReleaseEvent(QMouseEvent* event) {
    const QPointF pos = event->position();
    mousePos_ = pos;
    if (draggingNode_) {
        draggingNode_ = false;
        controller_->endEdit();
        return;
    }
    if (panning_) {
        panning_ = false;
        setCursor(Qt::ArrowCursor);
        return;
    }
    if (linking_) {
        linking_ = false;
        PinRef target = pinAt(pos);
        VisualScript* s = script();
        if (s && target.valid && !target.isOutput && target.nodeId != linkFrom_.nodeId &&
            target.isExec == linkFrom_.isExec) {
            controller_->beginEdit("Connect Nodes");
            // Inputs accept a single link: replace an existing connection.
            s->links.erase(std::remove_if(s->links.begin(), s->links.end(),
                                          [&](const VisualLink& l) {
                                              return l.toNode == target.nodeId && l.toPin == target.pin;
                                          }),
                           s->links.end());
            VisualLink link;
            link.id = ids::generate("link");
            link.fromNode = linkFrom_.nodeId;
            link.fromPin = linkFrom_.pin;
            link.toNode = target.nodeId;
            link.toPin = target.pin;
            s->links.push_back(link);
            controller_->endEdit();
        }
        linkFrom_ = PinRef{};
        update();
    }
}

void NodeGraphView::keyPressEvent(QKeyEvent* event) {
    if (event->key() == Qt::Key_Delete || event->key() == Qt::Key_Backspace) {
        deleteSelection();
        return;
    }
    QWidget::keyPressEvent(event);
}

// ============================================================================
// NodeEditor
// ============================================================================

NodeEditor::NodeEditor(DocumentController* controller, QWidget* parent)
    : QWidget(parent), controller_(controller) {
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(6, 6, 6, 6);
    root->setSpacing(5);

    auto* toolbar = new QHBoxLayout();
    typeCombo_ = new QComboBox(this);
    for (const auto& desc : scripting::nodeTypeRegistry()) {
        typeCombo_->addItem(QStringLiteral("%1  —  %2").arg(QString::fromStdString(desc.category),
                                                          QString::fromStdString(desc.label)),
                            QString::fromStdString(desc.type));
    }
    auto* addButton = new QPushButton(QStringLiteral("Add Node"), this);
    auto* deleteButton = new QPushButton(QStringLiteral("Delete Selected"), this);
    toolbar->addWidget(new QLabel(QStringLiteral("Node type:"), this));
    toolbar->addWidget(typeCombo_, 1);
    toolbar->addWidget(addButton);
    toolbar->addWidget(deleteButton);
    root->addLayout(toolbar);

    auto* splitter = new QSplitter(Qt::Horizontal, this);
    graph_ = new NodeGraphView(controller_, splitter);
    graph_->setSelectionCallback([this]() { refreshSettings(); });
    splitter->addWidget(graph_);

    auto* side = new QWidget(splitter);
    auto* sideLayout = new QVBoxLayout(side);
    sideLayout->setContentsMargins(4, 0, 0, 0);
    sideLayout->setSpacing(4);
    nodeLabel_ = new QLabel(QStringLiteral("No node selected"), side);
    nodeLabel_->setWordWrap(true);
    sideLayout->addWidget(nodeLabel_);
    sideLayout->addWidget(new QLabel(QStringLiteral("Inline settings (key → value):"), side));
    settings_ = new QTableWidget(0, 2, side);
    settings_->setHorizontalHeaderLabels({QStringLiteral("Key"), QStringLiteral("Value")});
    settings_->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    settings_->verticalHeader()->setVisible(false);
    settings_->setEditTriggers(QAbstractItemView::DoubleClicked | QAbstractItemView::SelectedClicked |
                               QAbstractItemView::EditKeyPressed);
    sideLayout->addWidget(settings_, 1);
    auto* settingButtons = new QHBoxLayout();
    auto* addSettingButton = new QPushButton(QStringLiteral("+ Setting"), side);
    auto* removeSettingButton = new QPushButton(QStringLiteral("- Setting"), side);
    settingButtons->addWidget(addSettingButton);
    settingButtons->addWidget(removeSettingButton);
    sideLayout->addLayout(settingButtons);
    auto* sideHint = new QLabel(QStringLiteral(
        "Drag from an output pin to an input pin to connect nodes (exec→exec, data→data). "
        "Click a connected input or select a link and press Delete to disconnect. "
        "Drag a node to move it; drag empty space or use the middle mouse button to pan."), side);
    sideHint->setWordWrap(true);
    sideHint->setStyleSheet(QStringLiteral("color: palette(mid); font-size: 11px;"));
    sideLayout->addWidget(sideHint);
    splitter->addWidget(side);
    splitter->setStretchFactor(0, 3);
    splitter->setStretchFactor(1, 1);
    splitter->setSizes({520, 230});
    root->addWidget(splitter, 1);

    connect(addButton, &QPushButton::clicked, this, &NodeEditor::addNode);
    connect(deleteButton, &QPushButton::clicked, this, &NodeEditor::deleteSelected);
    connect(addSettingButton, &QPushButton::clicked, this, &NodeEditor::addSetting);
    connect(removeSettingButton, &QPushButton::clicked, this, &NodeEditor::removeSetting);
    connect(settings_, &QTableWidget::itemChanged, this, &NodeEditor::onSettingChanged);

    refresh();
}

VisualScript* NodeEditor::script() {
    if (scriptId_.empty()) return nullptr;
    return findVisualScript(controller_->project(), scriptId_);
}

void NodeEditor::setScriptId(const std::string& id) {
    scriptId_ = id;
    graph_->setScriptId(id);
    refreshSettings();
}

void NodeEditor::refresh() {
    graph_->update();
    refreshSettings();
}

void NodeEditor::addNode() {
    VisualScript* s = script();
    if (!s) return;
    VisualNode node;
    node.id = ids::generate("node");
    node.type = typeCombo_->currentData().toString().toStdString();
    const int count = static_cast<int>(s->nodes.size());
    node.x = 50.0 + (count % 4) * 205.0;
    node.y = 40.0 + (count / 4) * 135.0;
    if (const scripting::NodeTypeDesc* desc = scripting::findNodeType(node.type)) {
        for (const auto& pin : desc->pins) {
            if (!pin.isOutput && pin.kind == scripting::NodePinDesc::Kind::Data && !pin.defaultValue.empty()) {
                node.settings[pin.name] = pin.defaultValue;
            }
        }
    }
    const std::string id = node.id;
    controller_->beginEdit("Add Node");
    s->nodes.push_back(node);
    controller_->endEdit();
    graph_->selectNode(id);
    refreshSettings();
}

void NodeEditor::deleteSelected() {
    graph_->deleteSelection();
    refreshSettings();
}

void NodeEditor::refreshSettings() {
    updating_ = true;
    settings_->setRowCount(0);
    VisualScript* s = script();
    const std::string selected = graph_->selectedNodeId();
    VisualNode* node = nullptr;
    if (s) {
        for (auto& n : s->nodes) {
            if (n.id == selected) {
                node = &n;
                break;
            }
        }
    }
    settings_->setEnabled(node != nullptr);
    if (node) {
        nodeLabel_->setText(QStringLiteral("%1  (id %2)").arg(QString::fromStdString(node->type), QString::fromStdString(node->id)));
        int row = 0;
        for (const auto& [key, value] : node->settings) {
            settings_->insertRow(row);
            auto* keyItem = new QTableWidgetItem(QString::fromStdString(key));
            keyItem->setData(Qt::UserRole, QString::fromStdString(key));
            settings_->setItem(row, 0, keyItem);
            settings_->setItem(row, 1, new QTableWidgetItem(QString::fromStdString(value)));
            ++row;
        }
    } else {
        nodeLabel_->setText(QStringLiteral("No node selected"));
    }
    updating_ = false;
}

void NodeEditor::onSettingChanged(QTableWidgetItem* item) {
    if (updating_ || !item) return;
    VisualScript* s = script();
    const std::string selected = graph_->selectedNodeId();
    VisualNode* node = nullptr;
    if (s) {
        for (auto& n : s->nodes) {
            if (n.id == selected) {
                node = &n;
                break;
            }
        }
    }
    if (!node) return;
    QTableWidgetItem* keyItem = settings_->item(item->row(), 0);
    QTableWidgetItem* valueItem = settings_->item(item->row(), 1);
    if (!keyItem || !valueItem) return;
    const std::string oldKey = keyItem->data(Qt::UserRole).toString().toStdString();
    const std::string newKey = keyItem->text().trimmed().toStdString();
    const std::string value = valueItem->text().toStdString();
    controller_->beginEdit("Edit Node Setting", "vs.nodesetting");
    if (!oldKey.empty() && oldKey != newKey) node->settings.erase(oldKey);
    if (!newKey.empty()) node->settings[newKey] = value;
    controller_->endEdit();
    updating_ = true;
    keyItem->setData(Qt::UserRole, QString::fromStdString(newKey));
    updating_ = false;
}

void NodeEditor::addSetting() {
    VisualScript* s = script();
    const std::string selected = graph_->selectedNodeId();
    VisualNode* node = nullptr;
    if (s) {
        for (auto& n : s->nodes) {
            if (n.id == selected) {
                node = &n;
                break;
            }
        }
    }
    if (!node) return;
    bool ok = false;
    const QString text = QInputDialog::getText(this, QStringLiteral("Add Node Setting"),
                                               QStringLiteral("Setting as name=value (for example value=10):"),
                                               QLineEdit::Normal, QStringLiteral("value="), &ok);
    if (!ok) return;
    const int eq = text.indexOf('=');
    if (eq <= 0) return;
    const std::string key = text.left(eq).trimmed().toStdString();
    if (key.empty()) return;
    controller_->beginEdit("Add Node Setting");
    node->settings[key] = text.mid(eq + 1).toStdString();
    controller_->endEdit();
    refreshSettings();
}

void NodeEditor::removeSetting() {
    QTableWidgetItem* item = settings_->currentItem();
    if (!item) return;
    QTableWidgetItem* keyItem = settings_->item(item->row(), 0);
    if (!keyItem) return;
    const std::string key = keyItem->data(Qt::UserRole).toString().toStdString();
    VisualScript* s = script();
    const std::string selected = graph_->selectedNodeId();
    if (!s) return;
    controller_->beginEdit("Remove Node Setting");
    for (auto& n : s->nodes) {
        if (n.id == selected) n.settings.erase(key);
    }
    controller_->endEdit();
    refreshSettings();
}

// ============================================================================
// VisualScriptPanel
// ============================================================================

VisualScriptPanel::VisualScriptPanel(DocumentController* controller, QWidget* parent)
    : QWidget(parent), controller_(controller) {
    auto* root = new QHBoxLayout(this);
    root->setContentsMargins(6, 6, 6, 6);
    root->setSpacing(6);

    // Left: script list.
    auto* left = new QWidget(this);
    left->setFixedWidth(205);
    auto* leftLayout = new QVBoxLayout(left);
    leftLayout->setContentsMargins(0, 0, 0, 0);
    leftLayout->setSpacing(4);
    auto* listTitle = new QLabel(QStringLiteral("VISUAL SCRIPTS"), left);
    QFont titleFont = listTitle->font();
    titleFont.setBold(true);
    titleFont.setPointSizeF(titleFont.pointSizeF() - 1.0);
    listTitle->setFont(titleFont);
    listTitle->setStyleSheet(QStringLiteral("color: palette(mid);"));
    leftLayout->addWidget(listTitle);
    scriptList_ = new QListWidget(left);
    scriptList_->setAlternatingRowColors(true);
    leftLayout->addWidget(scriptList_, 1);
    auto* listButtons = new QHBoxLayout();
    auto* newButton = new QPushButton(QStringLiteral("New Script"), left);
    auto* deleteButton = new QPushButton(QStringLiteral("Delete"), left);
    listButtons->addWidget(newButton);
    listButtons->addWidget(deleteButton);
    leftLayout->addLayout(listButtons);
    root->addWidget(left);

    // Right: toolbar, hint, editor stack, compile output.
    auto* right = new QWidget(this);
    auto* rightLayout = new QVBoxLayout(right);
    rightLayout->setContentsMargins(0, 0, 0, 0);
    rightLayout->setSpacing(5);

    auto* toolbar = new QHBoxLayout();
    toolbar->addWidget(new QLabel(QStringLiteral("Name:"), right));
    nameEdit_ = new QLineEdit(right);
    nameEdit_->setMaximumWidth(190);
    toolbar->addWidget(nameEdit_);
    toolbar->addWidget(new QLabel(QStringLiteral("Target:"), right));
    targetCombo_ = new QComboBox(right);
    targetCombo_->setEditable(true);
    targetCombo_->setInsertPolicy(QComboBox::NoInsert);
    targetCombo_->setMaximumWidth(160);
    targetCombo_->setToolTip(QStringLiteral("Object this script is attached to (\"self\" refers to it). Global = none."));
    toolbar->addWidget(targetCombo_);
    toolbar->addStretch(1);
    eventTab_ = new QToolButton(right);
    eventTab_->setText(QStringLiteral("Event Sheet"));
    blocksTab_ = new QToolButton(right);
    blocksTab_->setText(QStringLiteral("Blocks"));
    nodesTab_ = new QToolButton(right);
    nodesTab_->setText(QStringLiteral("Nodes"));
    auto* group = new QButtonGroup(this);
    group->setExclusive(true);
    for (QToolButton* button : {eventTab_, blocksTab_, nodesTab_}) {
        button->setCheckable(true);
        button->setToolButtonStyle(Qt::ToolButtonTextOnly);
        button->setMinimumHeight(26);
        group->addButton(button);
        toolbar->addWidget(button);
    }
    auto* compileButton = new QPushButton(QStringLiteral("Compile"), right);
    compileButton->setToolTip(QStringLiteral("Compile the current visual script to the shared Script IR and show diagnostics"));
    toolbar->addWidget(compileButton);
    rightLayout->addLayout(toolbar);

    hintLabel_ = new QLabel(right);
    hintLabel_->setWordWrap(true);
    hintLabel_->setStyleSheet(QStringLiteral("color: palette(mid); font-size: 11px;"));
    rightLayout->addWidget(hintLabel_);

    stack_ = new QStackedWidget(right);
    eventEditor_ = new EventSheetEditor(controller_, stack_);
    blockEditor_ = new BlockEditor(controller_, stack_);
    nodeEditor_ = new NodeEditor(controller_, stack_);
    stack_->addWidget(eventEditor_);
    stack_->addWidget(blockEditor_);
    stack_->addWidget(nodeEditor_);
    rightLayout->addWidget(stack_, 1);

    output_ = new QPlainTextEdit(right);
    output_->setReadOnly(true);
    output_->setMaximumHeight(96);
    output_->setPlaceholderText(QStringLiteral("Compile results and conversion notes appear here."));
    QFont mono(QStringLiteral("monospace"));
    mono.setStyleHint(QFont::Monospace);
    output_->setFont(mono);
    rightLayout->addWidget(output_);
    root->addWidget(right, 1);

    refreshTimer_ = new QTimer(this);
    refreshTimer_->setSingleShot(true);
    refreshTimer_->setInterval(0);
    connect(refreshTimer_, &QTimer::timeout, this, &VisualScriptPanel::refreshList);

    connect(scriptList_, &QListWidget::currentRowChanged, this, [this](int row) {
        if (updating_) return;
        QListWidgetItem* item = scriptList_->item(row);
        if (!item) return;
        chooseScript(item->data(Qt::UserRole).toString().toStdString());
    });
    connect(newButton, &QPushButton::clicked, this, &VisualScriptPanel::newScript);
    connect(deleteButton, &QPushButton::clicked, this, &VisualScriptPanel::deleteScript);
    connect(nameEdit_, &QLineEdit::editingFinished, this, &VisualScriptPanel::renameScript);
    if (QLineEdit* targetEdit = targetCombo_->lineEdit()) {
        connect(targetEdit, &QLineEdit::editingFinished, this, &VisualScriptPanel::targetEdited);
    }
    connect(targetCombo_, &QComboBox::activated, this, [this](int) { targetEdited(); });
    connect(eventTab_, &QToolButton::clicked, this, [this]() { switchKind(VisualScriptKind::EventSheet); });
    connect(blocksTab_, &QToolButton::clicked, this, [this]() { switchKind(VisualScriptKind::Blocks); });
    connect(nodesTab_, &QToolButton::clicked, this, [this]() { switchKind(VisualScriptKind::Nodes); });
    connect(compileButton, &QPushButton::clicked, this, &VisualScriptPanel::compileCurrent);
    connect(controller_, &DocumentController::structureChanged, this, [this]() { refreshTimer_->start(); });
    connect(controller_, &DocumentController::targetChanged, this, [this]() { refreshTimer_->start(); });

    refreshAll();
}

VisualScript* VisualScriptPanel::currentScript() {
    if (currentId_.empty()) return nullptr;
    return findVisualScript(controller_->project(), currentId_);
}

void VisualScriptPanel::refreshAll() {
    refreshList();
    refreshCurrent();
}

void VisualScriptPanel::refreshList() {
    updating_ = true;
    scriptList_->clear();
    const Project& project = controller_->project();
    int selectRow = -1;
    for (size_t i = 0; i < project.visualScripts.size(); ++i) {
        const VisualScript& s = project.visualScripts[i];
        auto* item = new QListWidgetItem(QString::fromStdString(s.name) + QStringLiteral("  ·  ") + kindLabel(s.kind), scriptList_);
        item->setData(Qt::UserRole, QString::fromStdString(s.id));
        if (s.id == currentId_) selectRow = static_cast<int>(i);
    }
    if (selectRow < 0 && scriptList_->count() > 0) selectRow = 0;
    if (selectRow >= 0) {
        scriptList_->setCurrentRow(selectRow);
        currentId_ = scriptList_->item(selectRow)->data(Qt::UserRole).toString().toStdString();
    } else {
        currentId_.clear();
    }
    updating_ = false;
    refreshCurrent();
}

void VisualScriptPanel::chooseScript(const std::string& id) {
    currentId_ = id;
    refreshCurrent();
}

void VisualScriptPanel::refreshCurrent() {
    updating_ = true;
    VisualScript* s = currentScript();

    // Rebuild the object target list.
    QStringList targets;
    targets << QStringLiteral("Global");
    std::set<std::string> names;
    auto collectLayers = [&](const std::vector<Layer>& layers) {
        for (const auto& layer : layers) {
            for (const auto& span : layer.spans) {
                geometry::forEachObjectConst(span.objects, [&](const Object& object) {
                    if (!object.name.empty()) names.insert(object.name);
                    if (!object.instanceName.empty()) names.insert(object.instanceName);
                });
            }
        }
    };
    for (const auto& scene : controller_->project().scenes) collectLayers(scene.layers);
    for (const auto& symbol : controller_->project().symbols) collectLayers(symbol.layers);
    for (const auto& name : names) targets << QString::fromStdString(name);
    targetCombo_->clear();
    targetCombo_->addItems(targets);

    if (s) {
        nameEdit_->setEnabled(true);
        nameEdit_->setText(QString::fromStdString(s->name));
        targetCombo_->setEnabled(true);
        targetCombo_->setCurrentText(s->targetObjectId.empty() ? QStringLiteral("Global") : QString::fromStdString(s->targetObjectId));
        stack_->setEnabled(true);
        eventTab_->setEnabled(true);
        blocksTab_->setEnabled(true);
        nodesTab_->setEnabled(true);
        eventTab_->setChecked(s->kind == VisualScriptKind::EventSheet);
        blocksTab_->setChecked(s->kind == VisualScriptKind::Blocks);
        nodesTab_->setChecked(s->kind == VisualScriptKind::Nodes);
        stack_->setCurrentIndex(s->kind == VisualScriptKind::EventSheet ? 0 : (s->kind == VisualScriptKind::Blocks ? 1 : 2));
        switch (s->kind) {
        case VisualScriptKind::EventSheet:
            hintLabel_->setText(QStringLiteral(
                "Event Sheet (default): write behavior as event rows: IF <conditions> THEN <actions>. "
                "Switch to Blocks or Nodes to convert the script; the conversion keeps what has an equivalent and reports the rest."));
            break;
        case VisualScriptKind::Blocks:
            hintLabel_->setText(QStringLiteral(
                "Blocks: nested event and action blocks. Switch to Event Sheet or Nodes to convert back."));
            break;
        case VisualScriptKind::Nodes:
            hintLabel_->setText(QStringLiteral(
                "Nodes: connect event nodes to action and value nodes. Switch to Event Sheet or Blocks to convert."));
            break;
        }
        eventEditor_->setScriptId(s->id);
        blockEditor_->setScriptId(s->id);
        nodeEditor_->setScriptId(s->id);
    } else {
        nameEdit_->setEnabled(false);
        nameEdit_->clear();
        targetCombo_->setEnabled(false);
        eventTab_->setEnabled(false);
        blocksTab_->setEnabled(false);
        nodesTab_->setEnabled(false);
        stack_->setEnabled(false);
        hintLabel_->setText(QStringLiteral(
            "No visual scripts yet. Press New Script to create an Event Sheet, Block script or Node graph. "
            "Visual scripts compile to the shared Script IR."));
        eventEditor_->setScriptId(std::string());
        blockEditor_->setScriptId(std::string());
        nodeEditor_->setScriptId(std::string());
    }
    updating_ = false;
}

void VisualScriptPanel::newScript() {
    bool ok = false;
    const QString kindChoice = QInputDialog::getItem(this, QStringLiteral("New Visual Script"), QStringLiteral("Start with:"),
                                                     {QStringLiteral("Event Sheet"), QStringLiteral("Blocks"),
                                                      QStringLiteral("Node Graph")},
                                                     0, false, &ok);
    if (!ok) return;
    VisualScriptKind kind = VisualScriptKind::EventSheet;
    if (kindChoice == QStringLiteral("Blocks")) kind = VisualScriptKind::Blocks;
    else if (kindChoice == QStringLiteral("Node Graph")) kind = VisualScriptKind::Nodes;

    Project& project = controller_->project();
    std::vector<std::string> existing;
    for (const auto& s : project.visualScripts) existing.push_back(s.name);
    VisualScript script;
    script.id = ids::generate("vscr");
    script.name = uniqueName(existing, "Script");
    script.kind = kind;
    if (kind == VisualScriptKind::EventSheet) {
        EventGroup group;
        group.name = "Events";
        EventRow row;
        EventCondition condition;
        condition.type = "always";
        row.conditions.push_back(condition);
        EventAction action;
        action.type = "log";
        action.value = "\"" + script.name + " started\"";
        row.actions.push_back(action);
        group.rows.push_back(row);
        script.eventSheet.groups.push_back(group);
    } else if (kind == VisualScriptKind::Blocks) {
        VisualBlock event = makeBlockTemplate("event_when_started");
        VisualBlock log = makeBlockTemplate("debug_log");
        log.inputs["value"] = "\"" + script.name + " started\"";
        event.body.push_back(log);
        script.blocks.push_back(event);
    } else {
        VisualNode start;
        start.id = ids::generate("node");
        start.type = "event_start";
        start.x = 40.0;
        start.y = 50.0;
        VisualNode log;
        log.id = ids::generate("node");
        log.type = "log";
        log.x = 330.0;
        log.y = 50.0;
        log.settings["value"] = "\"" + script.name + " started\"";
        VisualLink link;
        link.id = ids::generate("link");
        link.fromNode = start.id;
        link.fromPin = "exec";
        link.toNode = log.id;
        link.toPin = "exec";
        script.nodes.push_back(start);
        script.nodes.push_back(log);
        script.links.push_back(link);
    }

    std::string newId = script.id;
    controller_->beginEdit("New Visual Script");
    project.visualScripts.push_back(std::move(script));
    controller_->endEdit();
    controller_->notifyStructure();
    currentId_ = newId;
    refreshList();
    emit logMessage(QStringLiteral("Created visual script: %1").arg(QString::fromStdString(currentScript() ? currentScript()->name : std::string())));
}

void VisualScriptPanel::deleteScript() {
    VisualScript* s = currentScript();
    if (!s) return;
    const QString name = QString::fromStdString(s->name);
    if (QMessageBox::question(this, QStringLiteral("Delete Visual Script"),
                              QStringLiteral("Delete visual script '%1'?").arg(name)) != QMessageBox::Yes) {
        return;
    }
    const std::string id = currentId_;
    auto& scripts = controller_->project().visualScripts;
    controller_->beginEdit("Delete Visual Script");
    scripts.erase(std::remove_if(scripts.begin(), scripts.end(), [&](const VisualScript& v) { return v.id == id; }),
                  scripts.end());
    controller_->endEdit();
    currentId_.clear();
    controller_->notifyStructure();
    refreshList();
    emit logMessage(QStringLiteral("Deleted visual script: %1").arg(name));
}

void VisualScriptPanel::renameScript() {
    if (updating_) return;
    VisualScript* s = currentScript();
    if (!s) return;
    const std::string name = nameEdit_->text().trimmed().toStdString();
    if (name.empty() || name == s->name) {
        nameEdit_->setText(QString::fromStdString(s->name));
        return;
    }
    controller_->beginEdit("Rename Visual Script", "vs.rename");
    s->name = name;
    controller_->endEdit();
    refreshList();
}

void VisualScriptPanel::targetEdited() {
    if (updating_) return;
    VisualScript* s = currentScript();
    if (!s) return;
    QString text = targetCombo_->currentText().trimmed();
    if (text == QStringLiteral("Global")) text.clear();
    const std::string target = text.toStdString();
    if (target == s->targetObjectId) return;
    controller_->beginEdit("Change Script Target", "vs.target");
    s->targetObjectId = target;
    controller_->endEdit();
    emit logMessage(target.empty() ? QStringLiteral("Script target set to Global")
                                   : QStringLiteral("Script target set to %1").arg(QString::fromStdString(target)));
}

void VisualScriptPanel::switchKind(VisualScriptKind kind) {
    if (updating_) return;
    VisualScript* s = currentScript();
    if (!s) {
        refreshCurrent();
        return;
    }
    if (s->kind == kind) {
        refreshCurrent();
        return;
    }
    scripting::ConversionResult result = scripting::convertVisualScript(*s, kind);
    if (!result.ok) {
        const QString message = notesText(result.notes);
        output_->setPlainText(QStringLiteral("Conversion to %1 is not possible:\n").arg(kindLabel(kind)) + message);
        emit logMessage(QStringLiteral("Conversion to %1 is not possible.").arg(kindLabel(kind)));
        refreshCurrent();
        if (!result.notes.empty()) {
            QMessageBox::information(this, QStringLiteral("Conversion Not Possible"),
                                     QStringLiteral("The script cannot be converted to %1 without losing behavior:\n\n%2")
                                         .arg(kindLabel(kind), message));
        }
        return;
    }
    controller_->beginEdit("Convert Visual Script");
    VisualScript converted = result.script;
    converted.id = s->id;
    converted.name = s->name;
    converted.targetObjectId = s->targetObjectId;
    converted.sceneId = s->sceneId;
    converted.variables = s->variables;
    converted.kind = kind;
    *s = std::move(converted);
    controller_->endEdit();

    QString text = QStringLiteral("Converted to %1.").arg(kindLabel(kind));
    if (!result.notes.empty()) text += QStringLiteral("\nNotes:\n") + notesText(result.notes);
    output_->setPlainText(text);
    emit logMessage(QStringLiteral("Converted visual script to %1.").arg(kindLabel(kind)));
    refreshList();
}

void VisualScriptPanel::compileCurrent() {
    VisualScript* s = currentScript();
    if (!s) {
        output_->setPlainText(QStringLiteral("No visual script selected."));
        return;
    }
    const std::string selfName = s->targetObjectId;
    scripting::CompileResult result = scripting::compileVisualScript(*s, selfName);
    if (result.ok) {
        int statements = 0;
        for (const auto& handler : result.program.handlers) statements += countStatements(handler.body);
        for (const auto& function : result.program.functions) statements += countStatements(function.body);
        QStringList lines;
        lines << QStringLiteral("Compile OK — %1 handler(s), %2 function(s), %3 variable(s), %4 statement(s).")
                     .arg(result.program.handlers.size())
                     .arg(result.program.functions.size())
                     .arg(result.program.variables.size())
                     .arg(statements);
        for (const auto& handler : result.program.handlers) {
            lines << QStringLiteral("  • %1  %2").arg(QString::fromStdString(scripting::toString(handler.trigger)),
                                                       QString::fromStdString(handler.subject));
        }
        output_->setPlainText(lines.join('\n'));
        emit logMessage(QStringLiteral("Visual script '%1': compile OK (%2 handler(s)).")
                            .arg(QString::fromStdString(s->name))
                            .arg(result.program.handlers.size()));
    } else {
        QStringList lines;
        lines << QStringLiteral("Compile failed with %1 error(s):").arg(result.errors.size());
        for (const auto& error : result.errors) lines << QStringLiteral("  • ") + QString::fromStdString(error);
        output_->setPlainText(lines.join('\n'));
        emit logMessage(QStringLiteral("Visual script '%1': compile failed (%2 error(s)).")
                            .arg(QString::fromStdString(s->name))
                            .arg(result.errors.size()));
    }
}

} // namespace fbr::studio
