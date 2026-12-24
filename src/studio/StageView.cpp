#include "StageView.h"

#include "../renderer/QtCanvas.h"

#include "flashreborn/animation/TimelineEval.h"
#include "flashreborn/core/Uuid.h"
#include "flashreborn/document/Geometry.h"
#include "flashreborn/document/ObjectFactory.h"
#include "flashreborn/document/TimelineOps.h"
#include "flashreborn/renderer/SceneRenderer.h"

#include <QDragEnterEvent>
#include <QDropEvent>
#include <QFontMetricsF>
#include <QKeyEvent>
#include <QLineF>
#include <QMimeData>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QPolygonF>
#include <QWheelEvent>

#include <algorithm>
#include <cmath>

namespace fbr::studio {

namespace {

constexpr double kRulerSize = 18.0;
constexpr double kHandleSize = 8.0;

QColor toQColor(const Color& c) { return QColor::fromRgbF(c.r, c.g, c.b, 1.0); }

FillStyle currentFill(const Color& color) {
    FillStyle fill;
    fill.type = FillType::Solid;
    fill.color = color;
    return fill;
}

StrokeStyle currentStroke(const Color& color, double width) {
    StrokeStyle stroke;
    stroke.enabled = true;
    stroke.color = color;
    stroke.width = width;
    stroke.cap = StrokeCap::Round;
    stroke.join = StrokeJoin::Round;
    return stroke;
}

double niceStep(double zoom) {
    for (double p = 0.01; p < 1e6; p *= 10.0) {
        for (double m : {1.0, 2.0, 5.0}) {
            if (m * p * zoom >= 52.0) return m * p;
        }
    }
    return 1000.0;
}

QPointF lerpPoint(const QPointF& a, const QPointF& b, double t) { return a + (b - a) * t; }

bool isDarkUi(const QWidget* w) { return w->palette().color(QPalette::Window).lightness() < 128; }

} // namespace

StageView::StageView(DocumentController* controller, QWidget* parent)
    : QWidget(parent), controller_(controller) {
    setFocusPolicy(Qt::StrongFocus);
    setMouseTracking(true);
    setAcceptDrops(true);
    setMinimumSize(320, 240);
    setAttribute(Qt::WA_OpaquePaintEvent, true);

    connect(controller_, &DocumentController::changed, this, qOverload<>(&QWidget::update));
    connect(controller_, &DocumentController::targetChanged, this, [this]() {
        initialFitDone_ = false;
        cancelPen();
        drag_ = DragMode::None;
        fitStage();
        update();
    });
    connect(controller_, &DocumentController::selectionChanged, this, qOverload<>(&QWidget::update));
    updateCursor();
}

// ---- Options and view ----------------------------------------------------------

void StageView::setTool(Tool tool) {
    tool_ = tool;
    cancelPen();
    drag_ = DragMode::None;
    updateCursor();
    update();
}

void StageView::setGridVisible(bool on) {
    showGrid_ = on;
    update();
}

void StageView::setSnapToGrid(bool on) {
    snapToGrid_ = on;
    emit statusMessage(on ? QStringLiteral("Snap to grid: on") : QStringLiteral("Snap to grid: off"));
}

void StageView::setShowGuides(bool on) {
    showGuides_ = on;
    update();
}

void StageView::setShowRulers(bool on) {
    showRulers_ = on;
    update();
}

void StageView::setGridSize(double size) {
    gridSize_ = std::clamp(size, 2.0, 500.0);
    update();
}

void StageView::setFillColor(const Color& color) {
    fillColor_ = color;
    emit optionsChanged();
    update();
}

void StageView::setStrokeColor(const Color& color) {
    strokeColor_ = color;
    emit optionsChanged();
    update();
}

void StageView::setStrokeEnabled(bool enabled) {
    strokeEnabled_ = enabled;
    emit optionsChanged();
    update();
}

void StageView::setStrokeWidth(double width) {
    strokeWidth_ = std::clamp(width, 0.5, 200.0);
    emit optionsChanged();
}

void StageView::setBrushSize(double size) {
    brushSize_ = std::clamp(size, 1.0, 200.0);
    emit optionsChanged();
}

void StageView::setCornerRadius(double radius) {
    cornerRadius_ = std::clamp(radius, 0.0, 400.0);
    emit optionsChanged();
}

void StageView::clampZoom() { zoom_ = std::clamp(zoom_, 0.05, 32.0); }

void StageView::setZoom(double zoom) {
    zoom_ = zoom;
    clampZoom();
    update();
}

void StageView::zoomBy(double factor) {
    QPointF center(width() * 0.5, height() * 0.5);
    if (showRulers_) center += QPointF(kRulerSize * 0.5, kRulerSize * 0.5);
    Point world = viewToWorld(center);
    zoom_ *= factor;
    clampZoom();
    origin_ = center - QPointF(world.x * zoom_, world.y * zoom_);
    emit statusMessage(QStringLiteral("Zoom: %1%").arg(zoom_ * 100.0, 0, 'f', 0));
    update();
}

void StageView::fitStage() {
    double w = width();
    double h = height();
    if (w < 10 || h < 10) return;
    double ruler = showRulers_ ? kRulerSize : 0.0;
    double margin = 36.0;
    double availW = std::max(40.0, w - 2 * margin - ruler);
    double availH = std::max(40.0, h - 2 * margin - ruler);
    double sw = controller_->stageWidth();
    double sh = controller_->stageHeight();
    zoom_ = std::clamp(std::min(availW / sw, availH / sh), 0.05, 32.0);
    Point centerWorld = controller_->target().isSymbol ? Point{0.0, 0.0} : Point{sw * 0.5, sh * 0.5};
    QPointF centerView(ruler + (w - ruler) * 0.5, ruler + (h - ruler) * 0.5);
    origin_ = centerView - QPointF(centerWorld.x * zoom_, centerWorld.y * zoom_);
    initialFitDone_ = isVisible();
    update();
}

QPointF StageView::worldToView(const Point& p) const {
    return QPointF(origin_.x() + p.x * zoom_, origin_.y() + p.y * zoom_);
}

Point StageView::viewToWorld(const QPointF& v) const {
    return Point{(v.x() - origin_.x()) / zoom_, (v.y() - origin_.y()) / zoom_};
}

void StageView::resizeEvent(QResizeEvent* event) {
    QWidget::resizeEvent(event);
    if (!initialFitDone_) fitStage();
}

void StageView::updateCursor() {
    switch (tool_) {
    case Tool::Hand: setCursor(Qt::OpenHandCursor); break;
    case Tool::Text: setCursor(Qt::IBeamCursor); break;
    case Tool::Select: case Tool::Transform: setCursor(Qt::ArrowCursor); break;
    case Tool::Subselect: setCursor(Qt::PointingHandCursor); break;
    default: setCursor(Qt::CrossCursor); break;
    }
}

// ---- Object lookup and handles -------------------------------------------------

Layer* StageView::ensureActiveLayer() {
    auto* layers = controller_->layers();
    if (!layers) return nullptr;
    if (layers->empty()) {
        timeline::addLayer(*layers, timeline::makeLayer(timeline::uniqueLayerName(*layers, "Layer")), 0);
        controller_->setActiveLayer(0);
    }
    return controller_->activeLayer();
}

FrameSpan* StageView::activeSpan() {
    Layer* layer = controller_->activeLayer();
    if (!layer) return nullptr;
    return controller_->editableSpan(*layer);
}

int StageView::layerIndexById(const std::string& layerId) const {
    const auto* layers = controller_->layers();
    if (!layers) return -1;
    for (size_t i = 0; i < layers->size(); ++i) {
        if ((*layers)[i].id == layerId) return static_cast<int>(i);
    }
    return -1;
}

std::vector<StageView::HitObject> StageView::stageObjects() const {
    std::vector<HitObject> out;
    const auto* layers = controller_->layers();
    if (!layers) return out;
    int frame = controller_->frame();
    for (size_t li = 0; li < layers->size(); ++li) {
        const Layer& layer = (*layers)[li];
        if (!layer.visible) continue;
        std::vector<Object> objects = animation::layerObjectsAt(layer, frame);
        // Later objects draw on top, so add them in reverse for top-first picking.
        for (auto it = objects.rbegin(); it != objects.rend(); ++it) {
            out.push_back(HitObject{layer.id, *it, static_cast<int>(li)});
        }
    }
    return out;
}

bool StageView::hitTest(const Point& world, std::string& layerId, Object& object) const {
    const auto* layers = controller_->layers();
    if (!layers) return false;
    double tolerance = 4.0 / zoom_;
    for (const auto& hit : stageObjects()) {
        if (hit.layerIndex < 0 || hit.layerIndex >= static_cast<int>(layers->size())) continue;
        const Layer& layer = (*layers)[static_cast<size_t>(hit.layerIndex)];
        if (layer.locked) continue;
        if (geometry::hitTest(hit.object, &controller_->project(), world, tolerance)) {
            layerId = hit.layerId;
            object = hit.object;
            return true;
        }
    }
    return false;
}

std::optional<Object> StageView::displayedSelection() const {
    const auto& selection = controller_->selection();
    if (selection.size() != 1) return std::nullopt;
    const auto& item = selection.front();
    for (const auto& hit : stageObjects()) {
        if (hit.layerId == item.layerId && hit.object.id == item.objectId) return hit.object;
    }
    return std::nullopt;
}

std::array<QPointF, 4> StageView::viewCorners(const Object& object) const {
    Rect bounds = geometry::localBounds(object, &controller_->project());
    Point local[4] = {
        {bounds.left(), bounds.top()},
        {bounds.right(), bounds.top()},
        {bounds.right(), bounds.bottom()},
        {bounds.left(), bounds.bottom()},
    };
    std::array<QPointF, 4> out;
    for (int i = 0; i < 4; ++i) {
        out[static_cast<size_t>(i)] = worldToView(transformPoint(object.transform, local[i]));
    }
    return out;
}

std::array<QPointF, 8> StageView::viewHandles(const Object& object) const {
    auto c = viewCorners(object);
    std::array<QPointF, 8> h;
    for (int i = 0; i < 4; ++i) h[static_cast<size_t>(i)] = c[static_cast<size_t>(i)];
    h[4] = lerpPoint(c[0], c[1], 0.5); // top
    h[5] = lerpPoint(c[1], c[2], 0.5); // right
    h[6] = lerpPoint(c[3], c[2], 0.5); // bottom
    h[7] = lerpPoint(c[0], c[3], 0.5); // left
    return h;
}

QPointF StageView::rotateHandle(const Object& object) const {
    auto h = viewHandles(object);
    QPointF center = lerpPoint(h[0], h[2], 0.5);
    QPointF topMid = h[4];
    QPointF d = topMid - center;
    double len = std::hypot(d.x(), d.y());
    if (len < 1e-6) d = QPointF(0.0, -1.0);
    else d /= len;
    return topMid + d * 26.0;
}

int StageView::handleAt(const QPointF& viewPos, const Object& object) const {
    auto h = viewHandles(object);
    for (int i = 0; i < 8; ++i) {
        QPointF d = viewPos - h[static_cast<size_t>(i)];
        if (std::hypot(d.x(), d.y()) <= kHandleSize * 0.85) return i;
    }
    return -1;
}

bool StageView::rotateHandleAt(const QPointF& viewPos, const Object& object) const {
    QPointF d = viewPos - rotateHandle(object);
    return std::hypot(d.x(), d.y()) <= kHandleSize;
}

// ---- Painting -------------------------------------------------------------------

void StageView::paintEvent(QPaintEvent*) {
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setRenderHint(QPainter::TextAntialiasing, true);
    painter.fillRect(rect(), isDarkUi(this) ? QColor("#1b1d21") : QColor("#e8eaed"));

    paintStage(painter);
    if (showGrid_) paintGrid(painter);
    if (showGuides_) paintGuides(painter);
    paintOverlay(painter);
    paintRulers(painter);
}

void StageView::paintStage(QPainter& painter) {
    double sw = controller_->stageWidth();
    double sh = controller_->stageHeight();
    bool symbolTarget = controller_->target().isSymbol;
    QRectF stageRect = symbolTarget ? QRectF(-sw * 0.5, -sh * 0.5, sw, sh) : QRectF(0.0, 0.0, sw, sh);

    // Drop shadow and border around the stage.
    QPointF tl = worldToView(Point{stageRect.left(), stageRect.top()});
    QPointF br = worldToView(Point{stageRect.right(), stageRect.bottom()});
    QRectF viewRect(tl, br);
    painter.fillRect(viewRect.translated(5.0, 6.0), QColor(0, 0, 0, isDarkUi(this) ? 70 : 30));

    painter.save();
    painter.translate(origin_);
    painter.scale(zoom_, zoom_);

    render::QtCanvas canvas(painter);
    render::SceneRenderer renderer(controller_->project(), canvas);
    std::map<std::string, int> imageIds;
    renderer.imageProvider = [&](const std::string& assetId) -> int {
        auto it = imageIds.find(assetId);
        if (it != imageIds.end()) return it->second;
        int id = 0;
        QImage* image = controller_->assetImage(assetId);
        if (image && !image->isNull()) id = canvas.registerImage(*image);
        imageIds[assetId] = id;
        return id;
    };

    int frame = controller_->frame();
    bool onion = controller_->onionSkin() && !controller_->playing();
    if (const Scene* scene = controller_->scene()) {
        if (onion) {
            if (frame > 0) renderer.drawScene(*scene, frame - 1, render::RenderOptions{0.22, false});
            if (frame + 1 < controller_->totalFrames())
                renderer.drawScene(*scene, frame + 1, render::RenderOptions{0.14, false});
        }
        renderer.drawScene(*scene, frame);
    } else if (const Symbol* symbol = controller_->symbol()) {
        FillStyle bg = currentFill(Color::fromHex("#3a3d42"));
        canvas.beginPath();
        canvas.moveTo(stageRect.left(), stageRect.top());
        canvas.lineTo(stageRect.right(), stageRect.top());
        canvas.lineTo(stageRect.right(), stageRect.bottom());
        canvas.lineTo(stageRect.left(), stageRect.bottom());
        canvas.closePath();
        canvas.fillPath(bg, Rect{stageRect.left(), stageRect.top(), stageRect.width(), stageRect.height()});

        if (onion) {
            if (frame > 0) {
                canvas.save();
                canvas.clipRect(stageRect.left(), stageRect.top(), stageRect.width(), stageRect.height());
                renderer.drawSymbol(*symbol, frame - 1, 0.22);
                canvas.restore();
            }
            if (frame + 1 < controller_->totalFrames()) {
                canvas.save();
                canvas.clipRect(stageRect.left(), stageRect.top(), stageRect.width(), stageRect.height());
                renderer.drawSymbol(*symbol, frame + 1, 0.14);
                canvas.restore();
            }
        }
        canvas.save();
        canvas.clipRect(stageRect.left(), stageRect.top(), stageRect.width(), stageRect.height());
        renderer.drawSymbol(*symbol, frame);
        canvas.restore();
    }
    painter.restore();

    painter.setPen(QPen(isDarkUi(this) ? QColor("#4a4e57") : QColor("#8f97a3"), 1.0));
    painter.setBrush(Qt::NoBrush);
    painter.drawRect(viewRect.adjusted(-0.5, -0.5, 0.5, 0.5));
}

void StageView::paintGrid(QPainter& painter) {
    double sw = controller_->stageWidth();
    double sh = controller_->stageHeight();
    bool symbolTarget = controller_->target().isSymbol;
    double left = symbolTarget ? -sw * 0.5 : 0.0;
    double top = symbolTarget ? -sh * 0.5 : 0.0;
    double right = left + sw;
    double bottom = top + sh;
    if (gridSize_ <= 0.0) return;

    painter.save();
    QPointF tl = worldToView(Point{left, top});
    QPointF br = worldToView(Point{right, bottom});
    painter.setClipRect(QRectF(tl, br));
    painter.setPen(QPen(QColor(255, 255, 255, 26), 1.0));

    double startX = std::ceil(left / gridSize_) * gridSize_;
    for (double x = startX; x <= right + 1e-6; x += gridSize_) {
        QPointF a = worldToView(Point{x, top});
        QPointF b = worldToView(Point{x, bottom});
        painter.drawLine(a, b);
    }
    double startY = std::ceil(top / gridSize_) * gridSize_;
    for (double y = startY; y <= bottom + 1e-6; y += gridSize_) {
        QPointF a = worldToView(Point{left, y});
        QPointF b = worldToView(Point{right, y});
        painter.drawLine(a, b);
    }
    painter.restore();
}

void StageView::paintGuides(QPainter& painter) {
    Scene* scene = controller_->scene();
    if (!scene) return;
    painter.save();
    QPen pen(QColor("#22b8cf"), 1.0);
    painter.setPen(pen);
    for (const auto& guide : scene->guides) {
        if (guide.vertical) {
            double vx = std::round(worldToView(Point{guide.position, 0.0}).x()) + 0.5;
            painter.drawLine(QPointF(vx, showRulers_ ? kRulerSize : 0.0), QPointF(vx, height()));
        } else {
            double vy = std::round(worldToView(Point{0.0, guide.position}).y()) + 0.5;
            painter.drawLine(QPointF(showRulers_ ? kRulerSize : 0.0, vy), QPointF(width(), vy));
        }
    }
    painter.restore();
}

void StageView::paintOverlay(QPainter& painter) {
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing, true);

