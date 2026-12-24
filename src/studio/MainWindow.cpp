#include "MainWindow.h"

#include "PluginDialog.h"
#include "flashreborn/plugins/PluginManager.h"

#include "Panels.h"
#include "ScriptEditorPanel.h"
#include "StageView.h"
#include "TimelineWidget.h"
#include "VisualScriptPanel.h"

#include "flashreborn/core/Uuid.h"
#include "flashreborn/document/Geometry.h"
#include "flashreborn/document/ObjectFactory.h"
#include "flashreborn/document/TimelineOps.h"
#include "flashreborn/export/Exporter.h"
#include "flashreborn/scripting/VisualScriptCompile.h"

#include <QAction>
#include <QCoreApplication>
#include <QActionGroup>
#include <QApplication>
#include <QCheckBox>
#include <QCloseEvent>
#include <QComboBox>
#include <QDialog>
#include <QDialogButtonBox>
#include <QDir>
#include <QDockWidget>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QInputDialog>
#include <QKeySequence>
#include <QLabel>
#include <QLineEdit>
#include <QMenu>
#include <QMenuBar>
#include <QMessageBox>
#include <QPushButton>
#include <QScrollArea>
#include <QSettings>
#include <QStatusBar>
#include <QTimer>
#include <QToolBar>
#include <QVBoxLayout>

#include <cmath>
#include <fstream>
#include <sstream>
#include <functional>

