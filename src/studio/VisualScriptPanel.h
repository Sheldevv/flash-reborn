#pragma once

#include <QWidget>

#include <functional>
#include <string>
#include <vector>

#include "DocumentController.h"

class QComboBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QPlainTextEdit;
class QPushButton;
class QStackedWidget;
class QTableWidget;
class QTableWidgetItem;
class QTimer;
class QToolButton;
class QTreeWidget;
class QTreeWidgetItem;

namespace fbr::studio {

// Event/Behavior sheet editor: groups of event rows built from conditions and actions.
class EventSheetEditor : public QWidget {
    Q_OBJECT
public:
    explicit EventSheetEditor(DocumentController* controller, QWidget* parent = nullptr);
    void setScriptId(const std::string& id) { scriptId_ = id; refresh(); }
    void refresh();

private:
    DocumentController* controller_;
    std::string scriptId_;
    bool updating_ = false;
    QTreeWidget* tree_ = nullptr;
    QTableWidget* condTable_ = nullptr;
    QTableWidget* actionTable_ = nullptr;
    QLabel* selectionLabel_ = nullptr;
    QTimer* refreshTimer_ = nullptr;
    int currentGroup_ = -1;
    int currentRow_ = -1;

    VisualScript* script();
    EventRow* currentRowPtr();
    void refreshTree();
    void loadRow();
    void onTreeSelection();
    void onTreeItemChanged(QTreeWidgetItem* item, int column);
    void onCondChanged(QTableWidgetItem* item);
    void onActionChanged(QTableWidgetItem* item);
    void updateRowSummary();
    void addGroup();
    void addRow();
    void deleteSelected();
    void addCondition();
    void removeCondition();
    void addAction();
    void removeAction();
};

// Block editor: nested block tree plus an input table for the selected block.
class BlockEditor : public QWidget {
    Q_OBJECT
public:
    explicit BlockEditor(DocumentController* controller, QWidget* parent = nullptr);
    void setScriptId(const std::string& id) { scriptId_ = id; refresh(); }
    void refresh();

private:
    DocumentController* controller_;
    std::string scriptId_;
    bool updating_ = false;
    QComboBox* typeCombo_ = nullptr;
    QTreeWidget* tree_ = nullptr;
    QTableWidget* inputs_ = nullptr;
    QLabel* selectedLabel_ = nullptr;
    QTimer* refreshTimer_ = nullptr;

    VisualScript* script();
    VisualBlock* selectedBlock(QString* pathOut = nullptr);
    void refreshTree();
    void refreshInputs();
    void addBlock(bool toElse);
    void deleteBlock();
    void addInput();
    void removeInput();
    void onInputChanged(QTableWidgetItem* item);
};

class NodeGraphView;

// Node editor: node registry palette, interactive graph canvas and settings table.
class NodeEditor : public QWidget {
    Q_OBJECT
public:
    explicit NodeEditor(DocumentController* controller, QWidget* parent = nullptr);
    void setScriptId(const std::string& id);
    void refresh();

private:
    DocumentController* controller_;
    std::string scriptId_;
    bool updating_ = false;
    QComboBox* typeCombo_ = nullptr;
    NodeGraphView* graph_ = nullptr;
    QTableWidget* settings_ = nullptr;
    QLabel* nodeLabel_ = nullptr;
    QTimer* refreshTimer_ = nullptr;

    VisualScript* script();
    void addNode();
    void deleteSelected();
    void refreshSettings();
    void onSettingChanged(QTableWidgetItem* item);
    void addSetting();
    void removeSetting();
};

// Visual scripting dock. Presents the editors in the order Event/Behavior -> Blocks
// -> Nodes and converts between them through the shared Script IR converters.
class VisualScriptPanel : public QWidget {
    Q_OBJECT
public:
    explicit VisualScriptPanel(DocumentController* controller, QWidget* parent = nullptr);
    void refreshAll();

signals:
    void logMessage(const QString& message);

private:
    DocumentController* controller_;
    QListWidget* scriptList_ = nullptr;
    QLineEdit* nameEdit_ = nullptr;
    QComboBox* targetCombo_ = nullptr;
    QToolButton* eventTab_ = nullptr;
    QToolButton* blocksTab_ = nullptr;
    QToolButton* nodesTab_ = nullptr;
    QStackedWidget* stack_ = nullptr;
    QLabel* hintLabel_ = nullptr;
    QPlainTextEdit* output_ = nullptr;
    EventSheetEditor* eventEditor_ = nullptr;
    BlockEditor* blockEditor_ = nullptr;
    NodeEditor* nodeEditor_ = nullptr;
    QTimer* refreshTimer_ = nullptr;
    std::string currentId_;
    bool updating_ = false;

    VisualScript* currentScript();
    void refreshList();
    void refreshCurrent();
    void chooseScript(const std::string& id);
    void newScript();
    void deleteScript();
    void renameScript();
    void targetEdited();
    void switchKind(VisualScriptKind kind);
    void compileCurrent();
};

} // namespace fbr::studio