    const auto& selection = controller_->selection();
    // Outlines for every selected (displayed) object.
    for (const auto& hit : stageObjects()) {
        bool selected = false;
        for (const auto& item : selection) {
            if (item.layerId == hit.layerId && item.objectId == hit.object.id) {
                selected = true;
                break;
            }
        }
        if (!selected) continue;
        auto c = viewCorners(hit.object);
        QPolygonF poly;
        for (const auto& p : c) poly << p;
        painter.setPen(QPen(QColor("#4aa3ff"), 1.3));
        painter.setBrush(Qt::NoBrush);
        painter.drawPolygon(poly);
    }

    // Handles for a single selection (Select / Transform tools only).
    if (selection.size() == 1 && (tool_ == Tool::Select || tool_ == Tool::Transform)) {
        if (auto sel = displayedSelection()) {
            auto handles = viewHandles(*sel);
            painter.setPen(QPen(QColor("#4aa3ff"), 1.1));
            painter.setBrush(QColor("#f7f9fb"));
            for (const auto& handle : handles) {
                painter.drawRect(QRectF(handle.x() - kHandleSize * 0.5, handle.y() - kHandleSize * 0.5,
                                        kHandleSize, kHandleSize));
            }
            QPointF rh = rotateHandle(*sel);
            painter.setPen(QPen(QColor("#4aa3ff"), 1.1));
            painter.drawLine(handles[4], rh);
            painter.setBrush(QColor("#ffd166"));
            painter.drawEllipse(rh, 5.0, 5.0);
        }
    }