namespace fbr::studio {

namespace {

QAction* makeAction(QObject* parent, const QString& text, const std::function<void()>& fn,
                    const QKeySequence& shortcut = QKeySequence()) {
    auto* action = new QAction(text, parent);
    if (!shortcut.isEmpty()) action->setShortcut(shortcut);
    QObject::connect(action, &QAction::triggered, parent, [fn]() { fn(); });
    return action;
}

FillStyle solidFill(const char* hex) {
    FillStyle fill;
    fill.type = FillType::Solid;
    fill.color = Color::fromHex(hex);
    return fill;
}

StrokeStyle makeStroke(const char* hex, double width) {
    StrokeStyle stroke;
    stroke.enabled = true;
    stroke.color = Color::fromHex(hex);
    stroke.width = width;
    stroke.cap = StrokeCap::Round;
    stroke.join = StrokeJoin::Round;
    return stroke;
}

} // namespace

MainWindow::MainWindow(QWidget* parent) : QMainWindow(parent) {
    setObjectName(QStringLiteral("MainWindow"));
    setWindowTitle(QStringLiteral("Flash: Reborn Studio"));
    resize(1440, 900);
    setDockNestingEnabled(true);

    controller_ = new DocumentController(this);
    stage_ = new StageView(controller_, this);
    setCentralWidget(stage_);
    timeline_ = new TimelineWidget(controller_, this);
    toolsPanel_ = new ToolsPanel(stage_, this);
    properties_ = new PropertiesPanel(controller_, this);
    library_ = new LibraryPanel(controller_, this);
    scenes_ = new ScenesPanel(controller_, this);
    console_ = new ConsolePanel(this);
    scripts_ = new ScriptEditorPanel(controller_, this);
    visual_ = new VisualScriptPanel(controller_, this);

    createDocks();
    createActionsAndMenus();
    createToolBar();
    connectController();

    pluginManager_ = new plugins::PluginManager();
    pluginManager_->setLogger([this](const std::string& message) { log(QString::fromStdString(message)); });
    pluginManager_->addDefaultSearchPaths(QCoreApplication::applicationDirPath().toStdString());
    pluginManager_->scan();
    pluginManager_->loadEnabled();

    cursorLabel_ = new QLabel(QStringLiteral("x: 0.0  y: 0.0"), this);
    cursorLabel_->setMinimumWidth(130);
    statusLabel_ = new QLabel(QStringLiteral("Ready"), this);
    statusBar()->addPermanentWidget(cursorLabel_);
    statusBar()->addWidget(statusLabel_, 1);

    playClock_.start();
    playTimer_ = new QTimer(this);
    playTimer_->setInterval(15);
    connect(playTimer_, &QTimer::timeout, this, [this]() {
        double dt = playClock_.restart() / 1000.0;
        if (controller_->playing()) controller_->advancePlayback(dt);
    });
    playTimer_->start();

    autosaveTimer_ = new QTimer(this);
    autosaveTimer_->setInterval(60000);
    connect(autosaveTimer_, &QTimer::timeout, this, &MainWindow::autosaveNow);
    autosaveTimer_->start();

    setThemeMode(theme::Mode::Dark);
    applyDefaultLayout();
    updateWindowTitle();
    updateActions();
    log(QStringLiteral("Flash: Reborn Studio ready. Create a project or open an existing .fbr file."));
}

MainWindow::~MainWindow() {
    delete pluginManager_;
    pluginManager_ = nullptr;
}

QList<QDockWidget*> MainWindow::allDocks() const {
    return {toolsDock_, scenesDock_, propertiesDock_, libraryDock_,
            timelineDock_, consoleDock_, visualDock_, scriptsDock_};
}

void MainWindow::createDocks() {
    auto makeDock = [this](const QString& title, const QString& name, QWidget* widget) {
        auto* dock = new QDockWidget(title, this);
        dock->setObjectName(name);
        dock->setWidget(widget);
        dock->setFeatures(QDockWidget::DockWidgetClosable | QDockWidget::DockWidgetMovable |
                          QDockWidget::DockWidgetFloatable);
        return dock;
    };
    auto* toolsScroll = new QScrollArea(this);
    toolsScroll->setWidgetResizable(true);
    toolsScroll->setFrameShape(QFrame::NoFrame);
    toolsScroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    toolsScroll->setWidget(toolsPanel_);
    toolsDock_ = makeDock(QStringLiteral("Tools"), QStringLiteral("toolsDock"), toolsScroll);
    scenesDock_ = makeDock(QStringLiteral("Scenes"), QStringLiteral("scenesDock"), scenes_);
    propertiesDock_ = makeDock(QStringLiteral("Properties"), QStringLiteral("propertiesDock"), properties_);
    libraryDock_ = makeDock(QStringLiteral("Library"), QStringLiteral("libraryDock"), library_);
    timelineDock_ = makeDock(QStringLiteral("Timeline"), QStringLiteral("timelineDock"), timeline_);
    consoleDock_ = makeDock(QStringLiteral("Console"), QStringLiteral("consoleDock"), console_);
    visualDock_ = makeDock(QStringLiteral("Visual Scripting"), QStringLiteral("visualDock"), visual_);
    scriptsDock_ = makeDock(QStringLiteral("Scripts"), QStringLiteral("scriptsDock"), scripts_);
    for (QDockWidget* dock : allDocks()) {
        dock->setMinimumWidth(170);
    }
    stage_->setMinimumSize(360, 240);
}

void MainWindow::applyDefaultLayout() {
    setCorner(Qt::BottomLeftCorner, Qt::LeftDockWidgetArea);
    setCorner(Qt::BottomRightCorner, Qt::RightDockWidgetArea);

    for (QDockWidget* dock : allDocks()) {
        dock->setFloating(false);
        removeDockWidget(dock);
    }

    // Stage is the central widget; Timeline and the other bottom panels sit under it.
    addDockWidget(Qt::BottomDockWidgetArea, timelineDock_);
    tabifyDockWidget(timelineDock_, consoleDock_);
    tabifyDockWidget(timelineDock_, visualDock_);
    tabifyDockWidget(timelineDock_, scriptsDock_);

    addDockWidget(Qt::LeftDockWidgetArea, toolsDock_);
    splitDockWidget(toolsDock_, scenesDock_, Qt::Vertical);

    addDockWidget(Qt::RightDockWidgetArea, propertiesDock_);
    splitDockWidget(propertiesDock_, libraryDock_, Qt::Vertical);

    for (QDockWidget* dock : allDocks()) dock->show();
    timelineDock_->raise();

    resizeDocks({toolsDock_}, {228}, Qt::Horizontal);
    resizeDocks({propertiesDock_}, {300}, Qt::Horizontal);
    resizeDocks({timelineDock_}, {250}, Qt::Vertical);
    resizeDocks({toolsDock_, scenesDock_}, {498, 232}, Qt::Vertical);
}

void MainWindow::raiseDock(const QString& objectName) {
    for (QDockWidget* dock : allDocks()) {
        if (dock->objectName() == objectName) {
            dock->show();
            dock->raise();
            return;
        }
    }
}

void MainWindow::applyWorkspace(const QString& name) {
    if (name == QStringLiteral("Default")) {
        applyDefaultLayout();
        return;
    }
    QSettings settings;
    settings.beginGroup(QStringLiteral("workspaces/") + name);
    const QByteArray state = settings.value(QStringLiteral("state")).toByteArray();
    const QByteArray geometry = settings.value(QStringLiteral("geometry")).toByteArray();
    settings.endGroup();
    if (!state.isEmpty()) {
        if (!geometry.isEmpty()) restoreGeometry(geometry);
        for (QDockWidget* dock : allDocks()) dock->show();
        if (restoreState(state, 1)) return;
    }
    // Built-in layouts for names that were not saved yet.
    applyDefaultLayout();
    if (name == QStringLiteral("Animation")) {
        timelineDock_->raise();
        resizeDocks({timelineDock_}, {320}, Qt::Vertical);
        resizeDocks({propertiesDock_}, {280}, Qt::Horizontal);
    } else if (name == QStringLiteral("Scripting")) {
        visualDock_->raise();
        resizeDocks({timelineDock_}, {320}, Qt::Vertical);
        resizeDocks({propertiesDock_}, {320}, Qt::Horizontal);
    }
}

void MainWindow::saveWorkspace(const QString& name) {
    QSettings settings;
    settings.beginGroup(QStringLiteral("workspaces/") + name);
    settings.setValue(QStringLiteral("state"), saveState(1));
    settings.setValue(QStringLiteral("geometry"), saveGeometry());
    settings.endGroup();
    settings.sync();
}

void MainWindow::rebuildWorkspacesMenu() {
    if (!workspacesMenu_) return;
    workspacesMenu_->clear();
    workspacesMenu_->addAction(QStringLiteral("Default Layout"), this, [this]() { applyWorkspace(QStringLiteral("Default")); });
    workspacesMenu_->addAction(QStringLiteral("Animation Layout"), this, [this]() { applyWorkspace(QStringLiteral("Animation")); });
    workspacesMenu_->addAction(QStringLiteral("Scripting Layout"), this, [this]() { applyWorkspace(QStringLiteral("Scripting")); });
    QSettings settings;
    settings.beginGroup(QStringLiteral("workspaces"));
    const QStringList saved = settings.childGroups();
    settings.endGroup();
    QStringList custom;
    for (const QString& name : saved) {
        if (name != QStringLiteral("Animation") && name != QStringLiteral("Scripting")) custom << name;
    }
    if (!custom.isEmpty()) {
        workspacesMenu_->addSeparator();
        for (const QString& name : custom) {
            workspacesMenu_->addAction(name, this, [this, name]() { applyWorkspace(name); });
        }
    }
    workspacesMenu_->addSeparator();
    workspacesMenu_->addAction(QStringLiteral("Save Current Workspace..."), this, [this]() {
        bool ok = false;
        const QString name = QInputDialog::getText(this, QStringLiteral("Save Workspace"), QStringLiteral("Workspace name:"),
                                                   QLineEdit::Normal, QStringLiteral("My Workspace"), &ok).trimmed();
        if (ok && !name.isEmpty()) {
            saveWorkspace(name);
            log(QStringLiteral("Saved workspace: %1").arg(name));
        }
    });
    workspacesMenu_->addAction(QStringLiteral("Reset Saved Workspaces"), this, [this]() { resetWorkspaces(); });
}

void MainWindow::resetWorkspaces() {
    QSettings settings;
    settings.remove(QStringLiteral("workspaces"));
    settings.sync();
    applyDefaultLayout();
    log(QStringLiteral("Saved workspaces were reset. The default layout was restored."));
}

// ---- Actions and menus -------------------------------------------------------------

void MainWindow::createActionsAndMenus() {
    undoAct_ = new QAction(QStringLiteral("Undo"), this);
    undoAct_->setShortcut(QKeySequence::Undo);
    connect(undoAct_, &QAction::triggered, this, [this]() { controller_->undo(); });
    redoAct_ = new QAction(QStringLiteral("Redo"), this);
    redoAct_->setShortcut(QKeySequence::Redo);
    connect(redoAct_, &QAction::triggered, this, [this]() { controller_->redo(); });

    deleteAct_ = makeAction(this, QStringLiteral("Delete\tDel"), [this]() { stage_->deleteSelection(); });
    playAct_ = new QAction(QStringLiteral("Play / Stop"), this);
    playAct_->setShortcut(QKeySequence(QStringLiteral("Ctrl+Return")));
    playAct_->setCheckable(true);
    connect(playAct_, &QAction::triggered, this, [this](bool checked) { controller_->setPlaying(checked); });
    loopAct_ = new QAction(QStringLiteral("Loop Playback"), this);
    loopAct_->setCheckable(true);
    loopAct_->setChecked(true);
    connect(loopAct_, &QAction::triggered, this, [this](bool checked) { controller_->setLoop(checked); });
    onionAct_ = new QAction(QStringLiteral("Onion Skin"), this);
    onionAct_->setCheckable(true);
    connect(onionAct_, &QAction::triggered, this, [this](bool checked) { controller_->setOnionSkin(checked); });
    gridAct_ = new QAction(QStringLiteral("Show Grid"), this);
    gridAct_->setCheckable(true);
    connect(gridAct_, &QAction::triggered, this, [this](bool checked) { stage_->setGridVisible(checked); });
    snapAct_ = new QAction(QStringLiteral("Snap to Grid"), this);
    snapAct_->setCheckable(true);
    connect(snapAct_, &QAction::triggered, this, [this](bool checked) { stage_->setSnapToGrid(checked); });
    guidesAct_ = new QAction(QStringLiteral("Show Guides"), this);
    guidesAct_->setCheckable(true);
    guidesAct_->setChecked(true);
    connect(guidesAct_, &QAction::triggered, this, [this](bool checked) { stage_->setShowGuides(checked); });
    rulersAct_ = new QAction(QStringLiteral("Show Rulers"), this);
    rulersAct_->setCheckable(true);
    rulersAct_->setChecked(true);
    connect(rulersAct_, &QAction::triggered, this, [this](bool checked) { stage_->setShowRulers(checked); });

    auto* zoomInAct = makeAction(this, QStringLiteral("Zoom In"), [this]() { stage_->zoomBy(1.25); }, QKeySequence(QStringLiteral("Ctrl+=")));
    auto* zoomOutAct = makeAction(this, QStringLiteral("Zoom Out"), [this]() { stage_->zoomBy(0.8); }, QKeySequence(QStringLiteral("Ctrl+-")));
    auto* fitAct = makeAction(this, QStringLiteral("Fit Stage"), [this]() { stage_->fitStage(); }, QKeySequence(QStringLiteral("Ctrl+0")));

    // ---- File ----
    QMenu* fileMenu = menuBar()->addMenu(QStringLiteral("&File"));
    fileMenu->addAction(makeAction(this, QStringLiteral("New Project"), [this]() { newProject(); }, QKeySequence::New));
    fileMenu->addAction(makeAction(this, QStringLiteral("Open Project..."), [this]() { openProject(); }, QKeySequence::Open));
    fileMenu->addAction(makeAction(this, QStringLiteral("Open Demo Project"), [this]() { loadDemoProject(); }));
    fileMenu->addSeparator();
    fileMenu->addAction(makeAction(this, QStringLiteral("Save Project"), [this]() { saveProject(); }, QKeySequence::Save));
    fileMenu->addAction(makeAction(this, QStringLiteral("Save Project As..."), [this]() { saveProjectAs(); }, QKeySequence(QStringLiteral("Ctrl+Shift+S"))));
    fileMenu->addSeparator();
    fileMenu->addAction(makeAction(this, QStringLiteral("Import Assets..."), [this]() { importAssets(); }));
    fileMenu->addSeparator();
    fileMenu->addAction(makeAction(this, QStringLiteral("Export Project..."), [this]() { runExport(); }, QKeySequence(QStringLiteral("Ctrl+E"))));
    fileMenu->addAction(makeAction(this, QStringLiteral("Save Package (.fbrpkg)..."), [this]() { exportPackage(); }));
    fileMenu->addSeparator();
    fileMenu->addAction(makeAction(this, QStringLiteral("Exit"), [this]() { close(); }, QKeySequence::Quit));

    // ---- Edit ----
    QMenu* editMenu = menuBar()->addMenu(QStringLiteral("&Edit"));
    editMenu->addAction(undoAct_);
    editMenu->addAction(redoAct_);
    editMenu->addSeparator();
    editMenu->addAction(makeAction(this, QStringLiteral("Cut\tCtrl+X"), [this]() { stage_->cutSelection(); }));
    editMenu->addAction(makeAction(this, QStringLiteral("Copy\tCtrl+C"), [this]() { stage_->copySelection(); }));
    editMenu->addAction(makeAction(this, QStringLiteral("Paste\tCtrl+V"), [this]() { stage_->pasteClipboard(); }));
    editMenu->addAction(deleteAct_);
    editMenu->addSeparator();
    editMenu->addAction(makeAction(this, QStringLiteral("Select All\tCtrl+A"), [this]() { stage_->selectAll(); }));
    editMenu->addAction(makeAction(this, QStringLiteral("Deselect"), [this]() { controller_->clearSelection(); }));

    // ---- View ----
    QMenu* viewMenu = menuBar()->addMenu(QStringLiteral("&View"));
    viewMenu->addAction(zoomInAct);
    viewMenu->addAction(zoomOutAct);
    viewMenu->addAction(fitAct);
    viewMenu->addSeparator();
    viewMenu->addAction(gridAct_);
    viewMenu->addAction(snapAct_);
    viewMenu->addAction(guidesAct_);
    viewMenu->addAction(rulersAct_);
    viewMenu->addAction(onionAct_);
    viewMenu->addAction(loopAct_);
    viewMenu->addSeparator();
    QMenu* themeMenu = viewMenu->addMenu(QStringLiteral("Theme"));
    auto* themeGroup = new QActionGroup(this);
    darkThemeAct_ = new QAction(QStringLiteral("Dark (default)"), this);
    darkThemeAct_->setCheckable(true);
    lightThemeAct_ = new QAction(QStringLiteral("Light"), this);
    lightThemeAct_->setCheckable(true);
    themeGroup->addAction(darkThemeAct_);
    themeGroup->addAction(lightThemeAct_);
    connect(darkThemeAct_, &QAction::triggered, this, [this]() { setThemeMode(theme::Mode::Dark); });
    connect(lightThemeAct_, &QAction::triggered, this, [this]() { setThemeMode(theme::Mode::Light); });
    themeMenu->addAction(darkThemeAct_);
    themeMenu->addAction(lightThemeAct_);
    QMenu* panelsMenu = viewMenu->addMenu(QStringLiteral("Panels"));
    for (QDockWidget* dock : allDocks()) panelsMenu->addAction(dock->toggleViewAction());
    viewMenu->addSeparator();
    workspacesMenu_ = viewMenu->addMenu(QStringLiteral("Workspaces"));
    connect(workspacesMenu_, &QMenu::aboutToShow, this, &MainWindow::rebuildWorkspacesMenu);

    // ---- Insert ----
    QMenu* insertMenu = menuBar()->addMenu(QStringLiteral("&Insert"));
    insertMenu->addAction(makeAction(this, QStringLiteral("New Scene"), [this]() { insertScene(); }));
    insertMenu->addAction(makeAction(this, QStringLiteral("New Layer"), [this]() { insertLayer(); }));
    insertMenu->addSeparator();
    insertMenu->addAction(makeAction(this, QStringLiteral("Frame\tF5"), [this]() { timeline_->insertFrame(); }));
    insertMenu->addAction(makeAction(this, QStringLiteral("Keyframe\tF6"), [this]() { timeline_->insertKeyframe(); }));
    insertMenu->addAction(makeAction(this, QStringLiteral("Blank Keyframe\tF7"), [this]() { timeline_->insertBlankKeyframe(); }));
    insertMenu->addAction(makeAction(this, QStringLiteral("Delete Frame\tShift+F5"), [this]() { timeline_->deleteFrame(); }));
    insertMenu->addAction(makeAction(this, QStringLiteral("Clear Keyframe\tShift+F6"), [this]() { timeline_->clearKeyframe(); }));
    insertMenu->addAction(makeAction(this, QStringLiteral("Motion Tween"), [this]() { timeline_->toggleTween(); }));
    insertMenu->addAction(makeAction(this, QStringLiteral("Frame Label..."), [this]() { timeline_->setFrameLabel(); }));
    insertMenu->addSeparator();
    insertMenu->addAction(makeAction(this, QStringLiteral("Text Object"), [this]() { insertText(); }));

    // ---- Modify ----
    QMenu* modifyMenu = menuBar()->addMenu(QStringLiteral("&Modify"));
    modifyMenu->addAction(makeAction(this, QStringLiteral("Bring Forward\tCtrl+]"), [this]() { stage_->bringForward(); }));
    modifyMenu->addAction(makeAction(this, QStringLiteral("Send Backward\tCtrl+["), [this]() { stage_->sendBackward(); }));
    modifyMenu->addSeparator();
    modifyMenu->addAction(makeAction(this, QStringLiteral("Group\tCtrl+G"), [this]() { stage_->groupSelection(); }));
    modifyMenu->addAction(makeAction(this, QStringLiteral("Ungroup\tCtrl+Shift+G"), [this]() { stage_->ungroupSelection(); }));
    modifyMenu->addSeparator();
    QMenu* alignModify = modifyMenu->addMenu(QStringLiteral("Align"));
    const char* alignNames[] = {"Align Left", "Align Horizontal Centers", "Align Right", "Align Top",
                                "Align Vertical Centers", "Align Bottom"};
    for (int i = 0; i < 6; ++i) {
        alignModify->addAction(makeAction(this, QString::fromLatin1(alignNames[i]), [this, i]() { stage_->alignSelection(i); }));
    }

    // ---- Arrange ----
    QMenu* arrangeMenu = menuBar()->addMenu(QStringLiteral("&Arrange"));
    arrangeMenu->addAction(makeAction(this, QStringLiteral("Bring Forward"), [this]() { stage_->bringForward(); }));
    arrangeMenu->addAction(makeAction(this, QStringLiteral("Send Backward"), [this]() { stage_->sendBackward(); }));
    arrangeMenu->addSeparator();
    QMenu* alignArrange = arrangeMenu->addMenu(QStringLiteral("Align"));
    for (int i = 0; i < 6; ++i) {
        alignArrange->addAction(makeAction(this, QString::fromLatin1(alignNames[i]), [this, i]() { stage_->alignSelection(i); }));
    }

    // ---- Control ----
    QMenu* controlMenu = menuBar()->addMenu(QStringLiteral("&Control"));
    controlMenu->addAction(playAct_);
    controlMenu->addAction(loopAct_);
    controlMenu->addAction(onionAct_);
    controlMenu->addSeparator();
    controlMenu->addAction(makeAction(this, QStringLiteral("Previous Frame\t,"), [this]() { controller_->setFrame(controller_->frame() - 1); }));
    controlMenu->addAction(makeAction(this, QStringLiteral("Next Frame\t."), [this]() { controller_->setFrame(controller_->frame() + 1); }));
    controlMenu->addAction(makeAction(this, QStringLiteral("First Frame\tHome"), [this]() { controller_->setFrame(0); }));
    controlMenu->addAction(makeAction(this, QStringLiteral("Last Frame\tEnd"), [this]() { controller_->setFrame(controller_->totalFrames() - 1); }));

    // ---- Debug ----
    QMenu* debugMenu = menuBar()->addMenu(QStringLiteral("&Debug"));
    debugMenu->addAction(makeAction(this, QStringLiteral("Validate Project"), [this]() { validateProject(); }));
    debugMenu->addAction(makeAction(this, QStringLiteral("Compile All Visual Scripts"), [this]() { compileAllVisualScripts(); }));
    debugMenu->addSeparator();
    debugMenu->addAction(consoleDock_->toggleViewAction());

    // ---- Window ----
    QMenu* windowMenu = menuBar()->addMenu(QStringLiteral("&Window"));
    windowMenu->addAction(makeAction(this, QStringLiteral("Default Layout"), [this]() { applyWorkspace(QStringLiteral("Default")); }));
    windowMenu->addAction(makeAction(this, QStringLiteral("Animation Layout"), [this]() { applyWorkspace(QStringLiteral("Animation")); }));
    windowMenu->addAction(makeAction(this, QStringLiteral("Scripting Layout"), [this]() { applyWorkspace(QStringLiteral("Scripting")); }));
    windowMenu->addSeparator();
    windowMenu->addAction(makeAction(this, QStringLiteral("Save Current Workspace..."), [this]() {
        bool ok = false;
        const QString name = QInputDialog::getText(this, QStringLiteral("Save Workspace"), QStringLiteral("Workspace name:"),
                                                   QLineEdit::Normal, QStringLiteral("My Workspace"), &ok).trimmed();
        if (ok && !name.isEmpty()) {
            saveWorkspace(name);
            log(QStringLiteral("Saved workspace: %1").arg(name));
        }
    }));
    windowMenu->addAction(makeAction(this, QStringLiteral("Reset Saved Workspaces"), [this]() { resetWorkspaces(); }));
    windowMenu->addSeparator();
    for (QDockWidget* dock : allDocks()) windowMenu->addAction(dock->toggleViewAction());

    // ---- Help ----
    QMenu* helpMenu = menuBar()->addMenu(QStringLiteral("&Help"));
    helpMenu->addAction(makeAction(this, QStringLiteral("Keyboard Shortcuts"), [this]() { showShortcuts(); }));
    helpMenu->addAction(makeAction(this, QStringLiteral("Plugins..."), [this]() {
        PluginDialog dialog(pluginManager_, this);
        dialog.exec();
    }));
    helpMenu->addAction(makeAction(this, QStringLiteral("About Flash: Reborn"), [this]() { showAbout(); }));
}

void MainWindow::createToolBar() {
    auto* bar = addToolBar(QStringLiteral("Main"));
    bar->setObjectName(QStringLiteral("mainToolBar"));
    bar->setMovable(false);
    bar->setToolButtonStyle(Qt::ToolButtonTextOnly);

    bar->addAction(makeAction(this, QStringLiteral("New"), [this]() { newProject(); }));
    bar->addAction(makeAction(this, QStringLiteral("Open"), [this]() { openProject(); }));
    bar->addAction(makeAction(this, QStringLiteral("Save"), [this]() { saveProject(); }));
    bar->addSeparator();
    bar->addAction(undoAct_);
    bar->addAction(redoAct_);
    bar->addSeparator();
    bar->addAction(playAct_);
    bar->addAction(loopAct_);
    bar->addAction(onionAct_);
    bar->addSeparator();
    bar->addAction(gridAct_);
    bar->addAction(snapAct_);
    bar->addSeparator();
    bar->addAction(makeAction(this, QStringLiteral("Zoom In"), [this]() { stage_->zoomBy(1.25); }));
    bar->addAction(makeAction(this, QStringLiteral("Zoom Out"), [this]() { stage_->zoomBy(0.8); }));
    bar->addAction(makeAction(this, QStringLiteral("Fit"), [this]() { stage_->fitStage(); }));
    bar->addSeparator();
    bar->addAction(makeAction(this, QStringLiteral("Export..."), [this]() { runExport(); }));
    bar->addAction(makeAction(this, QStringLiteral("Package"), [this]() { exportPackage(); }));
}

void MainWindow::connectController() {
    connect(controller_, &DocumentController::logMessage, this, &MainWindow::log);
    connect(controller_, &DocumentController::changed, this, [this]() { updateActions(); });
    connect(controller_, &DocumentController::modifiedChanged, this, [this]() {
        updateWindowTitle();
        updateActions();
    });
    connect(controller_, &DocumentController::targetChanged, this, [this]() {
        updateWindowTitle();
        updateActions();
    });
    connect(controller_, &DocumentController::selectionChanged, this, [this]() { updateActions(); });
    connect(controller_, &DocumentController::playbackChanged, this, [this](bool) { updateActions(); });
    connect(controller_, &DocumentController::structureChanged, this, [this]() { updateWindowTitle(); });

    connect(timeline_, &TimelineWidget::statusMessage, this, &MainWindow::setStatus);
    connect(stage_, &StageView::statusMessage, this, &MainWindow::setStatus);
    connect(stage_, &StageView::cursorMoved, this, [this](double x, double y) {
        cursorLabel_->setText(QStringLiteral("x: %1  y: %2").arg(x, 0, 'f', 1).arg(y, 0, 'f', 1));
    });
    connect(stage_, &StageView::optionsChanged, this, [this]() {
        gridAct_->setChecked(stage_->gridVisible());
        snapAct_->setChecked(stage_->snapToGrid());
    });
    connect(library_, &LibraryPanel::logMessage, this, &MainWindow::log);
    connect(scenes_, &ScenesPanel::logMessage, this, &MainWindow::log);
    connect(scripts_, &ScriptEditorPanel::logMessage, this, &MainWindow::log);
    connect(visual_, &VisualScriptPanel::logMessage, this, &MainWindow::log);
}

// ---- State updates ---------------------------------------------------------------

void MainWindow::updateWindowTitle() {
    QString title = controller_->displayName();
    if (controller_->isModified()) title.prepend(QStringLiteral("* "));
    title += QStringLiteral(" — Flash: Reborn Studio");
    setWindowTitle(title);
}

void MainWindow::updateActions() {
    if (undoAct_) {
        undoAct_->setText(controller_->canUndo()
                              ? QStringLiteral("Undo ") + QString::fromStdString(controller_->undoLabel())
                              : QStringLiteral("Undo"));
        undoAct_->setEnabled(controller_->canUndo());
        redoAct_->setText(controller_->canRedo()
                              ? QStringLiteral("Redo ") + QString::fromStdString(controller_->redoLabel())
                              : QStringLiteral("Redo"));
        redoAct_->setEnabled(controller_->canRedo());
        deleteAct_->setEnabled(!controller_->selection().empty());
        playAct_->setChecked(controller_->playing());
        loopAct_->setChecked(controller_->loop());
        onionAct_->setChecked(controller_->onionSkin());
        gridAct_->setChecked(stage_->gridVisible());
        snapAct_->setChecked(stage_->snapToGrid());
        guidesAct_->setChecked(stage_->showGuides());
        rulersAct_->setChecked(stage_->showRulers());
    }
}

void MainWindow::setStatus(const QString& text) {
    statusLabel_->setText(text);
    statusBar()->showMessage(text, 4000);
}

void MainWindow::log(const QString& message) {
    if (console_) console_->appendLine(message);
}

void MainWindow::setThemeMode(theme::Mode mode) {
    themeMode_ = mode;
    theme::apply(*qApp, mode);
    if (darkThemeAct_) darkThemeAct_->setChecked(mode == theme::Mode::Dark);
    if (lightThemeAct_) lightThemeAct_->setChecked(mode == theme::Mode::Light);
    if (stage_) stage_->update();
    if (timeline_) timeline_->update();
    if (properties_) properties_->update();
}

// ---- File operations -------------------------------------------------------------

bool MainWindow::maybeSave() {
    if (!controller_->isModified()) return true;
    const auto reply = QMessageBox::question(this, QStringLiteral("Unsaved Changes"),
                                             QStringLiteral("The project has unsaved changes. Save before continuing?"),
                                             QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel,
                                             QMessageBox::Save);
    if (reply == QMessageBox::Save) return saveProject();
    return reply == QMessageBox::Discard;
}

void MainWindow::newProject() {
    if (!maybeSave()) return;
    controller_->newProject(QStringLiteral("Untitled"));
    log(QStringLiteral("Created a new project."));
    setStatus(QStringLiteral("New project"));
}

void MainWindow::openProject() {
    if (!maybeSave()) return;
    const QString startDir = controller_->filePath().isEmpty() ? lastDirectory_ : QFileInfo(controller_->filePath()).absolutePath();
    const QString path = QFileDialog::getOpenFileName(this, QStringLiteral("Open Project"), startDir,
                                                      QStringLiteral("Flash Reborn Project (*.fbr);;All files (*)"));
    if (path.isEmpty()) return;
    openProjectPath(path);
}

void MainWindow::openProjectPath(const QString& path) {
    controller_->setPlaying(false);
    const std::filesystem::path fbrPath(path.toStdString());
    std::error_code ec;
    if (std::filesystem::exists(fbrPath, ec)) {
        auto autosave = projectio::findRecoverableAutosave(fbrPath);
        if (autosave) {
            const auto reply = QMessageBox::question(
                this, QStringLiteral("Recover Autosave"),
                QStringLiteral("A newer autosave was found for this project:\n%1\n\nRecover the autosaved version?")
                    .arg(QString::fromStdString(autosave->generic_string())),
                QMessageBox::Yes | QMessageBox::No, QMessageBox::Yes);
            if (reply == QMessageBox::Yes) {
                projectio::LoadResult result = projectio::loadProject(*autosave);
                if (result.ok) {
                    controller_->setProject(std::move(result.project), fbrPath);
                    log(QStringLiteral("Recovered autosave: %1").arg(QString::fromStdString(autosave->generic_string())));
                    setStatus(QStringLiteral("Recovered from autosave"));
                    return;
                }
                QMessageBox::warning(this, QStringLiteral("Recovery Failed"),
                                     QString::fromStdString("Could not load the autosave: " + result.error));
            }
        }
    }
    QString error;
    std::vector<Issue> issues;
    if (!controller_->openProject(path, &error, &issues)) {
        QMessageBox::warning(this, QStringLiteral("Open Failed"),
                             QStringLiteral("Could not open the project:\n%1").arg(error));
        log(QStringLiteral("Open failed: %1").arg(error));
        return;
    }
    lastDirectory_ = QFileInfo(path).absolutePath();
    log(QStringLiteral("Opened project: %1").arg(path));
    setStatus(QStringLiteral("Project opened"));
}

bool MainWindow::saveProject() {
    if (controller_->filePath().isEmpty()) return saveProjectAs();
    QString error;
    if (!controller_->save(&error)) {
        QMessageBox::warning(this, QStringLiteral("Save Failed"), QStringLiteral("Could not save the project:\n%1").arg(error));
        log(QStringLiteral("Save failed: %1").arg(error));
        return false;
    }
    log(QStringLiteral("Saved project: %1").arg(controller_->filePath()));
    setStatus(QStringLiteral("Project saved"));
    return true;
}

bool MainWindow::saveProjectAs() {
    QString suggested = controller_->filePath();
    if (suggested.isEmpty()) {
        suggested = (lastDirectory_.isEmpty() ? QDir::homePath() : lastDirectory_) + QStringLiteral("/") +
                    QString::fromStdString(controller_->project().meta.name) + QStringLiteral(".fbr");
    }
    QString path = QFileDialog::getSaveFileName(this, QStringLiteral("Save Project As"), suggested,
                                                QStringLiteral("Flash Reborn Project (*.fbr)"));
    if (path.isEmpty()) return false;
    if (!path.endsWith(QStringLiteral(".fbr"), Qt::CaseInsensitive)) path += QStringLiteral(".fbr");
    QString error;
    if (!controller_->saveAs(path, &error)) {
        QMessageBox::warning(this, QStringLiteral("Save Failed"), QStringLiteral("Could not save the project:\n%1").arg(error));
        log(QStringLiteral("Save failed: %1").arg(error));
        return false;
    }
    lastDirectory_ = QFileInfo(path).absolutePath();
    log(QStringLiteral("Saved project: %1").arg(path));
    setStatus(QStringLiteral("Project saved"));
    return true;
}

void MainWindow::importAssets() {
    const QStringList files = QFileDialog::getOpenFileNames(
        this, QStringLiteral("Import Assets"),
        controller_->filePath().isEmpty() ? lastDirectory_ : QFileInfo(controller_->filePath()).absolutePath(),
        QStringLiteral("Assets (*.png *.jpg *.jpeg *.bmp *.gif *.webp *.svg *.wav *.mp3 *.ogg *.ttf *.otf);;All files (*)"));
    if (files.isEmpty()) return;
    controller_->beginEdit("Import Assets");
    int imported = 0;
    for (const QString& file : files) {
        std::string error;
        std::string id = controller_->importAsset(file, &error);
        if (id.empty()) log(QStringLiteral("Import failed for %1: %2").arg(QFileInfo(file).fileName(), QString::fromStdString(error)));
        else ++imported;
    }
    controller_->endEdit();
    controller_->notifyStructure();
    if (imported > 0) {
        log(QStringLiteral("Imported %1 asset(s).").arg(imported));
        libraryDock_->raise();
    }
}

void MainWindow::exportPackage() {
    if (!maybeSave()) return;
    if (controller_->filePath().isEmpty() && !saveProjectAs()) return;
    if (controller_->isModified() && !saveProject()) return;
    exporting::ExportRequest request;
    request.targetId = "fbrpkg";
    const std::filesystem::path fbrPath(controller_->filePath().toStdString());
    request.outputDir = fbrPath.parent_path();
    request.fbrPath = fbrPath;
    request.assetSourceDir = controller_->assetRoot();
    exporting::ExportResult result = exporting::exportProject(controller_->project(), request);
    for (const auto& line : result.log) log(QString::fromStdString(line));
    log((result.ok ? QStringLiteral("Package created: ") : QStringLiteral("Package failed: ")) + QString::fromStdString(result.message));
    QMessageBox::information(this, result.ok ? QStringLiteral("Package Created") : QStringLiteral("Package Failed"),
                             QString::fromStdString(result.message));
}

void MainWindow::runExport() {
    if (!maybeSave()) return;
    if (controller_->filePath().isEmpty() && !saveProjectAs()) return;
    if (controller_->isModified() && !saveProject()) return;

    const Project& project = controller_->project();
    QDialog dialog(this);
    dialog.setWindowTitle(QStringLiteral("Export Project"));
    auto* layout = new QVBoxLayout(&dialog);
    auto* form = new QFormLayout();
    auto* targetCombo = new QComboBox(&dialog);
    for (const auto& target : project.exportConfig.targets) {
        targetCombo->addItem(QStringLiteral("%1  (%2 %3)").arg(QString::fromStdString(target.name), QString::fromStdString(target.platform),
                                                              QString::fromStdString(target.architecture)),
                             QString::fromStdString(target.id));
    }
    if (targetCombo->count() == 0) targetCombo->addItem(QStringLiteral("Default (linux x86_64)"), QStringLiteral("linux-x86_64"));
    int defaultIndex = targetCombo->findData(QString::fromStdString(project.exportConfig.defaultTargetId));
    if (defaultIndex >= 0) targetCombo->setCurrentIndex(defaultIndex);
    QSettings settings;
    const QString defaultOut = settings.value(QStringLiteral("lastExportDir"),
                                              QDir::homePath() + QStringLiteral("/flashreborn-exports")).toString();
    auto* outEdit = new QLineEdit(defaultOut, &dialog);
    auto* browse = new QPushButton(QStringLiteral("Browse..."), &dialog);
    auto* outRow = new QHBoxLayout();
    outRow->addWidget(outEdit, 1);
    outRow->addWidget(browse);
    auto* buildCheck = new QCheckBox(QStringLiteral("Run Lime build after generating (web/html5 works with the bundled toolchain)"), &dialog);
    buildCheck->setChecked(true);
    form->addRow(QStringLiteral("Target:"), targetCombo);
    form->addRow(QStringLiteral("Output folder:"), outRow);
    form->addRow(QString(), buildCheck);
    layout->addLayout(form);
    auto* note = new QLabel(QStringLiteral(
        "The Haxe/Lime exporter copies the bundled runtime, embeds project.fbr and assets, writes Haxe scripts and the "
        "generated script registry, and then builds the selected platform with Lime."), &dialog);
    note->setWordWrap(true);
    layout->addWidget(note);
    auto* buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel, &dialog);
    layout->addWidget(buttons);
    connect(buttons, &QDialogButtonBox::accepted, &dialog, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dialog, &QDialog::reject);
    connect(browse, &QPushButton::clicked, &dialog, [&dialog, outEdit]() {
        const QString dir = QFileDialog::getExistingDirectory(&dialog, QStringLiteral("Export Folder"), outEdit->text());
        if (!dir.isEmpty()) outEdit->setText(dir);
    });
    if (dialog.exec() != QDialog::Accepted) return;

