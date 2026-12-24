#pragma once

#include <QLineEdit>
#include <QWidget>

#include <string>
#include <vector>

#include "DocumentController.h"
#include "flashreborn/document/TimelineOps.h"

namespace fbr::studio {

// Custom painted Timeline: playback strip, layer list (visibility, lock, rename,
// reorder) and the frame grid (keyframes, blank keyframes, spans, motion tweens,
// frame labels, playhead). All edits go through DocumentController transactions.
class TimelineWidget : public QWidget {
    Q_OBJECT
public:
    explicit TimelineWidget(DocumentController* controller, QWidget* parent = nullptr);

    QSize sizeHint() const override { return QSize(900, 220); }

    // Frame and keyframe commands (also exposed in menus and the context menu).
    void insertFrame();
    void insertKeyframe();
    void insertBlankKeyframe();
    void deleteFrame();
    void clearKeyframe();
    void toggleTween();
    void removeTween();
    void copyFrames();
    void pasteFrames();
    void setFrameLabel();
    void addLayer();
    void deleteLayer();
    void renameActiveLayer();

signals:
    void statusMessage(const QString& message);

protected:
    void paintEvent(QPaintEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void mouseDoubleClickEvent(QMouseEvent* event) override;
    void wheelEvent(QWheelEvent* event) override;
    void contextMenuEvent(QContextMenuEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;

private:
    DocumentController* controller_;
    double frameWidth_ = 14.0;
    int firstFrame_ = 0;
    int layerScroll_ = 0;
    bool draggingPlayhead_ = false;
    bool draggingFrames_ = false;
    int dragLayerFrom_ = -1;
    int dragLayerTo_ = -1;
    bool reorderingLayer_ = false;
    QLineEdit* renameEdit_ = nullptr;
    int renameLayer_ = -1;
    std::string layerClipboardSerialized_;
    int frameClipboardStart_ = 0;
    int frameClipboardLength_ = 0;
    int lastInsertFrame_ = 0;

    // Layout helpers
    int layersTop() const;
    int layerAtY(int y) const;
    int frameAtX(int x) const;
    int visibleColumns() const;
    int layerCount() const;
    void ensurePlayheadVisible();
    void beginRename(int layerIndex);
    void commitRename();
    void applyLayerToggle(int layerIndex, bool visibility);
    void applyLayerLock(int layerIndex);

    struct ClipData {
        timeline::FrameClip clip;
        bool valid = false;
    };
    ClipData frameClipboard_;
};

} // namespace fbr::studio