    // Subselection node marker.
    if (!subLayerId_.empty()) {
        if (Object* object = controller_->findObject(subLayerId_, subObjectId_)) {
            if (object->type == ObjectType::Shape && subPathIndex_ < object->paths.size() &&
                subSubIndex_ < object->paths[subPathIndex_].subpaths.size()) {
                const auto& nodes = object->paths[subPathIndex_].subpaths[subSubIndex_].nodes;
                if (subNodeIndex_ < nodes.size()) {
                    const auto& node = nodes[subNodeIndex_];
                    QPointF p = worldToView(transformPoint(object->transform, Point{node.x, node.y}));
                    painter.setPen(QPen(QColor("#ffd166"), 1.5));
                    painter.setBrush(QColor(255, 209, 102, 90));
                    painter.drawEllipse(p, 5.0, 5.0);
                }
            }
        }
    }

    // Shape preview while dragging.
    if (drag_ == DragMode::ShapeCreate) {
        painter.setPen(QPen(QColor("#4aa3ff"), 1.4, Qt::DashLine));
        painter.setBrush(QColor(74, 163, 255, 36));
        if (tool_ == Tool::Line) {
            painter.drawLine(pressView_, currentView_);
        } else {
            QRectF r = QRectF(pressView_, currentView_).normalized();
            if (tool_ == Tool::Ellipse) painter.drawEllipse(r);
            else if (tool_ == Tool::RoundRect)
                painter.drawRoundedRect(r, cornerRadius_ * zoom_, cornerRadius_ * zoom_);
            else painter.drawRect(r);
        }
    }

    // Freehand preview while drawing.
    if ((drag_ == DragMode::Pencil || drag_ == DragMode::Brush) && freehandPoints_.size() >= 2) {
        QPainterPath path;
        path.moveTo(worldToView(freehandPoints_.front()));
        for (size_t i = 1; i < freehandPoints_.size(); ++i) path.lineTo(worldToView(freehandPoints_[i]));
        QColor color = toQColor(drag_ == DragMode::Brush ? fillColor_ : strokeColor_);
        double widthPx = std::max(1.0, (drag_ == DragMode::Brush ? brushSize_ : strokeWidth_) * zoom_);
        painter.setPen(QPen(color, widthPx, Qt::SolidLine, Qt::RoundCap, Qt::RoundJoin));
        painter.setBrush(Qt::NoBrush);
        painter.drawPath(path);
    }

    // Pen preview.
    if (penActive_ || !penNodes_.empty()) {
        painter.setPen(QPen(QColor("#4aa3ff"), 1.6));
        painter.setBrush(Qt::NoBrush);
        QPainterPath path;
        if (!penNodes_.empty()) {
            path.moveTo(worldToView(Point{penNodes_[0].x, penNodes_[0].y}));
            for (size_t i = 1; i < penNodes_.size(); ++i) {
                const PathNode& prev = penNodes_[i - 1];
                const PathNode& node = penNodes_[i];
                if (prev.hasOut || node.hasIn) {
                    path.cubicTo(worldToView(Point{prev.hasOut ? prev.outX : prev.x, prev.hasOut ? prev.outY : prev.y}),
                                 worldToView(Point{node.hasIn ? node.inX : node.x, node.hasIn ? node.inY : node.y}),
                                 worldToView(Point{node.x, node.y}));
                } else {
                    path.lineTo(worldToView(Point{node.x, node.y}));
                }
            }
            if (drag_ == DragMode::PenHandle && !penNodes_.empty()) {
                // The last node's outgoing handle follows the mouse while dragging.
                const PathNode& last = penNodes_.back();
                path.cubicTo(worldToView(Point{last.hasOut ? last.outX : last.x, last.hasOut ? last.outY : last.y}),
                             currentView_, currentView_);
            }
        }
        painter.drawPath(path);
        // Nodes and handles.
        for (const auto& node : penNodes_) {
            QPointF anchor = worldToView(Point{node.x, node.y});
            painter.setPen(QPen(QColor("#9ecbff"), 1.0));
            if (node.hasIn) {
                QPointF h = worldToView(Point{node.inX, node.inY});
                painter.drawLine(anchor, h);
                painter.setBrush(QColor("#ffd166"));
                painter.drawEllipse(h, 3.0, 3.0);
            }
            if (node.hasOut) {
                QPointF h = worldToView(Point{node.outX, node.outY});
                painter.setPen(QPen(QColor("#9ecbff"), 1.0));
                painter.drawLine(anchor, h);
                painter.setBrush(QColor("#ffd166"));
                painter.drawEllipse(h, 3.0, 3.0);
            }
            painter.setPen(QPen(QColor("#4aa3ff"), 1.4));
            painter.setBrush(QColor("#f7f9fb"));
            painter.drawRect(QRectF(anchor.x() - 4.0, anchor.y() - 4.0, 8.0, 8.0));
        }
        if (penActive_ && !penNodes_.empty()) {
            // Rubber band to the cursor when not dragging a handle.
            if (drag_ != DragMode::PenHandle) {
                const PathNode& last = penNodes_.back();
                painter.setPen(QPen(QColor("#4aa3ff"), 1.0, Qt::DashLine));
                painter.drawLine(worldToView(Point{last.x, last.y}), currentView_);
            }
        }
    }

    // Marquee.
    if (drag_ == DragMode::Marquee) {
        QRectF r = QRectF(pressView_, currentView_).normalized();
        painter.setPen(QPen(QColor("#4aa3ff"), 1.0, Qt::DashLine));
        painter.setBrush(QColor(74, 163, 255, 40));
        painter.drawRect(r);
    }

