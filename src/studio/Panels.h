#pragma once

#include <QWidget>

#include <functional>
#include <string>
#include <vector>

#include "DocumentController.h"

class QCheckBox;
class QDoubleSpinBox;
class QLabel;
class QLineEdit;
class QListWidget;
class QPlainTextEdit;
class QPushButton;
class QScrollArea;
class QTimer;
class QToolButton;

namespace fbr::studio {

class StageView;

// Tools dock: tool buttons plus options for the active drawing tool, grid and guides.
class ToolsPanel : public QWidget {
    Q_OBJECT
public:
    explicit ToolsPanel(StageView* stage, QWidget* parent = nullptr);

private:
    StageView* stage_;
    QList<QToolButton*> toolButtons_;
    QPushButton* fillButton_ = nullptr;
    QPushButton* strokeButton_ = nullptr;
    QCheckBox* strokeEnabledCheck_ = nullptr;
    QDoubleSpinBox* strokeWidthSpin_ = nullptr;
    QDoubleSpinBox* brushSizeSpin_ = nullptr;
    QDoubleSpinBox* cornerSpin_ = nullptr;
    QCheckBox* gridCheck_ = nullptr;
    QCheckBox* snapCheck_ = nullptr;
    QCheckBox* guidesCheck_ = nullptr;
    QCheckBox* rulersCheck_ = nullptr;
    QDoubleSpinBox* gridSizeSpin_ = nullptr;

    void syncFromStage();
    void updateColorButtons();
};

// Properties dock: context sensitive for the selected object, the scene, the symbol
// being edited, or the document itself.
class PropertiesPanel : public QWidget {
    Q_OBJECT
public:
    explicit PropertiesPanel(DocumentController* controller, QWidget* parent = nullptr);

private:
    DocumentController* controller_;
    QScrollArea* scroll_ = nullptr;
    QTimer* rebuildTimer_ = nullptr;
    QLabel* headerLabel_ = nullptr;
    bool rebuilding_ = false;

    void scheduleRebuild();
    void rebuild();
    QWidget* buildObjectForm(Object* object, size_t selectionCount);
    QWidget* buildSceneForm(Scene* scene);
    QWidget* buildSymbolForm(Symbol* symbol);
    QWidget* buildProjectForm();
};

// Library dock: symbols and assets (thumbnails, search, import, replace, drag to
// Stage, missing asset warnings).
class LibraryPanel : public QWidget {
    Q_OBJECT
public:
    explicit LibraryPanel(DocumentController* controller, QWidget* parent = nullptr);

signals:
    void logMessage(const QString& message);

private:
    DocumentController* controller_;
    QLineEdit* search_ = nullptr;
    QListWidget* list_ = nullptr;
    QLabel* preview_ = nullptr;
    QLabel* info_ = nullptr;
    QPushButton* replaceButton_ = nullptr;
    QPushButton* deleteButton_ = nullptr;
    QTimer* rebuildTimer_ = nullptr;

    void scheduleRebuild();
    void rebuild();
    void updatePreview();
    void importAssets();
    void replaceSelected();
    void deleteSelected();
    void newSymbol();
    void editSelected();
    std::string selectedKind() const;
    std::string selectedId() const;
};

// Scenes dock: CRUD, reorder, entry scene, switching the edited scene, returning from
// symbol editing.
class ScenesPanel : public QWidget {
    Q_OBJECT
public:
    explicit ScenesPanel(DocumentController* controller, QWidget* parent = nullptr);

signals:
    void logMessage(const QString& message);

private:
    DocumentController* controller_;
    QListWidget* list_ = nullptr;
    QLabel* editingLabel_ = nullptr;
    QPushButton* backButton_ = nullptr;
    QPushButton* deleteButton_ = nullptr;
    QPushButton* upButton_ = nullptr;
    QPushButton* downButton_ = nullptr;
    QTimer* rebuildTimer_ = nullptr;

    void scheduleRebuild();
    void rebuild();
    std::string selectedSceneId() const;
    void addScene();
    void duplicateScene();
    void deleteScene();
    void renameScene();
    void moveScene(int delta);
    void setEntryScene();
};

// Console dock: log output from the editor, scripts and validation.
class ConsolePanel : public QWidget {
    Q_OBJECT
public:
    explicit ConsolePanel(QWidget* parent = nullptr);

public slots:
    void appendLine(const QString& line);
    void clear();

private:
    QPlainTextEdit* text_ = nullptr;
};

} // namespace fbr::studio
