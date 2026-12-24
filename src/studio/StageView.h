#pragma once

#include <QImage>
#include <QPointF>
#include <QWidget>

#include <array>
#include <optional>
#include <string>
#include <vector>

#include "DocumentController.h"

namespace fbr::studio {

// Interactive Stage. Renders the current scene or symbol at the playhead through the
// shared SceneRenderer, and implements the drawing and transform tools with undo/redo.
class StageView : public QWidget {
    Q_OBJECT
public:
    enum class Tool {
        Select, Subselect, Transform, Hand, Zoom, Rect, RoundRect, Ellipse, Line,
        Pencil, Brush, Pen, Text, Eyedropper, Eraser
    };
    Q_ENUM(Tool)

    explicit StageView(DocumentController* controller, QWidget* parent = nullptr);

    void setTool(Tool tool);
    Tool tool() const { return tool_; }

    void setGridVisible(bool on);
    bool gridVisible() const { return showGrid_; }
    void setSnapToGrid(bool on);
    bool snapToGrid() const { return snapToGrid_; }
    void setShowGuides(bool on);
    bool showGuides() const { return showGuides_; }
    void setShowRulers(bool on);
    bool showRulers() const { return showRulers_; }
    void setGridSize(double size);

    void setZoom(double zoom);
    double zoom() const { return zoom_; }
    void zoomBy(double factor);
    void fitStage();

    Color fillColor() const { return fillColor_; }
    Color strokeColor() const { return strokeColor_; }
    bool strokeEnabled() const { return strokeEnabled_; }
    double strokeWidth() const { return strokeWidth_; }
    double brushSize() const { return brushSize_; }
    double cornerRadius() const { return cornerRadius_; }
    void setFillColor(const Color& color);
    void setStrokeColor(const Color& color);
    void setStrokeEnabled(bool enabled);
    void setStrokeWidth(double width);
    void setBrushSize(double size);
    void setCornerRadius(double radius);

    QPointF worldToView(const Point& p) const;
    Point viewToWorld(const QPointF& v) const;

    void deleteSelection();
    void copySelection();
    void cutSelection();
    void pasteClipboard();
    void selectAll();
    void groupSelection();
    void ungroupSelection();
    void bringForward();
    void sendBackward();
    void alignSelection(int mode); // 0 left, 1 hcenter, 2 right, 3 top, 4 vcenter, 5 bottom

signals:
    void cursorMoved(double x, double y);
    void statusMessage(const QString& message);
    void optionsChanged();

protected:
    void paintEvent(QPaintEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    void mouseMoveEvent(QMouseEvent* event) override;
    void mouseReleaseEvent(QMouseEvent* event) override;
    void mouseDoubleClickEvent(QMouseEvent* event) override;
    void wheelEvent(QWheelEvent* event) override;
    void keyPressEvent(QKeyEvent* event) override;
    void resizeEvent(QResizeEvent* event) override;
    void dragEnterEvent(QDragEnterEvent* event) override;
    void dropEvent(QDropEvent* event) override;

private:
    enum class DragMode {
        None, Pan, Marquee, Move, Scale, Rotate, ShapeCreate, Pencil, Brush, PenHandle,
        Guide, SubNode, Eraser
    };

    struct HitObject {
        std::string layerId;
        Object object;
        int layerIndex = 0;
    };

    struct OriginalTransform {
        std::string layerId;
        std::string objectId;
        Transform transform;
    };

    DocumentController* controller_;

    Tool tool_ = Tool::Select;
    bool showGrid_ = false;
    bool snapToGrid_ = false;
    bool showGuides_ = true;
    bool showRulers_ = true;
    double gridSize_ = 20.0;
    double zoom_ = 1.0;
    QPointF origin_{100.0, 80.0};
    bool initialFitDone_ = false;

    Color fillColor_ = Color::fromHex("#4a90d9");
    Color strokeColor_ = Color::fromHex("#1c1c1c");
    bool strokeEnabled_ = true;
    double strokeWidth_ = 2.0;
    double brushSize_ = 6.0;
    double cornerRadius_ = 16.0;

    DragMode drag_ = DragMode::None;
    QPointF pressView_;
    QPointF lastView_;
    QPointF currentView_;
    Point pressWorld_;
    Point currentWorld_;
    bool dragMoved_ = false;

    // Move / scale / rotate
    std::string transformLayerId_;
    std::string transformObjectId_;
    Transform origTransform_;
    Rect localBounds_;
    int handleIndex_ = -1;
    double startAngle_ = 0.0;
    double startRotation_ = 0.0;
    std::vector<OriginalTransform> originals_;

    // Freehand and pen
    std::vector<Point> freehandPoints_;
    std::vector<PathNode> penNodes_;
    bool penActive_ = false;

    // Subselection
    std::string subLayerId_;
    std::string subObjectId_;
    size_t subPathIndex_ = 0;
    size_t subSubIndex_ = 0;
    size_t subNodeIndex_ = 0;

    // Guides
    int guideIndex_ = -1;

    // Clipboard (internal object copies)
    std::vector<Object> clipboard_;

    std::vector<HitObject> stageObjects() const;
    bool hitTest(const Point& world, std::string& layerId, Object& object) const;
    std::optional<Object> displayedSelection() const;
    std::array<QPointF, 4> viewCorners(const Object& object) const;
    std::array<QPointF, 8> viewHandles(const Object& object) const;
    QPointF rotateHandle(const Object& object) const;
    int handleAt(const QPointF& viewPos, const Object& object) const;
    bool rotateHandleAt(const QPointF& viewPos, const Object& object) const;

    void paintStage(QPainter& painter);
    void paintGrid(QPainter& painter);
    void paintGuides(QPainter& painter);
    void paintOverlay(QPainter& painter);
    void paintRulers(QPainter& painter);

    Layer* ensureActiveLayer();
    FrameSpan* activeSpan();
    int layerIndexById(const std::string& layerId) const;
    void addCreatedObject(Object object, const QString& label);
    void finishPen(bool closed);
    void cancelPen();
    void eraseObject(const std::string& layerId, const std::string& objectId);
    void createGuideFromRuler(const QPointF& viewPos);
    Rect selectionWorldBounds() const;
    void updateCursor();
    void clampZoom();
};

} // namespace fbr::studio