    // Guide being dragged.
    if (drag_ == DragMode::Guide) {
        if (Scene* scene = controller_->scene()) {
            if (guideIndex_ >= 0 && guideIndex_ < static_cast<int>(scene->guides.size())) {
                const Guide& g = scene->guides[static_cast<size_t>(guideIndex_)];
                painter.setPen(QPen(QColor("#22b8cf"), 1.0, Qt::DashLine));
                if (g.vertical) {
                    double vx = worldToView(Point{g.position, 0.0}).x();
                    painter.drawLine(QPointF(vx, 0.0), QPointF(vx, height()));
                } else {
                    double vy = worldToView(Point{0.0, g.position}).y();
                    painter.drawLine(QPointF(0.0, vy), QPointF(width(), vy));
                }
            }
        }
    }

    painter.restore();
}

void StageView::paintRulers(QPainter& painter) {
    if (!showRulers_) return;
    const int rs = static_cast<int>(kRulerSize);
    painter.save();
    painter.setRenderHint(QPainter::Antialiasing, false);
    const bool darkUi = isDarkUi(this);
    painter.fillRect(QRect(0, 0, width(), rs), darkUi ? QColor("#26282c") : QColor("#dfe2e6"));
    painter.fillRect(QRect(0, 0, rs, height()), darkUi ? QColor("#26282c") : QColor("#dfe2e6"));
    painter.setPen(darkUi ? QColor("#3c4048") : QColor("#b6bcc5"));
    painter.drawLine(0, rs, width(), rs);
    painter.drawLine(rs, 0, rs, height());
    painter.fillRect(QRect(0, 0, rs, rs), darkUi ? QColor("#2e3137") : QColor("#d2d6db"));

    QFont font = painter.font();
    font.setPointSize(7);
    painter.setFont(font);
    double step = niceStep(zoom_);

    // Top ruler (scene x coordinates).
    double worldLeft = viewToWorld(QPointF(rs, 0.0)).x;
    double worldRight = viewToWorld(QPointF(width(), 0.0)).x;
    double first = std::ceil(worldLeft / step) * step;
    for (double x = first; x <= worldRight + 1e-9; x += step) {
        int vx = static_cast<int>(std::round(worldToView(Point{x, 0.0}).x()));
        if (vx < rs + 1) continue;
        painter.setPen(darkUi ? QColor("#8d949e") : QColor("#6a717c"));
        painter.drawLine(vx, rs - 6, vx, rs - 1);
        painter.setPen(darkUi ? QColor("#c2c7cf") : QColor("#2b3038"));
        painter.drawText(vx + 2, rs - 6, QString::number(x, 'g', 6));
    }
    // Left ruler (scene y coordinates), text rotated.
    double worldTop = viewToWorld(QPointF(0.0, rs)).y;
    double worldBottom = viewToWorld(QPointF(0.0, height())).y;
    double firstY = std::ceil(worldTop / step) * step;
    for (double y = firstY; y <= worldBottom + 1e-9; y += step) {
        int vy = static_cast<int>(std::round(worldToView(Point{0.0, y}).y()));
        if (vy < rs + 1) continue;
        painter.setPen(darkUi ? QColor("#8d949e") : QColor("#6a717c"));
        painter.drawLine(rs - 6, vy, rs - 1, vy);
        painter.save();
        painter.translate(rs - 6, vy - 2);
        painter.rotate(-90.0);
        painter.setPen(darkUi ? QColor("#c2c7cf") : QColor("#2b3038"));
        painter.drawText(0, 0, QString::number(y, 'g', 6));
        painter.restore();
    }
    painter.restore();
}

// ---- Creation helpers ------------------------------------------------------------

void StageView::addCreatedObject(Object object, const QString& label) {
    Layer* layer = ensureActiveLayer();
    FrameSpan* span = layer ? controller_->editableSpan(*layer) : nullptr;
    if (!layer || !span) {
        controller_->endEdit();
        return;
    }
    std::string objectId = object.id;
    std::string layerId = layer->id;
    span->objects.push_back(std::move(object));
    controller_->endEdit();
    controller_->setSelection({{layerId, objectId}});
    emit statusMessage(label);
}

void StageView::finishPen(bool closed) {
    if (!penActive_) return;
    penActive_ = false;
    drag_ = DragMode::None;
    std::vector<PathNode> nodes = penNodes_;
    penNodes_.clear();
    if (nodes.size() < 2) {
        controller_->endEdit();
        update();
        return;
    }
    if (closed && nodes.size() >= 2) {
        // If the last node sits on the first one, drop the duplicate.
        const PathNode& a = nodes.front();
        const PathNode& b = nodes.back();
        if (std::hypot(a.x - b.x, a.y - b.y) < 1.5 / zoom_) nodes.pop_back();
    }
    if (nodes.size() < 2) {
        controller_->endEdit();
        return;
    }
    VectorPath path;
    SubPath sub;
    sub.nodes = nodes;
    sub.closed = closed;
    path.subpaths.push_back(sub);
    FillStyle fill = currentFill(fillColor_);
    if (!closed) fill.type = FillType::None;
    Object object = factory::createShape({path}, fill, currentStroke(strokeColor_, strokeWidth_), "Pen Path");
    addCreatedObject(std::move(object), closed ? QStringLiteral("Closed path added") : QStringLiteral("Open path added"));
}

void StageView::cancelPen() {
    if (!penActive_) return;
    penActive_ = false;
    if (drag_ == DragMode::PenHandle) drag_ = DragMode::None;
    penNodes_.clear();
    controller_->endEdit();
    update();
}

void StageView::eraseObject(const std::string& layerId, const std::string& objectId) {
    auto* layers = controller_->layers();
    if (!layers) return;
    for (auto& layer : *layers) {
        if (layer.id != layerId) continue;
        FrameSpan* span = timeline::spanAt(layer, controller_->frame());
        if (!span) return;
        const size_t before = span->objects.size();
        std::erase_if(span->objects, [&](const Object& o) { return o.id == objectId; });
        if (span->objects.size() != before) {
            auto selection = controller_->selection();
            selection.erase(std::remove_if(selection.begin(), selection.end(),
                                           [&](const SelectionItem& s) {
                                               return s.layerId == layerId && s.objectId == objectId;
                                           }),
                            selection.end());
            controller_->setSelection(selection);
            controller_->notifyChanged();
        }
        return;
    }
}

void StageView::createGuideFromRuler(const QPointF& viewPos) {
    Scene* scene = controller_->scene();
    if (!scene) return;
    controller_->beginEdit("Add Guide");
    Guide guide;
    Point world = viewToWorld(viewPos);
    if (viewPos.y() < kRulerSize) {
        guide.vertical = true;
        guide.position = snapToGrid_ ? std::round(world.x / gridSize_) * gridSize_ : world.x;
    } else {
        guide.vertical = false;
        guide.position = snapToGrid_ ? std::round(world.y / gridSize_) * gridSize_ : world.y;
    }
    scene->guides.push_back(guide);
    guideIndex_ = static_cast<int>(scene->guides.size()) - 1;
    drag_ = DragMode::Guide;
    controller_->notifyChanged();
    emit statusMessage(QStringLiteral("Drag the guide onto the ruler to remove it"));
}

// ---- Mouse ---------------------------------------------------------------------

