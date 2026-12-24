#pragma once

#include <QImage>
#include <QObject>
#include <QString>

#include <filesystem>
#include <map>
#include <memory>
#include <string>
#include <vector>

#include "flashreborn/animation/Playback.h"
#include "flashreborn/core/CommandStack.h"
#include "flashreborn/document/Document.h"
#include "flashreborn/document/ProjectIO.h"

namespace fbr::studio {

struct SelectionItem {
    std::string layerId;
    std::string objectId;

    bool operator==(const SelectionItem& other) const {
        return layerId == other.layerId && objectId == other.objectId;
    }
};

struct EditTarget {
    bool isSymbol = false;
    std::string sceneId;
    std::string symbolId;
};

// Owns the open project and all editor state that is not stored in the document:
// edit target, selection, playhead, playback clock, undo/redo history and the image
// cache for the Library and Stage. Every mutation goes through beginEdit()/endEdit()
// so undo/redo (snapshot based) covers the whole editor.
class DocumentController : public QObject {
    Q_OBJECT
public:
    explicit DocumentController(QObject* parent = nullptr);
    ~DocumentController() override;

    // ---- Project ------------------------------------------------------------
    Project& project() { return project_; }
    const Project& project() const { return project_; }
    void setProject(Project project, const std::filesystem::path& path = {});

    void newProject(const QString& name = QStringLiteral("Untitled"));
    bool openProject(const QString& path, QString* error = nullptr, std::vector<Issue>* issues = nullptr);
    bool save(QString* error = nullptr);
    bool saveAs(const QString& path, QString* error = nullptr);
    bool isModified() const { return !history_->stack().isClean(); }
    void markSaved() { history_->stack().markSaved(); emit modifiedChanged(); }
    QString filePath() const { return QString::fromStdString(path_.generic_string()); }
    QString displayName() const;
    std::filesystem::path assetRoot() const { return assetRoot_; }

    // ---- History ------------------------------------------------------------
    void beginEdit(const std::string& label, const std::string& mergeKey = std::string());
    bool endEdit();
    void undo();
    void redo();
    bool canUndo() const { return history_->stack().canUndo(); }
    bool canRedo() const { return history_->stack().canRedo(); }
    std::string undoLabel() const { return history_->stack().undoLabel(); }
    std::string redoLabel() const { return history_->stack().redoLabel(); }

    // ---- Edit target --------------------------------------------------------
    EditTarget target() const { return target_; }
    void setEditScene(const std::string& sceneId);
    void setEditSymbol(const std::string& symbolId);
    void exitSymbolEdit();
    std::vector<Layer>* layers();
    const std::vector<Layer>* layers() const;
    Scene* scene();
    Symbol* symbol();
    double stageWidth() const;
    double stageHeight() const;
    Color stageBackground() const;
    FrameSpan* editableSpan(Layer& layer);
    Layer* activeLayer();
    Object* findObjectInActiveSpan(const std::string& objectId);

    // ---- Timeline -----------------------------------------------------------
    int frame() const { return frame_; }
    void setFrame(int frame);
    int totalFrames() const;
    bool playing() const { return playback_.isPlaying(); }
    void setPlaying(bool play);
    void advancePlayback(double seconds);
    bool loop() const { return playback_.looping(); }
    void setLoop(bool loop);
    bool onionSkin() const { return onionSkin_; }
    void setOnionSkin(bool on);

    int activeLayerIndex() const { return activeLayer_; }
    void setActiveLayer(int index);

    // ---- Selection ----------------------------------------------------------
    const std::vector<SelectionItem>& selection() const { return selection_; }
    void setSelection(std::vector<SelectionItem> items);
    void clearSelection() { setSelection({}); }
    std::vector<Object*> selectedObjects();
    Object* findObject(const std::string& layerId, const std::string& objectId);

    // ---- Assets -------------------------------------------------------------
    QImage* assetImage(const std::string& assetId);
    bool isAssetMissing(const std::string& assetId);
    std::string importAsset(const QString& sourcePath, std::string* error = nullptr);
    bool removeAsset(const std::string& assetId);
    void invalidateAssetCache() { imageCache_.clear(); missingCache_.clear(); }

    // Signals used by several panels.
    void notifyChanged() { emit changed(); }
    void notifyStructure() { emit structureChanged(); }

signals:
    void changed();
    void structureChanged();
    void targetChanged();
    void selectionChanged();
    void frameChanged(int frame);
    void playbackChanged(bool playing);
    void modifiedChanged();
    void logMessage(const QString& text);

private:
    Project project_;
    std::filesystem::path path_;
    std::filesystem::path assetRoot_;
    EditTarget target_;
    std::vector<SelectionItem> selection_;
    int activeLayer_ = 0;
    int frame_ = 0;
    bool onionSkin_ = false;
    animation::Playback playback_;
    std::unique_ptr<TransactionHistory> history_;
    std::map<std::string, QImage> imageCache_;
    std::map<std::string, bool> missingCache_;

    void resetHistory();
    std::string capture() const;
    void restore(const std::string& state);
    void afterHistoryChange();
    void validateState();
    void syncPlayback();
};

} // namespace fbr::studio