    exporting::ExportRequest request;
    request.targetId = targetCombo->currentData().toString().toStdString();
    request.outputDir = outEdit->text().trimmed().toStdString();
    request.fbrPath = controller_->filePath().toStdString();
    request.assetSourceDir = controller_->assetRoot();
    request.runBuild = buildCheck->isChecked();
    if (request.outputDir.empty()) {
        QMessageBox::warning(this, QStringLiteral("Export"), QStringLiteral("Choose an output folder."));
        return;
    }
    settings.setValue(QStringLiteral("lastExportDir"), outEdit->text().trimmed());

    QApplication::setOverrideCursor(Qt::WaitCursor);
    exporting::ExportResult result = exporting::exportProject(controller_->project(), request);
    QApplication::restoreOverrideCursor();
    for (const auto& line : result.log) log(QString::fromStdString(line));
    log((result.ok ? QStringLiteral("Export finished: ") : QStringLiteral("Export failed: ")) + QString::fromStdString(result.message));
    QString boxText = QString::fromStdString(result.message);
    if (result.ok && !result.outputPath.empty()) {
        boxText += QStringLiteral("\n\nOutput: ") + QString::fromStdString(result.outputPath.generic_string());
    } else {
        boxText += QStringLiteral("\n\n") + QString::fromStdString(result.log.empty() ? std::string() : [&]() {
            std::string joined;
            for (const auto& line : result.log) joined += line + "\n";
            return joined;
        }());
    }
    if (boxText.size() > 2600) boxText = boxText.left(2600) + QStringLiteral("\n...");
    QMessageBox::information(this, result.ok ? QStringLiteral("Export Finished") : QStringLiteral("Export Failed"), boxText);
    setStatus(result.ok ? QStringLiteral("Export finished") : QStringLiteral("Export failed"));
}