void StageView::mousePressEvent(QMouseEvent* event) {
    setFocus();
    QPointF pos = event->position();
    pressView_ = lastView_ = currentView_ = pos;
    pressWorld_ = currentWorld_ = viewToWorld(pos);
    dragMoved_ = false;
    const double ruler = showRulers_ ? kRulerSize : 0.0;
    bool symbolTarget = controller_->target().isSymbol;

    if (event->button() == Qt::MiddleButton) {
        drag_ = DragMode::Pan;
        setCursor(Qt::ClosedHandCursor);
        return;
    }
    if (event->button() == Qt::RightButton) {
        if (penActive_) finishPen(false);
        return;
    }
    if (event->button() != Qt::LeftButton) return;

    // Rulers create guides (scenes only).
    if (showRulers_ && !symbolTarget) {
        if (pos.y() < ruler && pos.x() >= ruler) {
            createGuideFromRuler(pos);
            return;
        }
        if (pos.x() < ruler && pos.y() >= ruler) {
            createGuideFromRuler(pos);
            return;
        }
    }

    switch (tool_) {
    case Tool::Hand:
        drag_ = DragMode::Pan;
        setCursor(Qt::ClosedHandCursor);
        return;
    case Tool::Zoom:
        zoomBy((event->modifiers() & Qt::AltModifier) ? 1.0 / 1.25 : 1.25);
        return;
    case Tool::Eyedropper: {
        QImage shot = grab(QRect(pos.toPoint(), QSize(1, 1))).toImage();
        if (!shot.isNull()) {
            QColor c = shot.pixelColor(0, 0);
            fillColor_ = Color{c.redF(), c.greenF(), c.blueF(), 1.0};
            emit optionsChanged();
            emit statusMessage(QStringLiteral("Picked color %1").arg(c.name().toUpper()));
        }
        return;
    }
    case Tool::Text: {
        controller_->beginEdit("Add Text");
        Point world = pressWorld_;
        if (snapToGrid_) {
            world.x = std::round(world.x / gridSize_) * gridSize_;
            world.y = std::round(world.y / gridSize_) * gridSize_;
        }
        Object text = factory::createText(world, "Text", "Text");
        text.text.color = fillColor_;
        addCreatedObject(std::move(text), QStringLiteral("Text added. Edit its content in Properties."));
        return;
    }
    case Tool::Eraser: {
        controller_->beginEdit("Erase");
        std::string layerId;
        Object hit;
        if (hitTest(pressWorld_, layerId, hit)) eraseObject(layerId, hit.id);
        drag_ = DragMode::Eraser;
        return;
    }
    case Tool::Pencil:
    case Tool::Brush: {
        drag_ = tool_ == Tool::Pencil ? DragMode::Pencil : DragMode::Brush;
        freehandPoints_.clear();
        freehandPoints_.push_back(pressWorld_);
        controller_->beginEdit(drag_ == DragMode::Pencil ? "Pencil" : "Brush");
        return;
    }
    case Tool::Pen: {
        if (!penActive_) {
            penActive_ = true;
            penNodes_.clear();
            controller_->beginEdit("Pen Path");
        }
        if (penNodes_.size() >= 2) {
            const PathNode& first = penNodes_.front();
            QPointF firstView = worldToView(Point{first.x, first.y});
            if (QLineF(firstView, pos).length() <= 10.0) {
                finishPen(true);
                return;
            }
        }
        PathNode node;
        node.x = pressWorld_.x;
        node.y = pressWorld_.y;
        penNodes_.push_back(node);
        drag_ = DragMode::PenHandle;
        update();
        return;
    }
    case Tool::Rect:
    case Tool::RoundRect:
    case Tool::Ellipse:
    case Tool::Line: {
        drag_ = DragMode::ShapeCreate;
        controller_->beginEdit("Draw Shape");
        update();
        return;
    }
    case Tool::Subselect: {
        std::string layerId;
        Object hit;
        if (!hitTest(pressWorld_, layerId, hit)) return;
        Object* targetObject = controller_->findObject(layerId, hit.id);
        if (!targetObject || targetObject->type != ObjectType::Shape) {
            emit statusMessage(QStringLiteral("Subselect edits path nodes of shapes"));
            return;
        }
        double bestDist = 12.0;
        size_t bestPath = 0;
        size_t bestSub = 0;
        size_t bestNode = 0;
        bool found = false;
        for (size_t pi = 0; pi < targetObject->paths.size(); ++pi) {
            const auto& subpaths = targetObject->paths[pi].subpaths;
            for (size_t si = 0; si < subpaths.size(); ++si) {
                for (size_t ni = 0; ni < subpaths[si].nodes.size(); ++ni) {
                    const PathNode& node = subpaths[si].nodes[ni];
                    QPointF nodeView = worldToView(transformPoint(targetObject->transform, Point{node.x, node.y}));
                    double dist = QLineF(nodeView, pos).length();
                    if (dist < bestDist) {
                        bestDist = dist;
                        bestPath = pi;
                        bestSub = si;
                        bestNode = ni;
                        found = true;
                    }
                }
            }
        }
        if (!found) return;
        int li = layerIndexById(layerId);
        if (li >= 0) controller_->setActiveLayer(li);
        controller_->setSelection({{layerId, hit.id}});
        subLayerId_ = layerId;
        subObjectId_ = hit.id;
        subPathIndex_ = bestPath;
        subSubIndex_ = bestSub;
        subNodeIndex_ = bestNode;
        origTransform_ = targetObject->transform;
        transformLayerId_ = layerId;
        transformObjectId_ = hit.id;
        controller_->beginEdit("Edit Path", "stage.node");
        drag_ = DragMode::SubNode;
        update();
        return;
    }
    case Tool::Select:
    case Tool::Transform:
    default:
        break;
    }

    // ---- Select / Transform --------------------------------------------------
    // Transform handles for a single selected object.
    if (controller_->selection().size() == 1) {
        if (auto sel = displayedSelection()) {
            Object* targetObject = controller_->findObject(controller_->selection()[0].layerId,
                                                           controller_->selection()[0].objectId);
            if (targetObject && rotateHandleAt(pos, *sel)) {
                transformLayerId_ = controller_->selection()[0].layerId;
                transformObjectId_ = controller_->selection()[0].objectId;
                origTransform_ = targetObject->transform;
                startAngle_ = std::atan2(pressWorld_.y - origTransform_.y, pressWorld_.x - origTransform_.x);
                startRotation_ = origTransform_.rotation;
                drag_ = DragMode::Rotate;
                controller_->beginEdit("Rotate", "stage.rotate");
                return;
            }
            int handle = handleAt(pos, *sel);
            if (targetObject && handle >= 0) {
                transformLayerId_ = controller_->selection()[0].layerId;
                transformObjectId_ = controller_->selection()[0].objectId;
                origTransform_ = targetObject->transform;
                localBounds_ = geometry::localBounds(*sel, &controller_->project());
                handleIndex_ = handle;
                drag_ = DragMode::Scale;
                controller_->beginEdit("Resize", "stage.resize");
                return;
            }
        }
    }

    // Draggable guides.
    if (showGuides_ && !symbolTarget) {
        if (Scene* scene = controller_->scene()) {
            for (size_t i = 0; i < scene->guides.size(); ++i) {
                const Guide& guide = scene->guides[i];
                double delta = guide.vertical ? std::fabs(worldToView(Point{guide.position, 0.0}).x() - pos.x())
                                              : std::fabs(worldToView(Point{0.0, guide.position}).y() - pos.y());
                if (delta <= 5.0) {
                    guideIndex_ = static_cast<int>(i);
                    drag_ = DragMode::Guide;
                    controller_->beginEdit("Move Guide", "stage.guide");
                    return;
                }
            }
        }
    }

    // Object under the cursor.
    std::string hitLayer;
    Object hitObject;
    if (hitTest(pressWorld_, hitLayer, hitObject)) {
        int li = layerIndexById(hitLayer);
        if (li >= 0) controller_->setActiveLayer(li);
        SelectionItem item{hitLayer, hitObject.id};
        auto selection = controller_->selection();
        bool already = std::find(selection.begin(), selection.end(), item) != selection.end();
        if (event->modifiers() & Qt::ShiftModifier) {
            if (already) {
                selection.erase(std::remove(selection.begin(), selection.end(), item), selection.end());
                controller_->setSelection(selection);
                return;
            }
            selection.push_back(item);
            controller_->setSelection(selection);
        } else if (!already) {
            controller_->setSelection({item});
        }
        originals_.clear();
        for (const auto& selItem : controller_->selection()) {
            if (Object* object = controller_->findObject(selItem.layerId, selItem.objectId)) {
                originals_.push_back(OriginalTransform{selItem.layerId, selItem.objectId, object->transform});
            }
        }
        if (originals_.empty()) return;
        drag_ = DragMode::Move;
        controller_->beginEdit("Move", "stage.move");
        return;
    }

    if (!(event->modifiers() & Qt::ShiftModifier)) controller_->clearSelection();
    drag_ = DragMode::Marquee;
    update();
}

