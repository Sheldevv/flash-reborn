#include "Panels.h"

#include "flashreborn/core/Uuid.h"
#include "flashreborn/document/Geometry.h"
#include "flashreborn/document/TimelineOps.h"

#include <QHBoxLayout>
#include <QInputDialog>
#include <QLabel>
#include <QListWidget>
#include <QMessageBox>
#include <QPushButton>
#include <QSignalBlocker>
#include <QTimer>
#include <QVBoxLayout>

#include <algorithm>

namespace fbr::studio {

namespace {

void refreshObjectIds(std::vector<Object>& objects) {
    for (auto& object : objects) {
        object.id = ids::generate("obj");
        if (object.type == ObjectType::Group) refreshObjectIds(object.children);
    }
}

std::vector<Layer> duplicateLayers(const std::vector<Layer>& source) {
    std::vector<Layer> layers = source;
    for (auto& layer : layers) {
        layer.id = ids::generate("layer");
        for (auto& span : layer.spans) refreshObjectIds(span.objects);
    }
    return layers;
}

} // namespace

ScenesPanel::ScenesPanel(DocumentController* controller, QWidget* parent)
    : QWidget(parent), controller_(controller) {
    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(6, 6, 6, 6);
    root->setSpacing(5);

    editingLabel_ = new QLabel(this);
    editingLabel_->setWordWrap(true);
    root->addWidget(editingLabel_);

    backButton_ = new QPushButton(QStringLiteral("Back to Scene"), this);
    root->addWidget(backButton_);

    list_ = new QListWidget(this);
    list_->setAlternatingRowColors(true);
    list_->setMinimumHeight(56);
    root->addWidget(list_, 1);

    auto* row1 = new QHBoxLayout();
    auto* addButton = new QPushButton(QStringLiteral("Add"), this);
    auto* duplicateButton = new QPushButton(QStringLiteral("Duplicate"), this);
    auto* renameButton = new QPushButton(QStringLiteral("Rename"), this);
    row1->addWidget(addButton);
    row1->addWidget(duplicateButton);
    row1->addWidget(renameButton);
    root->addLayout(row1);

    auto* row2 = new QHBoxLayout();
    upButton_ = new QPushButton(QStringLiteral("Up"), this);
    downButton_ = new QPushButton(QStringLiteral("Down"), this);
    auto* entryButton = new QPushButton(QStringLiteral("Set Entry"), this);
    deleteButton_ = new QPushButton(QStringLiteral("Delete"), this);
    row2->addWidget(upButton_);
    row2->addWidget(downButton_);
    row2->addWidget(entryButton);
    row2->addWidget(deleteButton_);
    root->addLayout(row2);

    rebuildTimer_ = new QTimer(this);
    rebuildTimer_->setSingleShot(true);
    rebuildTimer_->setInterval(0);
    connect(rebuildTimer_, &QTimer::timeout, this, &ScenesPanel::rebuild);

    connect(addButton, &QPushButton::clicked, this, &ScenesPanel::addScene);
    connect(duplicateButton, &QPushButton::clicked, this, &ScenesPanel::duplicateScene);
    connect(renameButton, &QPushButton::clicked, this, &ScenesPanel::renameScene);
    connect(deleteButton_, &QPushButton::clicked, this, &ScenesPanel::deleteScene);
    connect(upButton_, &QPushButton::clicked, this, [this]() { moveScene(-1); });
    connect(downButton_, &QPushButton::clicked, this, [this]() { moveScene(1); });
    connect(entryButton, &QPushButton::clicked, this, &ScenesPanel::setEntryScene);
    connect(backButton_, &QPushButton::clicked, this, [this]() { controller_->exitSymbolEdit(); });
    connect(list_, &QListWidget::itemDoubleClicked, this, [this](QListWidgetItem* item) {
        if (!item) return;
        controller_->setEditScene(item->data(Qt::UserRole).toString().toStdString());
    });

    connect(controller_, &DocumentController::structureChanged, this, &ScenesPanel::scheduleRebuild);
    connect(controller_, &DocumentController::targetChanged, this, &ScenesPanel::scheduleRebuild);
    rebuild();
}

void ScenesPanel::scheduleRebuild() { rebuildTimer_->start(); }

std::string ScenesPanel::selectedSceneId() const {
    if (QListWidgetItem* item = list_->currentItem()) return item->data(Qt::UserRole).toString().toStdString();
    if (!controller_->target().isSymbol) return controller_->target().sceneId;
    return std::string();
}

void ScenesPanel::rebuild() {
    const Project& project = controller_->project();
    const bool symbolTarget = controller_->target().isSymbol;
    if (symbolTarget) {
        const Symbol* symbol = findSymbol(project, controller_->target().symbolId);
        editingLabel_->setText(QStringLiteral("Editing symbol: <b>%1</b>")
                                   .arg(symbol ? QString::fromStdString(symbol->name) : QStringLiteral("(missing)")));
    } else {
        const Scene* scene = findScene(project, controller_->target().sceneId);
        editingLabel_->setText(QStringLiteral("Editing scene: <b>%1</b>")
                                   .arg(scene ? QString::fromStdString(scene->name) : QStringLiteral("(none)")));
    }
    backButton_->setVisible(symbolTarget);

    const QSignalBlocker blocker(list_);
    list_->clear();
    const std::string selected = symbolTarget ? std::string() : controller_->target().sceneId;
    for (size_t i = 0; i < project.scenes.size(); ++i) {
        const Scene& scene = project.scenes[i];
        bool entry = project.runtime.entrySceneId == scene.id;
        QString text = QString::fromStdString(scene.name);
        if (entry) text += QStringLiteral("   ★ entry");
        text += QStringLiteral("   [%1f]").arg(timeline::totalFrames(scene.layers));
        auto* item = new QListWidgetItem(text, list_);
        item->setData(Qt::UserRole, QString::fromStdString(scene.id));
        item->setToolTip(QStringLiteral("%1\n%2 × %3 px\n%4 layer(s), %5 frame(s)")
                             .arg(QString::fromStdString(scene.name))
                             .arg(scene.width)
                             .arg(scene.height)
                             .arg(scene.layers.size())
                             .arg(timeline::totalFrames(scene.layers)));
        if (scene.id == selected) list_->setCurrentRow(static_cast<int>(i));
    }
    if (list_->currentItem() == nullptr && list_->count() > 0 && !symbolTarget) list_->setCurrentRow(0);
    update();
}

void ScenesPanel::addScene() {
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
    emit logMessage(QStringLiteral("Added scene: %1").arg(QString::fromStdString(scene.name)));
}

void ScenesPanel::duplicateScene() {
    Project& project = controller_->project();
    const std::string id = selectedSceneId();
    int index = sceneIndex(project, id);
    if (index < 0) return;
    std::vector<std::string> names;
    for (const auto& scene : project.scenes) names.push_back(scene.name);
    Scene copy = project.scenes[static_cast<size_t>(index)];
    copy.id = ids::generate("scene");
    copy.name = uniqueName(names, copy.name + " Copy");
    copy.layers = duplicateLayers(copy.layers);
    std::string newId = copy.id;

    controller_->beginEdit("Duplicate Scene");
    project.scenes.insert(project.scenes.begin() + index + 1, copy);
    controller_->endEdit();
    controller_->notifyStructure();
    controller_->setEditScene(newId);
    emit logMessage(QStringLiteral("Duplicated scene: %1").arg(QString::fromStdString(copy.name)));
}

void ScenesPanel::renameScene() {
    const std::string id = selectedSceneId();
    Scene* scene = findScene(controller_->project(), id);
    if (!scene) return;
    bool ok = false;
    const QString current = QString::fromStdString(scene->name);
    const QString text = QInputDialog::getText(this, QStringLiteral("Rename Scene"), QStringLiteral("Scene name:"),
                                               QLineEdit::Normal, current, &ok);
    if (!ok) return;
    const std::string name = text.trimmed().toStdString();
    if (name.empty() || name == scene->name) return;
    controller_->beginEdit("Rename Scene");
    scene->name = name;
    controller_->endEdit();
    controller_->notifyStructure();
}

void ScenesPanel::deleteScene() {
    Project& project = controller_->project();
    if (project.scenes.size() <= 1) {
        emit logMessage(QStringLiteral("A project needs at least one scene."));
        return;
    }
    const std::string id = selectedSceneId();
    int index = sceneIndex(project, id);
    if (index < 0) return;
    QString name = QString::fromStdString(project.scenes[static_cast<size_t>(index)].name);
    if (QMessageBox::question(this, QStringLiteral("Delete Scene"),
                              QStringLiteral("Delete scene '%1' and all its content?").arg(name)) != QMessageBox::Yes) {
        return;
    }
    controller_->beginEdit("Delete Scene");
    project.scenes.erase(project.scenes.begin() + index);
    if (project.runtime.entrySceneId == id && !project.scenes.empty()) {
        project.runtime.entrySceneId = project.scenes.front().id;
    }
    controller_->endEdit();
    controller_->notifyStructure();
    if (!controller_->target().isSymbol && controller_->target().sceneId == id && !project.scenes.empty()) {
        controller_->setEditScene(project.scenes.front().id);
    }
    emit logMessage(QStringLiteral("Deleted scene: %1").arg(name));
}

void ScenesPanel::moveScene(int delta) {
    Project& project = controller_->project();
    const std::string id = selectedSceneId();
    int index = sceneIndex(project, id);
    int target = index + delta;
    if (index < 0 || target < 0 || target >= static_cast<int>(project.scenes.size())) return;
    controller_->beginEdit("Reorder Scenes");
    std::swap(project.scenes[static_cast<size_t>(index)], project.scenes[static_cast<size_t>(target)]);
    controller_->endEdit();
    controller_->notifyStructure();
    rebuild();
    for (int i = 0; i < list_->count(); ++i) {
        if (list_->item(i)->data(Qt::UserRole).toString().toStdString() == id) {
            list_->setCurrentRow(i);
            break;
        }
    }
}

void ScenesPanel::setEntryScene() {
    const std::string id = selectedSceneId();
    if (sceneIndex(controller_->project(), id) < 0) return;
    if (controller_->project().runtime.entrySceneId == id) return;
    controller_->beginEdit("Set Entry Scene");
    controller_->project().runtime.entrySceneId = id;
    controller_->endEdit();
    controller_->notifyStructure();
    emit logMessage(QStringLiteral("Entry scene updated."));
}

} // namespace fbr::studio