void MainWindow::autosaveNow() {
    if (!controller_->isModified() || controller_->filePath().isEmpty()) return;
    const std::filesystem::path fbrPath(controller_->filePath().toStdString());
    const std::filesystem::path autoPath = projectio::autosavePathFor(fbrPath);
    std::filesystem::path tmp = autoPath;
    tmp += ".tmp";
    {
        std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
        if (!out) return;
        out << projectio::serializeProject(controller_->project());
        if (!out.good()) return;
    }
    std::error_code ec;
    std::filesystem::rename(tmp, autoPath, ec);
    if (!ec) setStatus(QStringLiteral("Autosaved"));
}

void MainWindow::closeEvent(QCloseEvent* event) {
    autosaveNow();
    if (!maybeSave()) {
        event->ignore();
        return;
    }
    QSettings settings;
    settings.beginGroup(QStringLiteral("workspaces"));
    settings.setValue(QStringLiteral("__lastLayout"), saveState(1));
    settings.endGroup();
    event->accept();
}

// ---- Debug -----------------------------------------------------------------------

void MainWindow::validateProject() {
    ValidationOptions options;
    if (!controller_->filePath().isEmpty()) options.assetRoot = controller_->assetRoot();
    const ValidationResult result = projectio::validate(projectio::toJson(controller_->project()), options);
    for (const auto& issue : result.issues) {
        log(QStringLiteral("%1 [%2] %3%4")
                .arg(issue.severity == Issue::Severity::Error ? QStringLiteral("ERROR") : QStringLiteral("WARNING"),
                     QString::fromStdString(issue.code), QString::fromStdString(issue.message),
                     issue.path.empty() ? QString() : QStringLiteral("  (") + QString::fromStdString(issue.path) + QStringLiteral(")")));
    }
    log(QStringLiteral("Project validation: %1").arg(QString::fromStdString(result.summary())));
    QMessageBox::information(this, QStringLiteral("Validate Project"),
                             result.issues.empty() ? QStringLiteral("No problems found. The project is valid.")
                                                   : QString::fromStdString(result.summary()) +
                                                         QStringLiteral("\n\nDetails are listed in the Console tab."));
}

