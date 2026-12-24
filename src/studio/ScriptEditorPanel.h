#pragma once

#include <QWidget>

#include <string>

#include "DocumentController.h"

class QComboBox;
class QLineEdit;
class QListWidget;
class QPlainTextEdit;
class QTimer;

namespace fbr::studio {

// Script dock: manages project Haxe and Luau script files with syntax highlighting.
class ScriptEditorPanel : public QWidget {
    Q_OBJECT
public:
    explicit ScriptEditorPanel(DocumentController* controller, QWidget* parent = nullptr);
    void refreshAll();

signals:
    void logMessage(const QString& message);

private:
    DocumentController* controller_;
    QListWidget* list_ = nullptr;
    QLineEdit* nameEdit_ = nullptr;
    QComboBox* languageCombo_ = nullptr;
    QComboBox* targetCombo_ = nullptr;
    QComboBox* sceneCombo_ = nullptr;
    QPlainTextEdit* editor_ = nullptr;
    QTimer* refreshTimer_ = nullptr;
    std::string currentId_;
    bool updating_ = false;

    ScriptFile* currentScript();
    void refreshList();
    void refreshCurrent();
    void chooseScript(const std::string& id);
    void newScript();
    void deleteScript();
    void renameScript();
    void languageEdited();
    void targetEdited();
    void sceneEdited();
    void onTextChanged();
};

} // namespace fbr::studio
