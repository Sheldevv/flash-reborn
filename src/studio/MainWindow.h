#pragma once

#include <QElapsedTimer>
#include <QMainWindow>

#include <string>

#include "DocumentController.h"
#include "Theme.h"

class QAction;
class QDockWidget;
class QLabel;
class QMenu;
class QTimer;

namespace fbr::plugins {
class PluginManager;
}

namespace fbr::studio {

class StageView;
class TimelineWidget;
class ToolsPanel;
class PropertiesPanel;
class LibraryPanel;
class ScenesPanel;
class ConsolePanel;
class ScriptEditorPanel;
class VisualScriptPanel;

// Main editor window. Owns the docks, menus, toolbar, themes, workspaces, autosave
// and the project actions; all document data lives in DocumentController.
class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    explicit MainWindow(QWidget* parent = nullptr);
    ~MainWindow() override;

    DocumentController* controller() { return controller_; }
    void setThemeMode(theme::Mode mode);
    void loadDemoProject();
    void openProjectPath(const QString& path);
    void raiseDock(const QString& objectName);
    void log(const QString& message);

protected:
    void closeEvent(QCloseEvent* event) override;

private:
    DocumentController* controller_ = nullptr;
    StageView* stage_ = nullptr;
    TimelineWidget* timeline_ = nullptr;
    ToolsPanel* toolsPanel_ = nullptr;
    PropertiesPanel* properties_ = nullptr;
    LibraryPanel* library_ = nullptr;
    ScenesPanel* scenes_ = nullptr;
    ConsolePanel* console_ = nullptr;
    ScriptEditorPanel* scripts_ = nullptr;
    VisualScriptPanel* visual_ = nullptr;
    plugins::PluginManager* pluginManager_ = nullptr;

    QDockWidget* toolsDock_ = nullptr;
    QDockWidget* timelineDock_ = nullptr;
    QDockWidget* propertiesDock_ = nullptr;
    QDockWidget* libraryDock_ = nullptr;
    QDockWidget* scenesDock_ = nullptr;
    QDockWidget* consoleDock_ = nullptr;
    QDockWidget* scriptsDock_ = nullptr;
    QDockWidget* visualDock_ = nullptr;
    QMenu* workspacesMenu_ = nullptr;

    QAction* undoAct_ = nullptr;
    QAction* redoAct_ = nullptr;
    QAction* deleteAct_ = nullptr;
    QAction* playAct_ = nullptr;
    QAction* loopAct_ = nullptr;
    QAction* onionAct_ = nullptr;
    QAction* gridAct_ = nullptr;
    QAction* snapAct_ = nullptr;
    QAction* guidesAct_ = nullptr;
    QAction* rulersAct_ = nullptr;
    QAction* darkThemeAct_ = nullptr;
    QAction* lightThemeAct_ = nullptr;
    QLabel* cursorLabel_ = nullptr;
    QLabel* statusLabel_ = nullptr;
    QTimer* playTimer_ = nullptr;
    QTimer* autosaveTimer_ = nullptr;
    QElapsedTimer playClock_;
    theme::Mode themeMode_ = theme::Mode::Dark;
    QString lastDirectory_;

    void createDocks();
    void createActionsAndMenus();
    void createToolBar();
    void connectController();
    QList<QDockWidget*> allDocks() const;

    void applyDefaultLayout();
    void applyWorkspace(const QString& name);
    void saveWorkspace(const QString& name);
    void rebuildWorkspacesMenu();
    void resetWorkspaces();
    void updateWindowTitle();
    void updateActions();
    void setStatus(const QString& text);

    bool maybeSave();
    void newProject();
    void openProject();
    bool saveProject();
    bool saveProjectAs();
    void exportPackage();
    void runExport();
    void importAssets();
    void validateProject();
    void compileAllVisualScripts();
    void autosaveNow();

    void insertScene();
    void insertLayer();
    void insertText();
    void showAbout();
    void showShortcuts();
};

} // namespace fbr::studio
