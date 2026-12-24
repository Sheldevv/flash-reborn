#include "DocumentController.h"

#include "flashreborn/animation/TimelineEval.h"
#include "flashreborn/document/Geometry.h"
#include "flashreborn/document/TimelineOps.h"
#include "flashreborn/core/FileUtil.h"
#include "flashreborn/core/Uuid.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QImageReader>
#include <QTemporaryDir>

#include <algorithm>
#include <cctype>
#include <memory>

namespace fbr::studio {

namespace {

Object* findObjectInList(std::vector<Object>& list, const std::string& id) {
    for (auto& object : list) {
        if (object.id == id) return &object;
        if (object.type == ObjectType::Group) {
            if (Object* nested = findObjectInList(object.children, id)) return nested;
        }
    }
    return nullptr;
}

bool objectExistsInList(const std::vector<Object>& list, const std::string& id) {
    for (const auto& object : list) {
        if (object.id == id) return true;
        if (object.type == ObjectType::Group) {
            if (objectExistsInList(object.children, id)) return true;
        }
    }
    return false;
}

std::string extensionOf(const std::string& path) {
    auto dot = path.find_last_of('.');
    if (dot == std::string::npos) return std::string();
    std::string ext = path.substr(dot + 1);
    std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return ext;
}

} // namespace

DocumentController::DocumentController(QObject* parent) : QObject(parent) {
    project_ = makeDefaultProject("Untitled");
    resetHistory();
    history_->stack().markSaved();
    validateState();
}

DocumentController::~DocumentController() = default;

void DocumentController::resetHistory() {
    auto* old = history_.release();
    delete old;
    history_ = std::make_unique<TransactionHistory>(
        [this]() { return capture(); }, [this](const std::string& state) { restore(state); }, nullptr);
}

std::string DocumentController::capture() const { return projectio::serializeProject(project_); }

void DocumentController::restore(const std::string& state) {
    Project restored;
    if (projectio::deserializeProject(state, restored, nullptr, nullptr)) {
        project_ = std::move(restored);
    }
    validateState();
}

void DocumentController::afterHistoryChange() {
    imageCache_.clear();
    missingCache_.clear();
    validateState();
    emit changed();
    emit structureChanged();
    emit modifiedChanged();
}

void DocumentController::setProject(Project project, const std::filesystem::path& path) {
    project_ = std::move(project);
    path_ = path;
    if (!path_.empty()) {
        assetRoot_ = projectio::assetRootFor(path_);
    } else {
        auto temp = std::filesystem::temp_directory_path() / "flashreborn-untitled.assets";
        std::error_code ec;
        std::filesystem::create_directories(temp, ec);
        assetRoot_ = temp;
    }
    selection_.clear();
    activeLayer_ = 0;
    frame_ = 0;
    onionSkin_ = false;
    playback_.stop();
    imageCache_.clear();
    missingCache_.clear();

    target_ = EditTarget{};
    if (!project_.scenes.empty()) {
        std::string entry = project_.runtime.entrySceneId;
        if (entry.empty() || !findScene(project_, entry)) entry = project_.scenes.front().id;
        target_.sceneId = entry;
    }
    resetHistory();
    history_->stack().markSaved();
    validateState();
    emit targetChanged();
    emit selectionChanged();
    emit frameChanged(frame_);
    emit playbackChanged(false);
    emit changed();
    emit structureChanged();
    emit modifiedChanged();
}

void DocumentController::newProject(const QString& name) {
    setProject(makeDefaultProject(name.toStdString()), {});
}

bool DocumentController::openProject(const QString& path, QString* error, std::vector<Issue>* issues) {
    projectio::LoadResult result = projectio::loadProject(std::filesystem::path(path.toStdString()));
    if (!result.ok) {
        if (error) *error = QString::fromStdString(result.error);
        return false;
    }
    if (issues) *issues = result.issues;
    setProject(std::move(result.project), std::filesystem::path(path.toStdString()));
    for (const auto& issue : result.issues) {
        emit logMessage(QString::fromStdString((issue.severity == Issue::Severity::Error ? "Error: " : "Warning: ") +
                                               issue.message));
    }
    if (result.loadedFromBackup) emit logMessage(QStringLiteral("Loaded project from backup."));
    return true;
}

bool DocumentController::save(QString* error) {
    if (path_.empty()) {
        if (error) *error = QStringLiteral("No file name set. Use Save As.");
        return false;
    }
    std::error_code ec;
    std::filesystem::create_directories(assetRoot_, ec);
    std::string err;
    if (!projectio::saveProject(project_, path_, &err)) {
        if (error) *error = QString::fromStdString(err);
        return false;
    }
    history_->stack().markSaved();
    emit modifiedChanged();
    return true;
}

bool DocumentController::saveAs(const QString& path, QString* error) {
    std::filesystem::path newPath(path.toStdString());
    if (newPath.extension().empty()) newPath += ".fbr";
    std::filesystem::path newAssetRoot = projectio::assetRootFor(newPath);
    std::error_code ec;
    if (newAssetRoot != assetRoot_) {
        std::filesystem::create_directories(newAssetRoot, ec);
        if (std::filesystem::exists(assetRoot_, ec)) {
            for (const auto& entry : std::filesystem::recursive_directory_iterator(assetRoot_, ec)) {
                if (!entry.is_regular_file()) continue;
                auto rel = std::filesystem::relative(entry.path(), assetRoot_, ec);
                auto targetFile = newAssetRoot / rel;
                std::filesystem::create_directories(targetFile.parent_path(), ec);
                std::filesystem::copy_file(entry.path(), targetFile,
                                           std::filesystem::copy_options::overwrite_existing, ec);
            }
        }
    }
    std::filesystem::path oldPath = path_;
    std::filesystem::path oldAssetRoot = assetRoot_;
    path_ = newPath;
    assetRoot_ = newAssetRoot;
    std::string err;
    if (!projectio::saveProject(project_, path_, &err)) {
        path_ = oldPath;
        assetRoot_ = oldAssetRoot;
        if (error) *error = QString::fromStdString(err);
        return false;
    }
    history_->stack().markSaved();
    imageCache_.clear();
    missingCache_.clear();
    emit modifiedChanged();
    emit structureChanged();
    emit changed();
    return true;
}

QString DocumentController::displayName() const {
    if (!path_.empty()) return QString::fromStdString(path_.filename().string());
    return QString::fromStdString(project_.meta.name) + QStringLiteral(".fbr");
}

// ---- History -----------------------------------------------------------------

void DocumentController::beginEdit(const std::string& label, const std::string& mergeKey) {
    history_->begin(label, mergeKey);
}

bool DocumentController::endEdit() {
    bool committed = history_->commit();
    if (committed) {
        validateState();
        emit changed();
        emit modifiedChanged();
    }
    return committed;
}

void DocumentController::undo() {
    if (history_->stack().undo()) {
        afterHistoryChange();
    }
}

void DocumentController::redo() {
    if (history_->stack().redo()) {
        afterHistoryChange();
    }
}

// ---- Edit target -------------------------------------------------------------

void DocumentController::setEditScene(const std::string& sceneId) {
    if (target_.isSymbol || target_.sceneId != sceneId) {
        target_.isSymbol = false;
        target_.sceneId = sceneId;
        target_.symbolId.clear();
        selection_.clear();
        activeLayer_ = 0;
        frame_ = 0;
        syncPlayback();
        emit targetChanged();
        emit selectionChanged();
        emit frameChanged(frame_);
        emit changed();
    }
}

void DocumentController::setEditSymbol(const std::string& symbolId) {
    if (!target_.isSymbol || target_.symbolId != symbolId) {
        target_.isSymbol = true;
        target_.symbolId = symbolId;
        target_.sceneId.clear();
        selection_.clear();
        activeLayer_ = 0;
        frame_ = 0;
        syncPlayback();
        emit targetChanged();
        emit selectionChanged();
        emit frameChanged(frame_);
        emit changed();
    }
}

void DocumentController::exitSymbolEdit() {
    std::string sceneId = project_.runtime.entrySceneId;
    if (!findScene(project_, sceneId) && !project_.scenes.empty()) sceneId = project_.scenes.front().id;
    setEditScene(sceneId);
}

std::vector<Layer>* DocumentController::layers() {
    if (target_.isSymbol) {
        if (Symbol* sym = symbol()) return &sym->layers;
        return nullptr;
    }
    if (Scene* s = scene()) return &s->layers;
    return nullptr;
}

const std::vector<Layer>* DocumentController::layers() const {
    if (target_.isSymbol) {
        const Symbol* sym = findSymbol(project_, target_.symbolId);
        return sym ? &sym->layers : nullptr;
    }
    const Scene* s = findScene(project_, target_.sceneId);
    return s ? &s->layers : nullptr;
}

Scene* DocumentController::scene() {
    if (target_.isSymbol) return nullptr;
    return findScene(project_, target_.sceneId);
}

Symbol* DocumentController::symbol() {
    if (!target_.isSymbol) return nullptr;
    return findSymbol(project_, target_.symbolId);
}

double DocumentController::stageWidth() const {
    if (target_.isSymbol) {
        const Symbol* sym = findSymbol(project_, target_.symbolId);
        return sym ? std::max(1.0, sym->width) : 100.0;
    }
    const Scene* s = findScene(project_, target_.sceneId);
    return s ? std::max(1.0, s->width) : 550.0;
}

double DocumentController::stageHeight() const {
    if (target_.isSymbol) {
        const Symbol* sym = findSymbol(project_, target_.symbolId);
        return sym ? std::max(1.0, sym->height) : 100.0;
    }
    const Scene* s = findScene(project_, target_.sceneId);
    return s ? std::max(1.0, s->height) : 400.0;
}

Color DocumentController::stageBackground() const {
    if (const Scene* s = target_.isSymbol ? nullptr : findScene(project_, target_.sceneId)) return s->background;
    return Color::fromHex("#ffffff");
}

FrameSpan* DocumentController::editableSpan(Layer& layer) {
    FrameSpan* span = timeline::spanAt(layer, frame_);
    if (span) return span;
    if (layer.spans.empty()) {
        layer.spans.push_back(timeline::makeSpan(0, std::max(1, frame_ + 1)));
    } else if (frame_ >= layer.spans.back().end()) {
        layer.spans.back().length = frame_ - layer.spans.back().start + 1;
    } else if (frame_ < layer.spans.front().start) {
        FrameSpan first = layer.spans.front();
        (void)first;
    }
    return timeline::spanAt(layer, frame_);
}

Layer* DocumentController::activeLayer() {
    auto* list = layers();
    if (!list || list->empty()) return nullptr;
    activeLayer_ = std::clamp(activeLayer_, 0, static_cast<int>(list->size()) - 1);
    return &(*list)[static_cast<std::size_t>(activeLayer_)];
}

Object* DocumentController::findObjectInActiveSpan(const std::string& objectId) {
    Layer* layer = activeLayer();
    if (!layer) return nullptr;
    FrameSpan* span = editableSpan(*layer);
    if (!span) return nullptr;
    return findObjectInList(span->objects, objectId);
}

Object* DocumentController::findObject(const std::string& layerId, const std::string& objectId) {
    auto* list = layers();
    if (!list) return nullptr;
    for (auto& layer : *list) {
        if (layer.id != layerId) continue;
        FrameSpan* span = timeline::spanAt(layer, frame_);
        if (!span) return nullptr;
        return findObjectInList(span->objects, objectId);
    }
    return nullptr;
}

// ---- Timeline ----------------------------------------------------------------

int DocumentController::totalFrames() const {
    const auto* list = layers();
    if (!list) return 1;
    return std::max(1, timeline::totalFrames(*list));
}

void DocumentController::setFrame(int frame) {
    int clamped = std::clamp(frame, 0, std::max(0, totalFrames() - 1));
    if (playing()) {
        playback_.stop();
        emit playbackChanged(false);
    }
    if (clamped == frame_) return;
    frame_ = clamped;
    playback_.seek(frame_);
    emit frameChanged(frame_);
    emit changed();
}

void DocumentController::syncPlayback() {
    playback_.setFrameRate(project_.frameRate > 0.0 ? project_.frameRate : 24.0);
    playback_.setTotalFrames(totalFrames());
    playback_.setLooping(playback_.looping());
    playback_.seek(frame_);
}

void DocumentController::setPlaying(bool play) {
    if (play == playback_.isPlaying()) return;
    syncPlayback();
    if (play) {
        playback_.play();
    } else {
        playback_.stop();
        frame_ = playback_.currentFrame();
    }
    emit playbackChanged(play);
    emit frameChanged(frame_);
    emit changed();
}

void DocumentController::advancePlayback(double seconds) {
    if (!playback_.isPlaying()) return;
    playback_.setFrameRate(project_.frameRate > 0.0 ? project_.frameRate : 24.0);
    playback_.setTotalFrames(totalFrames());
    bool changedFrame = playback_.advance(seconds);
    int newFrame = playback_.currentFrame();
    if (newFrame != frame_) {
        frame_ = newFrame;
        emit frameChanged(frame_);
        emit changed();
    } else if (changedFrame) {
        emit changed();
    }
}

void DocumentController::setLoop(bool loop) {
    playback_.setLooping(loop);
    emit playbackChanged(playing());
}

void DocumentController::setOnionSkin(bool on) {
    if (onionSkin_ == on) return;
    onionSkin_ = on;
    emit changed();
}

void DocumentController::setActiveLayer(int index) {
    const auto* list = layers();
    int count = list ? static_cast<int>(list->size()) : 0;
    if (count == 0) {
        activeLayer_ = 0;
        return;
    }
    activeLayer_ = std::clamp(index, 0, count - 1);
    emit changed();
}

// ---- Selection ---------------------------------------------------------------

void DocumentController::setSelection(std::vector<SelectionItem> items) {
    if (selection_ == items) return;
    selection_ = std::move(items);
    emit selectionChanged();
    emit changed();
}

std::vector<Object*> DocumentController::selectedObjects() {
    std::vector<Object*> result;
    for (const auto& item : selection_) {
        if (Object* object = findObject(item.layerId, item.objectId)) result.push_back(object);
    }
    return result;
}

// ---- Assets ------------------------------------------------------------------

QImage* DocumentController::assetImage(const std::string& assetId) {
    auto cached = imageCache_.find(assetId);
    if (cached != imageCache_.end()) return &cached->second;
    if (missingCache_.count(assetId)) return nullptr;

    const Asset* asset = findAsset(project_, assetId);
    if (!asset) {
        missingCache_[assetId] = true;
        return nullptr;
    }
    const std::filesystem::path full = assetRoot_ / std::filesystem::path(asset->path);
    QImage image(QString::fromStdString(full.string()));
    if (image.isNull()) {
        missingCache_[assetId] = true;
        return nullptr;
    }
    auto [it, inserted] = imageCache_.emplace(assetId, std::move(image));
    return &it->second;
}

bool DocumentController::isAssetMissing(const std::string& assetId) {
    return assetImage(assetId) == nullptr;
}

std::string DocumentController::importAsset(const QString& sourcePath, std::string* error) {
    QFileInfo info(sourcePath);
    if (!info.exists() || !info.isFile()) {
        if (error) *error = "File does not exist.";
        return {};
    }
    std::string ext = extensionOf(info.fileName().toStdString());
    AssetType type = AssetType::Other;
    std::string folder = "files";
    if (ext == "png" || ext == "jpg" || ext == "jpeg" || ext == "bmp" || ext == "gif" || ext == "webp" || ext == "svg") {
        type = AssetType::Image;
        folder = "images";
    } else if (ext == "wav" || ext == "mp3" || ext == "ogg") {
        type = AssetType::Audio;
        folder = "sounds";
    } else if (ext == "ttf" || ext == "otf") {
        type = AssetType::Font;
        folder = "fonts";
    }

    std::error_code ec;
    std::filesystem::create_directories(assetRoot_ / folder, ec);
    std::string base = info.completeBaseName().toStdString();
    std::string targetName = info.fileName().toStdString();
    int suffix = 2;
    while (std::filesystem::exists(assetRoot_ / folder / targetName, ec)) {
        targetName = base + "-" + std::to_string(suffix++) + "." + ext;
    }
    const std::filesystem::path dest = assetRoot_ / folder / targetName;
    if (!std::filesystem::copy_file(std::filesystem::path(sourcePath.toStdString()), dest,
                                    std::filesystem::copy_options::overwrite_existing, ec)) {
        if (error) *error = "Could not copy the file: " + ec.message();
        return {};
    }

    Asset asset;
    asset.id = ids::generate("asset");
    std::vector<std::string> names;
    for (const auto& existing : project_.assets) names.push_back(existing.name);
    asset.name = uniqueName(names, info.completeBaseName().toStdString());
    asset.type = type;
    asset.path = folder + "/" + targetName;
    if (type == AssetType::Image) {
        QImage image(QString::fromStdString(dest.string()));
        if (!image.isNull()) {
            asset.width = image.width();
            asset.height = image.height();
        }
    }
    project_.assets.push_back(asset);
    invalidateAssetCache();
    emit structureChanged();
    emit changed();
    return asset.id;
}

bool DocumentController::removeAsset(const std::string& assetId) {
    auto it = std::find_if(project_.assets.begin(), project_.assets.end(),
                           [&](const Asset& a) { return a.id == assetId; });
    if (it == project_.assets.end()) return false;
    project_.assets.erase(it);
    invalidateAssetCache();
    emit structureChanged();
    emit changed();
    return true;
}

// ---- State validation --------------------------------------------------------

void DocumentController::validateState() {
    if (project_.scenes.empty()) {
        project_.scenes.push_back(makeDefaultProject(project_.meta.name).scenes.front());
    }
    if (target_.isSymbol) {
        if (!findSymbol(project_, target_.symbolId)) {
            target_ = EditTarget{};
            target_.sceneId = project_.scenes.front().id;
            selection_.clear();
            activeLayer_ = 0;
            frame_ = 0;
            emit targetChanged();
            emit selectionChanged();
        }
    } else if (!findScene(project_, target_.sceneId)) {
        target_ = EditTarget{};
        target_.sceneId = project_.scenes.front().id;
        selection_.clear();
        activeLayer_ = 0;
        frame_ = 0;
        emit targetChanged();
        emit selectionChanged();
    }

    int layerCount = 0;
    if (const auto* list = layers()) layerCount = static_cast<int>(list->size());
    if (layerCount == 0) {
        activeLayer_ = 0;
    } else {
        activeLayer_ = std::clamp(activeLayer_, 0, layerCount - 1);
    }
    int total = totalFrames();
    if (frame_ >= total) frame_ = std::max(0, total - 1);
    if (frame_ < 0) frame_ = 0;
    playback_.setTotalFrames(total);
    playback_.seek(frame_);

    std::vector<SelectionItem> kept;
    for (const auto& item : selection_) {
        auto* list = layers();
        if (!list) break;
        const Layer* layer = nullptr;
        for (const auto& l : *list) {
            if (l.id == item.layerId) {
                layer = &l;
                break;
            }
        }
        if (!layer) continue;
        const FrameSpan* span = timeline::spanAt(*layer, frame_);
        if (!span) continue;
        if (objectExistsInList(span->objects, item.objectId)) kept.push_back(item);
    }
    if (kept.size() != selection_.size()) {
        selection_ = std::move(kept);
        emit selectionChanged();
    }
}

} // namespace fbr::studio