void StageView::mouseMoveEvent(QMouseEvent* event) {
    QPointF pos = event->position();
    currentView_ = pos;
    currentWorld_ = viewToWorld(pos);
    emit cursorMoved(currentWorld_.x, currentWorld_.y);

    switch (drag_) {
    case DragMode::Pan: {
        origin_ += pos - lastView_;
        update();
        break;
    }
    case DragMode::Marquee: {
        update();
        break;
    }
    case DragMode::Move: {
        double dx = currentWorld_.x - pressWorld_.x;
        double dy = currentWorld_.y - pressWorld_.y;
        if (snapToGrid_ && !originals_.empty()) {
            double nx = originals_.front().transform.x + dx;
            double ny = originals_.front().transform.y + dy;
            double sx = std::round(nx / gridSize_) * gridSize_;
            double sy = std::round(ny / gridSize_) * gridSize_;
            dx = sx - originals_.front().transform.x;
            dy = sy - originals_.front().transform.y;
        }
        for (const auto& original : originals_) {
            if (Object* object = controller_->findObject(original.layerId, original.objectId)) {
                object->transform.x = original.transform.x + dx;
                object->transform.y = original.transform.y + dy;
            }
        }
        dragMoved_ = true;
        controller_->notifyChanged();
        break;
    }
    case DragMode::Scale: {
        Object* object = controller_->findObject(transformLayerId_, transformObjectId_);
        if (!object) break;
        Point local = inverseTransformPoint(origTransform_, currentWorld_);
        Rect b = localBounds_;
        double hx = 0.0;
        double hy = 0.0;
        bool doX = false;
        bool doY = false;
        switch (handleIndex_) {
        case 0: hx = b.left(); hy = b.top(); doX = doY = true; break;
        case 1: hx = b.right(); hy = b.top(); doX = doY = true; break;
        case 2: hx = b.right(); hy = b.bottom(); doX = doY = true; break;
        case 3: hx = b.left(); hy = b.bottom(); doX = doY = true; break;
        case 4: hy = b.top(); doY = true; break;
        case 5: hx = b.right(); doX = true; break;
        case 6: hy = b.bottom(); doY = true; break;
        case 7: hx = b.left(); doX = true; break;
        default: break;
        }
        double sx = origTransform_.scaleX;
        double sy = origTransform_.scaleY;
        if (doX && std::fabs(hx) > 1e-6) sx = origTransform_.scaleX * (local.x / hx);
        if (doY && std::fabs(hy) > 1e-6) sy = origTransform_.scaleY * (local.y / hy);
        if (std::fabs(sx) < 0.01) sx = sx < 0.0 ? -0.01 : 0.01;
        if (std::fabs(sy) < 0.01) sy = sy < 0.0 ? -0.01 : 0.01;
        object->transform.scaleX = sx;
        object->transform.scaleY = sy;
        dragMoved_ = true;
        controller_->notifyChanged();
        break;
    }
    case DragMode::Rotate: {
        Object* object = controller_->findObject(transformLayerId_, transformObjectId_);
        if (!object) break;
        double angle = std::atan2(currentWorld_.y - origTransform_.y, currentWorld_.x - origTransform_.x);
        double rotation = startRotation_ + radToDeg(angle - startAngle_);
        if (event->modifiers() & Qt::ShiftModifier) rotation = std::round(rotation / 15.0) * 15.0;
        object->transform.rotation = rotation;
        dragMoved_ = true;
        controller_->notifyChanged();
        break;
    }
    case DragMode::ShapeCreate:
    case DragMode::Pencil:
    case DragMode::Brush:
        if (drag_ == DragMode::Pencil || drag_ == DragMode::Brush) {
            Point last = freehandPoints_.empty() ? pressWorld_ : freehandPoints_.back();
            if (last.distanceTo(currentWorld_) * zoom_ >= 2.0) {
                freehandPoints_.push_back(currentWorld_);
                update();
            }
        } else {
            update();
        }
        break;
    case DragMode::PenHandle: {
        if (!penNodes_.empty()) {
            PathNode& node = penNodes_.back();
            QPointF anchor = worldToView(Point{node.x, node.y});
            if (QLineF(anchor, pos).length() > 2.0) {
                node.outX = currentWorld_.x;
                node.outY = currentWorld_.y;
                node.inX = 2.0 * node.x - node.outX;
                node.inY = 2.0 * node.y - node.outY;
                node.hasOut = true;
                node.hasIn = true;
            }
            update();
        }
        break;
    }
    case DragMode::SubNode: {
        Object* object = controller_->findObject(transformLayerId_, transformObjectId_);
        if (!object || object->type != ObjectType::Shape) break;
        if (subPathIndex_ >= object->paths.size()) break;
        auto& subpaths = object->paths[subPathIndex_].subpaths;
        if (subSubIndex_ >= subpaths.size()) break;
        auto& nodes = subpaths[subSubIndex_].nodes;
        if (subNodeIndex_ >= nodes.size()) break;
        Point a = inverseTransformPoint(origTransform_, pressWorld_);
        Point b = inverseTransformPoint(origTransform_, currentWorld_);
        double dx = b.x - a.x;
        double dy = b.y - a.y;
        PathNode& node = nodes[subNodeIndex_];
        node.x += dx;
        node.y += dy;
        if (node.hasIn) { node.inX += dx; node.inY += dy; }
        if (node.hasOut) { node.outX += dx; node.outY += dy; }
        dragMoved_ = true;
        controller_->notifyChanged();
        break;
    }
    case DragMode::Eraser: {
        std::string layerId;
        Object hit;
        if (hitTest(currentWorld_, layerId, hit)) {
            eraseObject(layerId, hit.id);
        }
        break;
    }
    case DragMode::Guide: {
        if (Scene* scene = controller_->scene()) {
            if (guideIndex_ >= 0 && guideIndex_ < static_cast<int>(scene->guides.size())) {
                Guide& guide = scene->guides[static_cast<size_t>(guideIndex_)];
                if (guide.vertical) {
                    double x = currentWorld_.x;
                    if (snapToGrid_) x = std::round(x / gridSize_) * gridSize_;
                    guide.position = x;
                } else {
                    double y = currentWorld_.y;
                    if (snapToGrid_) y = std::round(y / gridSize_) * gridSize_;
                    guide.position = y;
                }
                update();
            }
        }
        break;
    }
    case DragMode::None:
    default:
        break;
    }
    lastView_ = pos;
}