void MainWindow::compileAllVisualScripts() {
    int okCount = 0;
    int failCount = 0;
    for (const auto& script : controller_->project().visualScripts) {
        const std::string selfName = script.targetObjectId;
        const scripting::CompileResult result = scripting::compileVisualScript(script, selfName);
        if (result.ok) {
            ++okCount;
            log(QStringLiteral("Visual script '%1': OK (%2 handler(s), %3 function(s))")
                    .arg(QString::fromStdString(script.name))
                    .arg(result.program.handlers.size())
                    .arg(result.program.functions.size()));
        } else {
            ++failCount;
            log(QStringLiteral("Visual script '%1': %2 error(s)").arg(QString::fromStdString(script.name)).arg(result.errors.size()));
            for (const auto& error : result.errors) log(QStringLiteral("    ") + QString::fromStdString(error));
        }
    }
    for (const auto& script : controller_->project().scripts) {
        if (script.language == ScriptLanguage::Luau) {
            log(QStringLiteral("Script '%1': Luau is supported in native (cpp) exports with hxluau only.").arg(QString::fromStdString(script.name)));
        } else {
            const std::string className = "Script_" + script.id;
            if (script.source.find("class " + className) == std::string::npos) {
                log(QStringLiteral("Script '%1': warning — class name '%2' not found; the exporter needs it to register the script.")
                        .arg(QString::fromStdString(script.name), QString::fromStdString(className)));
            } else {
                log(QStringLiteral("Script '%1': Haxe class %2 present.").arg(QString::fromStdString(script.name), QString::fromStdString(className)));
            }
        }
    }
    consoleDock_->raise();
    setStatus(QStringLiteral("Visual scripts: %1 OK, %2 failed").arg(okCount).arg(failCount));
}

