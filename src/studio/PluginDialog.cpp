#include "PluginDialog.h"

#include <QColor>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QPushButton>
#include <QTableWidget>
#include <QTableWidgetItem>
#include <QVBoxLayout>

namespace fbr::studio {

PluginDialog::PluginDialog(plugins::PluginManager* manager, QWidget* parent)
    : QDialog(parent), manager_(manager) {
    setWindowTitle(QStringLiteral("Plugins"));
    resize(760, 440);

    auto* root = new QVBoxLayout(this);

    table_ = new QTableWidget(this);
    table_->setColumnCount(4);
    table_->setHorizontalHeaderLabels({QStringLiteral("Plugin"), QStringLiteral("Version"), QStringLiteral("Status"),
                                       QStringLiteral("Permissions")});
    table_->horizontalHeader()->setSectionResizeMode(0, QHeaderView::Stretch);
    table_->horizontalHeader()->setSectionResizeMode(2, QHeaderView::Stretch);
    table_->horizontalHeader()->setSectionResizeMode(3, QHeaderView::ResizeToContents);
    table_->verticalHeader()->setVisible(false);
    table_->setSelectionBehavior(QAbstractItemView::SelectRows);
    table_->setSelectionMode(QAbstractItemView::SingleSelection);
    table_->setEditTriggers(QAbstractItemView::NoEditTriggers);
    root->addWidget(table_, 1);

    auto* buttonRow = new QHBoxLayout();
    auto* loadButton = new QPushButton(QStringLiteral("Load"), this);
    auto* unloadButton = new QPushButton(QStringLiteral("Unload"), this);
    auto* rescanButton = new QPushButton(QStringLiteral("Rescan"), this);
    buttonRow->addWidget(loadButton);
    buttonRow->addWidget(unloadButton);
    buttonRow->addWidget(rescanButton);
    buttonRow->addStretch(1);
    auto* closeButton = new QPushButton(QStringLiteral("Close"), this);
    buttonRow->addWidget(closeButton);
    root->addLayout(buttonRow);

    auto* commandRow = new QHBoxLayout();
    commandRow->addWidget(new QLabel(QStringLiteral("Command:"), this));
    commandCombo_ = new QComboBox(this);
    commandCombo_->setMinimumWidth(260);
    commandRow->addWidget(commandCombo_, 1);
    auto* runButton = new QPushButton(QStringLiteral("Run"), this);
    commandRow->addWidget(runButton);
    root->addLayout(commandRow);

    resultLabel_ = new QLabel(QStringLiteral("Load a plugin to run its commands."), this);
    resultLabel_->setWordWrap(true);
    resultLabel_->setTextInteractionFlags(Qt::TextSelectableByMouse);
    root->addWidget(resultLabel_);

    pathsLabel_ = new QLabel(this);
    pathsLabel_->setWordWrap(true);
    pathsLabel_->setStyleSheet(QStringLiteral("color: palette(mid);"));
    root->addWidget(pathsLabel_);

    connect(table_, &QTableWidget::itemSelectionChanged, this, &PluginDialog::syncCommandCombo);
    connect(loadButton, &QPushButton::clicked, this, &PluginDialog::loadSelected);
    connect(unloadButton, &QPushButton::clicked, this, &PluginDialog::unloadSelected);
    connect(rescanButton, &QPushButton::clicked, this, &PluginDialog::rescan);
    connect(runButton, &QPushButton::clicked, this, &PluginDialog::runCommand);
    connect(closeButton, &QPushButton::clicked, this, &QDialog::accept);

    refresh();
}

void PluginDialog::refresh() {
    const QString keep = selectedPluginId();
    table_->setRowCount(0);
    const auto& records = manager_->records();
    for (const auto& record : records) {
        const int row = table_->rowCount();
        table_->insertRow(row);
        auto* nameItem = new QTableWidgetItem(QString::fromStdString(record.name));
        nameItem->setData(Qt::UserRole, QString::fromStdString(record.id));
        QString tip = QString::fromStdString(record.description);
        if (!record.author.empty()) tip += QStringLiteral("\nAuthor: ") + QString::fromStdString(record.author);
        if (!record.error.empty()) tip += QStringLiteral("\n") + QString::fromStdString(record.error);
        nameItem->setToolTip(tip);
        table_->setItem(row, 0, nameItem);
        table_->setItem(row, 1, new QTableWidgetItem(QString::fromStdString(record.version)));
        auto* statusItem = new QTableWidgetItem(QString::fromStdString(record.status));
        if (record.status.rfind("Error:", 0) == 0) statusItem->setForeground(QColor(230, 96, 96));
        table_->setItem(row, 2, statusItem);
        QStringList perms;
        for (const auto& p : record.permissions) perms << QString::fromStdString(p);
        table_->setItem(row, 3, new QTableWidgetItem(perms.join(QStringLiteral(", "))));
        if (!keep.isEmpty() && QString::fromStdString(record.id) == keep) table_->selectRow(row);
    }
    if (table_->currentRow() < 0 && table_->rowCount() > 0) table_->selectRow(0);

    if (records.empty()) {
        resultLabel_->setText(QStringLiteral("No plugins found. Put plugin folders with a plugin.json manifest in a search path."));
    }
    QStringList paths;
    for (const auto& path : manager_->searchPaths()) paths << QString::fromStdString(path.generic_string());
    pathsLabel_->setText(QStringLiteral("Search paths: ") + paths.join(QStringLiteral("   |   ")));
    syncCommandCombo();
}

QString PluginDialog::selectedPluginId() const {
    const int row = table_->currentRow();
    if (row < 0) return QString();
    QTableWidgetItem* item = table_->item(row, 0);
    return item ? item->data(Qt::UserRole).toString() : QString();
}

void PluginDialog::syncCommandCombo() {
    commandCombo_->clear();
    const std::string id = selectedPluginId().toStdString();
    const plugins::PluginRecord* record = manager_->find(id);
    if (!record) return;
    for (const auto& command : record->commands) {
        QString label = QString::fromStdString(command.label);
        if (!command.shortcut.empty()) label += QStringLiteral(" (%1)").arg(QString::fromStdString(command.shortcut));
        commandCombo_->addItem(label, QString::fromStdString(command.id));
    }
}

void PluginDialog::loadSelected() {
    const std::string id = selectedPluginId().toStdString();
    if (id.empty()) return;
    std::string error;
    const bool ok = manager_->load(id, &error);
    resultLabel_->setText(ok ? QStringLiteral("Loaded plugin '%1'.").arg(QString::fromStdString(id))
                             : QStringLiteral("Could not load plugin: %1").arg(QString::fromStdString(error)));
    refresh();
}

void PluginDialog::unloadSelected() {
    const std::string id = selectedPluginId().toStdString();
    if (id.empty()) return;
    manager_->unload(id);
    resultLabel_->setText(QStringLiteral("Unloaded plugin '%1'.").arg(QString::fromStdString(id)));
    refresh();
}

void PluginDialog::rescan() {
    const int count = manager_->scan();
    manager_->loadEnabled();
    resultLabel_->setText(QStringLiteral("Rescan complete: %1 plugin(s) discovered.").arg(count));
    refresh();
}

void PluginDialog::runCommand() {
    const std::string pluginId = selectedPluginId().toStdString();
    if (pluginId.empty() || commandCombo_->currentData().toString().isEmpty()) return;
    const std::string commandId = commandCombo_->currentData().toString().toStdString();
    const std::string result = manager_->invokeCommand(pluginId, commandId);
    resultLabel_->setText(QStringLiteral("Result: %1").arg(QString::fromStdString(result)));
    refresh();
}

} // namespace fbr::studio