void StageView::mouseReleaseEvent(QMouseEvent* event) {
    QPointF pos = event->position();
    currentView_ = pos;
    currentWorld_ = viewToWorld(pos);

    switch (drag_) {
    case DragMode::Pan:
        setCursor(tool_ == Tool::Hand ? Qt::OpenHandCursor : Qt::ArrowCursor);
        break;
    case DragMode::Marquee: {
        if (QLineF(pressView_, pos).length() >= 3.0) {
            QRectF viewRect = QRectF(pressView_, pos).normalized();
            Rect worldRect{viewToWorld(viewRect.topLeft()).x, viewToWorld(viewRect.topLeft()).y,
                           viewRect.width() / zoom_, viewRect.height() / zoom_};
            std::vector<SelectionItem> result =
                (event->modifiers() & Qt::ShiftModifier) ? controller_->selection() : std::vector<SelectionItem>{};
            for (const auto& hit : stageObjects()) {
                int li = layerIndexById(hit.layerId);
                if (li >= 0) {
                    const auto* layers = controller_->layers();
                    if (layers && (*layers)[static_cast<size_t>(li)].locked) continue;
                }
                Rect bounds = geometry::worldBounds(hit.object, &controller_->project());
                if (!bounds.isEmpty() && bounds.intersects(worldRect)) {
                    SelectionItem item{hit.layerId, hit.object.id};
                    if (std::find(result.begin(), result.end(), item) == result.end()) result.push_back(item);
                }
            }
            controller_->setSelection(result);
        }
        break;
    }
    case DragMode::Move:
    case DragMode::Scale:
    case DragMode::Rotate:
    case DragMode::SubNode:
        controller_->endEdit();
        break;
    case DragMode::ShapeCreate: {
        if (QLineF(pressView_, pos).length() < 3.0) {
            controller_->endEdit();
            break;
        }
        Rect rect = Rect{pressWorld_.x, pressWorld_.y, currentWorld_.x - pressWorld_.x,
                         currentWorld_.y - pressWorld_.y}
                        .normalized();
        FillStyle fill = currentFill(fillColor_);
        StrokeStyle stroke = currentStroke(strokeColor_, strokeWidth_);
        Object created;
        QString label;
        switch (tool_) {
        case Tool::Rect:
            created = factory::createRect(rect, fill, stroke, 0.0, "Rectangle");
            label = QStringLiteral("Rectangle added");
            break;
        case Tool::RoundRect:
            created = factory::createRect(rect, fill, stroke, cornerRadius_, "Rounded Rectangle");
            label = QStringLiteral("Rounded rectangle added");
            break;
        case Tool::Ellipse:
            created = factory::createEllipse(rect, fill, stroke, "Ellipse");
            label = QStringLiteral("Ellipse added");
            break;
        case Tool::Line: {
            StrokeStyle lineStroke = currentStroke(strokeColor_, strokeWidth_);
            created = factory::createLine(pressWorld_, currentWorld_, lineStroke, "Line");
            label = QStringLiteral("Line added");
            break;
        }
        default:
            break;
        }
        addCreatedObject(std::move(created), label);
        break;
    }
    case DragMode::Pencil:
    case DragMode::Brush: {
        if (freehandPoints_.size() >= 2) {
            FillStyle fill;
            fill.type = FillType::None;
            StrokeStyle stroke;
            stroke.enabled = true;
            stroke.cap = StrokeCap::Round;
            stroke.join = StrokeJoin::Round;
            if (drag_ == DragMode::Brush) {
                stroke.color = fillColor_;
                stroke.width = brushSize_;
                Object created = factory::createPencil(freehandPoints_, fill, stroke, "Brush");
                freehandPoints_.clear();
                addCreatedObject(std::move(created), QStringLiteral("Brush stroke added"));
            } else {
                stroke.color = strokeColor_;
                stroke.width = std::max(1.0, strokeWidth_);
                Object created = factory::createPencil(freehandPoints_, fill, stroke, "Pencil");
                freehandPoints_.clear();
                addCreatedObject(std::move(created), QStringLiteral("Pencil stroke added"));
            }
        } else {
            freehandPoints_.clear();
            controller_->endEdit();
        }
        break;
    }
    case DragMode::Eraser:
        controller_->endEdit();
        break;
    case DragMode::PenHandle:
        // Keep drawing the pen path; the next click adds another node.
        break;
    case DragMode::Guide: {
        const double ruler = showRulers_ ? kRulerSize : 0.0;
        Scene* scene = controller_->scene();
        bool remove = false;
        if (scene && guideIndex_ >= 0 && guideIndex_ < static_cast<int>(scene->guides.size())) {
            const Guide& guide = scene->guides[static_cast<size_t>(guideIndex_)];
            if (guide.vertical && pos.y() < ruler) remove = true;
            if (!guide.vertical && pos.x() < ruler) remove = true;
            if (remove) scene->guides.erase(scene->guides.begin() + guideIndex_);
        }
        guideIndex_ = -1;
        controller_->endEdit();
        break;
    }
    case DragMode::None:
    default:
        break;
    }
    drag_ = DragMode::None;
    update();
}

void StageView::mouseDoubleClickEvent(QMouseEvent* event) {
    if (tool_ == Tool::Pen && penActive_) {
        finishPen(false);
        return;
    }
    // Double-click with Select on an object: focus Properties via status hint (no-op here).
    QWidget::mouseDoubleClickEvent(event);
}

void StageView::wheelEvent(QWheelEvent* event) {
    int delta = event->angleDelta().y();
    if (delta == 0) {
        QWidget::wheelEvent(event);
        return;
    }
    QPointF pos = event->position();
    Point world = viewToWorld(pos);
    double factor = std::pow(1.0015, delta);
    zoom_ = std::clamp(zoom_ * factor, 0.05, 32.0);
    origin_ = pos - QPointF(world.x * zoom_, world.y * zoom_);
    emit statusMessage(QStringLiteral("Zoom: %1%").arg(zoom_ * 100.0, 0, 'f', 0));
    update();
    event->accept();
}

void StageView::keyPressEvent(QKeyEvent* event) {
    const bool ctrl = event->modifiers() & Qt::ControlModifier;
    const bool shift = event->modifiers() & Qt::ShiftModifier;
    switch (event->key()) {
    case Qt::Key_Delete:
    case Qt::Key_Backspace:
        deleteSelection();
        return;
    case Qt::Key_Escape:
        if (penActive_) {
            cancelPen();
        } else if (drag_ != DragMode::None) {
            drag_ = DragMode::None;
            update();
        } else if (subLayerId_.size()) {
            subLayerId_.clear();
            update();
        } else {
            controller_->clearSelection();
        }
        return;
    case Qt::Key_Return:
    case Qt::Key_Enter:
        if (penActive_) finishPen(false);
        return;
    case Qt::Key_Left:
    case Qt::Key_Right:
    case Qt::Key_Up:
    case Qt::Key_Down: {
        if (controller_->selection().empty()) break;
        double step = shift ? 10.0 : 1.0;
        double dx = event->key() == Qt::Key_Left ? -step : (event->key() == Qt::Key_Right ? step : 0.0);
        double dy = event->key() == Qt::Key_Up ? -step : (event->key() == Qt::Key_Down ? step : 0.0);
        controller_->beginEdit("Nudge", "stage.nudge");
        for (Object* object : controller_->selectedObjects()) {
            object->transform.x += dx;
            object->transform.y += dy;
        }
        controller_->endEdit();
        return;
    }
    default:
        break;
    }
    if (ctrl && event->key() == Qt::Key_C) { copySelection(); return; }
    if (ctrl && event->key() == Qt::Key_X) { cutSelection(); return; }
    if (ctrl && event->key() == Qt::Key_V) { pasteClipboard(); return; }
    if (ctrl && event->key() == Qt::Key_A) { selectAll(); return; }
    if (ctrl && event->key() == Qt::Key_G) {
        if (shift) ungroupSelection();
        else groupSelection();
        return;
    }
    if (ctrl && event->key() == Qt::Key_BracketRight) { bringForward(); return; }
    if (ctrl && event->key() == Qt::Key_BracketLeft) { sendBackward(); return; }
    if (ctrl && event->key() == Qt::Key_D) {
        copySelection();
        pasteClipboard();
        return;
    }
    QWidget::keyPressEvent(event);
}

void StageView::dragEnterEvent(QDragEnterEvent* event) {
    if (event->mimeData()->hasFormat("application/x-fbr-asset") || event->mimeData()->hasUrls()) {
        event->acceptProposedAction();
    }
}

void StageView::dropEvent(QDropEvent* event) {
    Point world = viewToWorld(event->position());
    if (event->mimeData()->hasFormat("application/x-fbr-asset")) {
        std::string assetId = event->mimeData()->data("application/x-fbr-asset").toStdString();
        const Asset* asset = findAsset(controller_->project(), assetId);
        if (!asset) return;
        if (asset->type != AssetType::Image) {
            emit statusMessage(QStringLiteral("Only image assets can be placed on the Stage"));
            return;
        }
        double w = asset->width > 0.0 ? asset->width : 100.0;
        double h = asset->height > 0.0 ? asset->height : 100.0;
        controller_->beginEdit("Place Image");
        Object object = factory::createBitmap(asset->id, w, h, world, asset->name);
        addCreatedObject(std::move(object), QStringLiteral("Image placed"));
        event->acceptProposedAction();
        return;
    }
    if (event->mimeData()->hasUrls()) {
        for (const QUrl& url : event->mimeData()->urls()) {
            if (!url.isLocalFile()) continue;
            std::string error;
            std::string id = controller_->importAsset(url.toLocalFile(), &error);
            if (id.empty()) {
                emit statusMessage(QString::fromStdString("Import failed: " + error));
                return;
            }
            const Asset* asset = findAsset(controller_->project(), id);
            if (!asset) return;
            if (asset->type != AssetType::Image) {
                emit statusMessage(QStringLiteral("Asset imported to the Library"));
                return;
            }
            double w = asset->width > 0.0 ? asset->width : 100.0;
            double h = asset->height > 0.0 ? asset->height : 100.0;
            controller_->beginEdit("Place Image");
            Object object = factory::createBitmap(asset->id, w, h, world, asset->name);
            addCreatedObject(std::move(object), QStringLiteral("Image imported and placed"));
        }
        event->acceptProposedAction();
    }
}

// ---- Edit operations -------------------------------------------------------------

void StageView::selectAll() {
    const auto* layers = controller_->layers();
    if (!layers) return;
    std::vector<SelectionItem> items;
    for (const auto& layer : *layers) {
        if (!layer.visible || layer.locked) continue;
        const FrameSpan* span = timeline::spanAt(layer, controller_->frame());
        if (!span) continue;
        for (const auto& object : span->objects) items.push_back(SelectionItem{layer.id, object.id});
    }
    controller_->setSelection(items);
}