// ---- Insert ----------------------------------------------------------------------

void MainWindow::insertScene() {
    Project& project = controller_->project();
    std::vector<std::string> names;
    for (const auto& scene : project.scenes) names.push_back(scene.name);
    const Scene* current = controller_->scene();
    if (!current && !project.scenes.empty()) current = &project.scenes.front();
    Scene scene;
    scene.id = ids::generate("scene");
    scene.name = uniqueName(names, "Scene");
    scene.width = current ? current->width : 550.0;
    scene.height = current ? current->height : 400.0;
    scene.background = current ? current->background : Color::fromHex("#ffffff");
    Layer layer = timeline::makeLayer("Layer 1");
    layer.spans.push_back(timeline::makeSpan(0, 1));
    scene.layers.push_back(layer);
    controller_->beginEdit("Add Scene");
    project.scenes.push_back(scene);
    controller_->endEdit();
    controller_->notifyStructure();
    controller_->setEditScene(scene.id);
    log(QStringLiteral("Added scene: %1").arg(QString::fromStdString(scene.name)));
}

void MainWindow::insertLayer() { timeline_->addLayer(); }

void MainWindow::insertText() {
    Layer* layer = controller_->activeLayer();
    if (!layer) return;
    controller_->beginEdit("Add Text");
    FrameSpan* span = controller_->editableSpan(*layer);
    if (!span) {
        controller_->endEdit();
        return;
    }
    Point center{controller_->stageWidth() * 0.5, controller_->stageHeight() * 0.5};
    if (controller_->target().isSymbol) center = Point{0.0, 0.0};
    Object text = factory::createText(center, "Text", "Text");
    const std::string objectId = text.id;
    const std::string layerId = layer->id;
    span->objects.push_back(std::move(text));
    controller_->endEdit();
    controller_->setSelection({{layerId, objectId}});
    log(QStringLiteral("Text object added. Edit its content in the Properties panel."));
}

// ---- Help ------------------------------------------------------------------------

void MainWindow::showAbout() {
    QMessageBox::about(this, QStringLiteral("About Flash: Reborn"),
                       QStringLiteral("<h3>Flash: Reborn Studio 0.1.0</h3>"
                                      "<p>A C++23 + Qt 6 Widgets animation and interactive content editor with a "
                                      "Haxe/HaxeFlixel runtime.</p>"
                                      "<p>Document model, animation engine and Script IR are independent of Qt and the runtime. "
                                      "Projects use the versioned .fbr JSON format plus a sibling .assets folder.</p>"
                                      "<p>See the docs/ folder for architecture, project format, runtime, scripting, visual scripting, "
                                      "plugins, exporting and roadmap.</p>"));
}

void MainWindow::showShortcuts() {
    QMessageBox::information(this, QStringLiteral("Keyboard Shortcuts"),
                             QString::fromUtf8(
                                 "File: Ctrl+N New, Ctrl+O Open, Ctrl+S Save, Ctrl+Shift+S Save As, Ctrl+E Export\n"
                                 "Edit: Ctrl+Z Undo, Ctrl+Shift+Z Redo, Ctrl+X/C/V Cut/Copy/Paste, Ctrl+A Select All, Del Delete, arrows nudge (Shift = 10)\n"
                                 "Timeline: F5 Insert Frame, F6 Insert Keyframe, F7 Insert Blank Keyframe, Shift+F5 Delete Frame, Shift+F6 Clear Keyframe, , Previous frame, . Next frame\n"
                                 "Stage: Ctrl+G Group, Ctrl+Shift+G Ungroup, Ctrl+] Bring Forward, Ctrl+[ Send Backward, Ctrl+0 Fit, Ctrl+= / Ctrl+- Zoom, Shift+click add to selection, Shift while rotating snaps to 15°\n"
                                 "Arrange: Ctrl+D Duplicate\n"
                                 "Playback: Ctrl+Return Play/Stop\n"
                                 "Pen tool: click adds nodes, drag sets handles, click the first node or double-click finishes, Enter finishes open, Esc cancels\n"
                                 "Guides: drag from the rulers onto the Stage; drag a guide back to a ruler to remove it"));
}

// ---- Demo project ----------------------------------------------------------------