void StageView::deleteSelection() {
    if (controller_->selection().empty()) return;
    auto selection = controller_->selection();
    controller_->beginEdit("Delete");
    auto* layers = controller_->layers();
    if (layers) {
        for (auto& layer : *layers) {
            FrameSpan* span = timeline::spanAt(layer, controller_->frame());
            if (!span) continue;
            std::erase_if(span->objects, [&](const Object& object) {
                return std::any_of(selection.begin(), selection.end(), [&](const SelectionItem& item) {
                    return item.layerId == layer.id && item.objectId == object.id;
                });
            });
        }
    }
    controller_->endEdit();
    controller_->clearSelection();
}

void StageView::copySelection() {
    clipboard_.clear();
    for (Object* object : controller_->selectedObjects()) clipboard_.push_back(*object);
    if (!clipboard_.empty()) emit statusMessage(QStringLiteral("Copied %1 object(s)").arg(clipboard_.size()));
}

void StageView::cutSelection() {
    copySelection();
    deleteSelection();
}

void StageView::pasteClipboard() {
    if (clipboard_.empty()) return;
    controller_->beginEdit("Paste");
    Layer* layer = ensureActiveLayer();
    FrameSpan* span = layer ? controller_->editableSpan(*layer) : nullptr;
    if (!layer || !span) {
        controller_->endEdit();
        return;
    }
    std::vector<SelectionItem> items;
    for (const Object& source : clipboard_) {
        Object copy = source;
        copy.id = ids::generate("obj");
        copy.transform.x += 10.0;
        copy.transform.y += 10.0;
        items.push_back(SelectionItem{layer->id, copy.id});
        span->objects.push_back(std::move(copy));
    }
    controller_->endEdit();
    controller_->setSelection(items);
    emit statusMessage(QStringLiteral("Pasted %1 object(s)").arg(items.size()));
}

void StageView::groupSelection() {
    Layer* layer = controller_->activeLayer();
    if (!layer) return;
    FrameSpan* span = controller_->editableSpan(*layer);
    if (!span) return;
    auto selection = controller_->selection();
    std::vector<size_t> indices;
    for (size_t i = 0; i < span->objects.size(); ++i) {
        const Object& object = span->objects[i];
        if (std::any_of(selection.begin(), selection.end(), [&](const SelectionItem& item) {
                return item.layerId == layer->id && item.objectId == object.id;
            })) {
            indices.push_back(i);
        }
    }
    if (indices.size() < 2) {
        emit statusMessage(QStringLiteral("Select at least two objects on the active layer to group"));
        return;
    }
    controller_->beginEdit("Group");
    Point centroid{0.0, 0.0};
    for (size_t index : indices) {
        Rect bounds = geometry::worldBounds(span->objects[index], &controller_->project());
        Point c = bounds.center();
        centroid.x += c.x;
        centroid.y += c.y;
    }
    centroid.x /= static_cast<double>(indices.size());
    centroid.y /= static_cast<double>(indices.size());

    std::vector<Object> children;
    for (size_t index : indices) {
        Object child = span->objects[index];
        child.transform.x -= centroid.x;
        child.transform.y -= centroid.y;
        children.push_back(std::move(child));
    }
    Object group = factory::createGroup(std::move(children), "Group");
    group.transform.x = centroid.x;
    group.transform.y = centroid.y;
    // Remove originals from the end so indices stay valid.
    for (auto it = indices.rbegin(); it != indices.rend(); ++it) span->objects.erase(span->objects.begin() + *it);
    span->objects.push_back(group);
    std::string groupId = group.id;
    std::string layerId = layer->id;
    controller_->endEdit();
    controller_->setSelection({{layerId, groupId}});
    emit statusMessage(QStringLiteral("Grouped %1 objects").arg(indices.size()));
}

void StageView::ungroupSelection() {
    if (controller_->selection().size() != 1) return;
    Layer* layer = controller_->activeLayer();
    if (!layer) return;
    FrameSpan* span = controller_->editableSpan(*layer);
    if (!span) return;
    auto selection = controller_->selection();
    for (size_t i = 0; i < span->objects.size(); ++i) {
        if (span->objects[i].id != selection[0].objectId) continue;
        if (span->objects[i].type != ObjectType::Group) {
            emit statusMessage(QStringLiteral("Select a group to ungroup"));
            return;
        }
        controller_->beginEdit("Ungroup");
        std::vector<Object> flattened;
        geometry::flattenGroup(span->objects[i], flattened);
        span->objects.erase(span->objects.begin() + static_cast<std::ptrdiff_t>(i));
        std::vector<SelectionItem> items;
        size_t insertAt = i;
        for (size_t k = 0; k < flattened.size(); ++k) {
            items.push_back(SelectionItem{layer->id, flattened[k].id});
            span->objects.insert(span->objects.begin() + static_cast<std::ptrdiff_t>(insertAt + k), flattened[k]);
        }
        controller_->endEdit();
        controller_->setSelection(items);
        emit statusMessage(QStringLiteral("Ungrouped into %1 objects").arg(flattened.size()));
        return;
    }
}

void StageView::bringForward() {
    if (controller_->selection().empty()) return;
    Layer* layer = controller_->activeLayer();
    if (!layer) return;
    FrameSpan* span = controller_->editableSpan(*layer);
    if (!span) return;
    auto selection = controller_->selection();
    auto isSelected = [&](const Object& object) {
        return std::any_of(selection.begin(), selection.end(), [&](const SelectionItem& item) {
            return item.layerId == layer->id && item.objectId == object.id;
        });
    };
    controller_->beginEdit("Bring Forward");
    for (size_t i = span->objects.size(); i-- > 1;) {
        if (isSelected(span->objects[i]) && !isSelected(span->objects[i - 1])) {
            std::swap(span->objects[i], span->objects[i - 1]);
        }
    }
    controller_->endEdit();
}

void StageView::sendBackward() {
    if (controller_->selection().empty()) return;
    Layer* layer = controller_->activeLayer();
    if (!layer) return;
    FrameSpan* span = controller_->editableSpan(*layer);
    if (!span) return;
    auto selection = controller_->selection();
    auto isSelected = [&](const Object& object) {
        return std::any_of(selection.begin(), selection.end(), [&](const SelectionItem& item) {
            return item.layerId == layer->id && item.objectId == object.id;
        });
    };
    controller_->beginEdit("Send Backward");
    for (size_t i = 0; i + 1 < span->objects.size(); ++i) {
        if (isSelected(span->objects[i]) && !isSelected(span->objects[i + 1])) {
            std::swap(span->objects[i], span->objects[i + 1]);
        }
    }
    controller_->endEdit();
}

Rect StageView::selectionWorldBounds() const {
    Rect result;
    bool any = false;
    for (const auto& item : controller_->selection()) {
        const Object* object = const_cast<DocumentController*>(controller_)->findObject(item.layerId, item.objectId);
        if (!object) continue;
        Rect bounds = geometry::worldBounds(*object, &controller_->project());
        result = any ? result.united(bounds) : bounds;
        any = true;
    }
    return result;
}

void StageView::alignSelection(int mode) {
    std::vector<Object*> objects = controller_->selectedObjects();
    if (objects.size() < 2) return;
    Rect unionBounds;
    std::vector<Rect> bounds;
    bool any = false;
    for (Object* object : objects) {
        Rect b = geometry::worldBounds(*object, &controller_->project());
        bounds.push_back(b);
        unionBounds = any ? unionBounds.united(b) : b;
        any = true;
    }
    controller_->beginEdit("Align");
    for (size_t i = 0; i < objects.size(); ++i) {
        double dx = 0.0;
        double dy = 0.0;
        switch (mode) {
        case 0: dx = unionBounds.left() - bounds[i].left(); break;
        case 1: dx = unionBounds.center().x - bounds[i].center().x; break;
        case 2: dx = unionBounds.right() - bounds[i].right(); break;
        case 3: dy = unionBounds.top() - bounds[i].top(); break;
        case 4: dy = unionBounds.center().y - bounds[i].center().y; break;
        case 5: dy = unionBounds.bottom() - bounds[i].bottom(); break;
        default: break;
        }
        objects[i]->transform.x += dx;
        objects[i]->transform.y += dy;
    }
    controller_->endEdit();
}

} // namespace fbr::studio