void MainWindow::loadDemoProject() {
    Project project = makeDefaultProject("Flash Reborn Demo", 800.0, 520.0);
    project.meta.description = "Demo project shipped with Flash: Reborn Studio";
    project.frameRate = 24.0;
    Scene& scene = project.scenes.front();
    scene.name = "Main Menu";
    scene.background = Color::fromHex("#1e2430");
    scene.guides.push_back(Guide{true, 400.0});
    scene.guides.push_back(Guide{false, 190.0});

    // Background layer (bottom).
    Layer background = timeline::makeLayer("Background");
    FrameSpan bgSpan = timeline::makeSpan(0, 24);
    {
        Object panel = factory::createRect(Rect{32.0, 32.0, 736.0, 456.0}, solidFill("#27324a"), makeStroke("#3b4c6e", 2.0), 22.0, "Backdrop");
        panel.fill.type = FillType::LinearGradient;
        panel.fill.color = Color::fromHex("#2b3a58");
        panel.fill.color2 = Color::fromHex("#17202f");
        panel.fill.angle = 90.0;
        bgSpan.objects.push_back(panel);

        // A closed 10-node star path drawn as vector geometry.
        VectorPath starPath;
        SubPath starSub;
        starSub.closed = true;
        for (int i = 0; i < 10; ++i) {
            double angle = degToRad(-90.0 + i * 36.0);
            double radius = (i % 2 == 0) ? 34.0 : 15.0;
            PathNode node;
            node.x = std::cos(angle) * radius;
            node.y = std::sin(angle) * radius;
            starSub.nodes.push_back(node);
        }
        starPath.subpaths.push_back(starSub);
        Object star = factory::createShape({starPath}, solidFill("#ffd166"), makeStroke("#fff3c4", 1.5), "Star");
        star.transform.x = 708.0;
        star.transform.y = 96.0;
        bgSpan.objects.push_back(star);

        Object caption = factory::createText({400.0, 470.0}, "Vector shapes · Timeline tweens · Visual scripting", "Footer");
        caption.text.fontSize = 14.0;
        caption.text.align = TextAlign::Center;
        caption.text.boxWidth = 600.0;
        caption.text.boxHeight = 28.0;
        caption.text.color = Color::fromHex("#8ea0bd");
        bgSpan.objects.push_back(caption);
    }
    bgSpan.label = "background";
    background.spans.push_back(bgSpan);

    // Hero layer (middle) with a motion tween from frame 0 to frame 12.
    Layer hero = timeline::makeLayer("Hero");
    FrameSpan heroA = timeline::makeSpan(0, 12);
    FrameSpan heroB = timeline::makeSpan(12, 12);
    {
        Object orbA = factory::createEllipse(Rect{72.0, 200.0, 116.0, 116.0}, solidFill("#ff9a3c"), makeStroke("#ffe0b8", 2.5), "Orb");
        orbA.fill.type = FillType::LinearGradient;
        orbA.fill.color = Color::fromHex("#ffc45c");
        orbA.fill.color2 = Color::fromHex("#ff5f6d");
        orbA.fill.angle = 45.0;
        Object orbB = orbA;
        orbB.transform.x += 420.0;
        orbB.transform.y += 26.0;
        orbB.transform.rotation = 180.0;
        orbB.transform.scaleX = 1.25;
        orbB.transform.scaleY = 1.25;
        heroA.objects.push_back(orbA);
        heroB.objects.push_back(orbB);

        Object tagA = factory::createText({250.0, 348.0}, "Hero", "Hero Tag");
        tagA.text.fontSize = 22.0;
        tagA.text.bold = true;
        tagA.text.align = fbr::TextAlign::Center;
        tagA.text.boxWidth = 200.0;
        tagA.text.boxHeight = 34.0;
        tagA.text.color = Color::fromHex("#ffe6c2");
        Object tagB = tagA;
        tagB.transform.x += 420.0;
        tagB.transform.y += 26.0;
        heroA.objects.push_back(tagA);
        heroB.objects.push_back(tagB);
    }
    heroA.label = "start";
    heroA.tween.type = TweenType::Motion;
    heroA.tween.easing = EasingType::EaseInOut;
    heroB.label = "end";
    hero.spans.push_back(heroA);
    hero.spans.push_back(heroB);

    // UI layer (top).
    Layer ui = timeline::makeLayer("UI");
    FrameSpan uiSpan = timeline::makeSpan(0, 24);
    {
        Object title = factory::createText({400.0, 96.0}, "Flash: Reborn", "Title");
        title.text.fontSize = 46.0;
        title.text.bold = true;
        title.text.align = fbr::TextAlign::Center;
        title.text.boxWidth = 560.0;
        title.text.boxHeight = 72.0;
        title.text.color = Color::fromHex("#f4f7fb");
        uiSpan.objects.push_back(title);

        Object subtitle = factory::createText({400.0, 146.0}, "C++23  ·  Qt 6 Widgets  ·  HaxeFlixel runtime", "Subtitle");
        subtitle.text.fontSize = 17.0;
        subtitle.text.align = fbr::TextAlign::Center;
        subtitle.text.boxWidth = 560.0;
        subtitle.text.boxHeight = 32.0;
        subtitle.text.color = Color::fromHex("#8ab8ff");
        uiSpan.objects.push_back(subtitle);

        Object button = factory::createRect(Rect{320.0, 396.0, 160.0, 48.0}, solidFill("#3d7fd1"), makeStroke("#a9ccff", 2.0), 14.0, "Play Button");
        button.fill.type = FillType::LinearGradient;
        button.fill.color = Color::fromHex("#4f95ec");
        button.fill.color2 = Color::fromHex("#2c5fae");
        button.fill.angle = 90.0;
        uiSpan.objects.push_back(button);

        Object buttonLabel = factory::createText({400.0, 420.0}, "Play", "Play Label");
        buttonLabel.text.fontSize = 20.0;
        buttonLabel.text.bold = true;
        buttonLabel.text.align = TextAlign::Center;
        buttonLabel.text.boxWidth = 160.0;
        buttonLabel.text.boxHeight = 32.0;
        buttonLabel.text.color = Color::fromHex("#ffffff");
        uiSpan.objects.push_back(buttonLabel);
    }
    ui.spans.push_back(uiSpan);

    scene.layers.clear();
    scene.layers.push_back(ui);
    scene.layers.push_back(hero);
    scene.layers.push_back(background);

    // Sample visual script (Event Sheet).
    {
        VisualScript script;
        script.id = ids::generate("vscr");
        script.name = "PlayButton";
        script.kind = VisualScriptKind::EventSheet;
        EventGroup group;
        group.name = "Menu Events";
        {
            EventRow row;
            EventCondition clicked;
            clicked.type = "objectClicked";
            clicked.subject = "Play Button";
            row.conditions.push_back(clicked);
            EventAction logAction;
            logAction.type = "log";
            logAction.value = "\"Play clicked!\"";
            row.actions.push_back(logAction);
            EventAction setAction;
            setAction.type = "setProperty";
            setAction.target = "Play Label";
            setAction.property = "alpha";
            setAction.value = "0.5";
            row.actions.push_back(setAction);
            group.rows.push_back(row);
        }
        {
            EventRow row;
            EventCondition key;
            key.type = "keyPressed";
            key.subject = "Space";
            row.conditions.push_back(key);
            EventAction logAction;
            logAction.type = "log";
            logAction.value = "\"Space pressed!\"";
            row.actions.push_back(logAction);
            group.rows.push_back(row);
        }
        script.eventSheet.groups.push_back(group);
        project.visualScripts.push_back(script);
    }

    // Sample Haxe script.
    {
        ScriptFile file;
        file.id = ids::generate("script");
        file.name = "Spin.hx";
        file.language = ScriptLanguage::Haxe;
        file.source = "package project.scripts;\n\n"
                      "import flashreborn.Script;\n\n"
                      "// Keep the class name: the exporter writes this file as Script_" + file.id + ".hx.\n"
                      "class Script_" + file.id + " extends Script\n"
                      "{\n"
                      "\tvar time:Float = 0;\n\n"
                      "\toverride public function onStart():Void\n"
                      "\t{\n"
                      "\t\tlog(\"Spin started\");\n"
                      "\t}\n\n"
                      "\toverride public function onUpdate(dt:Float):Void\n"
                      "\t{\n"
                      "\t\ttime += dt;\n"
                      "\t\tvar star = \"Star\";\n"
                      "\t\tif (exists(star)) setProp(star, \"rotation\", time * 60);\n"
                      "\t}\n"
                      "}\n";
        project.scripts.push_back(file);
    }

    controller_->setPlaying(false);
    controller_->setProject(std::move(project), {});
    stage_->setTool(StageView::Tool::Select);
    controller_->setActiveLayer(1); // Hero layer
    controller_->setFrame(6);
    // Select the orb on the Hero layer so the Stage shows handles in screenshots.
    if (const auto* layers = controller_->layers(); layers && layers->size() > 1) {
        const Layer& heroLayer = (*layers)[1];
        const FrameSpan* span = timeline::spanAt(heroLayer, 6);
        if (span && !span->objects.empty()) {
            controller_->setSelection({{heroLayer.id, span->objects.front().id}});
        }
    }
    stage_->fitStage();
    log(QStringLiteral("Loaded the demo project: Main Menu scene with 3 layers, a motion tween, a visual script and a Haxe script."));
    setStatus(QStringLiteral("Demo project loaded"));
}

} // namespace fbr::studio
