#include "flashreborn/renderer/SceneRenderer.h"

#include "flashreborn/animation/TimelineEval.h"
#include "flashreborn/document/Geometry.h"
#include "flashreborn/document/TimelineOps.h"

#include <algorithm>

namespace fbr::render {

namespace {
constexpr int kMaxRenderDepth = 16;

double objectWidth(const Object& object) { return object.width > 0.0 ? object.width : 100.0; }
double objectHeight(const Object& object) { return object.height > 0.0 ? object.height : 100.0; }
} // namespace

SceneRenderer::SceneRenderer(const Project& project, Canvas& canvas) : project_(project), canvas_(canvas) {}

void SceneRenderer::drawScene(const Scene& scene, int frame, const RenderOptions& options) {
    canvas_.save();
    canvas_.clipRect(0.0, 0.0, scene.width, scene.height);
    if (options.drawBackground) {
        canvas_.beginPath();
        canvas_.moveTo(0.0, 0.0);
        canvas_.lineTo(scene.width, 0.0);
        canvas_.lineTo(scene.width, scene.height);
        canvas_.lineTo(0.0, scene.height);
        canvas_.closePath();
        FillStyle background;
        background.type = FillType::Solid;
        background.color = scene.background;
        canvas_.fillPath(background, Rect{0.0, 0.0, scene.width, scene.height});
    }
    // layers[0] is the top layer, so draw from the end of the list to the front.
    for (auto it = scene.layers.rbegin(); it != scene.layers.rend(); ++it) {
        if (!it->visible) continue;
        drawLayer(*it, frame, options.opacity, 0);
    }
    canvas_.restore();
}

void SceneRenderer::drawSymbol(const Symbol& symbol, int frame, double opacity) {
    drawSymbolInternal(symbol, frame, opacity, 0);
}

void SceneRenderer::drawSymbolInternal(const Symbol& symbol, int frame, double alpha, int depth) {
    if (depth > kMaxRenderDepth) return;
    int total = timeline::totalFrames(symbol.layers);
    int f = 0;
    if (total > 0) {
        if (symbol.type == SymbolType::MovieClip) {
            f = ((frame % total) + total) % total;
        } else {
            f = std::clamp(frame, 0, total - 1);
        }
    }
    for (auto it = symbol.layers.rbegin(); it != symbol.layers.rend(); ++it) {
        if (!it->visible) continue;
        drawLayer(*it, f, alpha, depth);
    }
}

void SceneRenderer::drawLayer(const Layer& layer, int frame, double alpha, int depth) {
    std::vector<Object> objects = animation::layerObjectsAt(layer, frame);
    for (const auto& object : objects) {
        drawObject(object, frame, alpha, depth);
    }
}

void SceneRenderer::drawObject(const Object& object, int frame, double alpha, int depth) {
    if (depth > kMaxRenderDepth) return;
    double effectiveAlpha = clampValue(alpha * object.transform.alpha, 0.0, 1.0);
    canvas_.save();
    canvas_.translate(object.transform.x, object.transform.y);
    canvas_.rotateDegrees(object.transform.rotation);
    canvas_.scale(object.transform.scaleX, object.transform.scaleY);
    canvas_.setOpacity(effectiveAlpha);

    switch (object.type) {
    case ObjectType::Shape:
        drawShape(object);
        break;
    case ObjectType::Text: {
        Rect box = Rect::fromCenter({0.0, 0.0}, std::max(1.0, object.text.boxWidth), std::max(1.0, object.text.boxHeight));
        canvas_.drawText(object.text, box);
        break;
    }
    case ObjectType::Bitmap: {
        double w = objectWidth(object);
        double h = objectHeight(object);
        int imageId = imageProvider ? imageProvider(object.assetId) : 0;
        if (imageId > 0 && canvas_.hasImage(imageId)) {
            canvas_.drawImage(imageId, -w * 0.5, -h * 0.5, w, h);
        } else {
            drawPlaceholder(Rect::fromCenter({0.0, 0.0}, w, h));
        }
        break;
    }
    case ObjectType::Instance: {
        const Symbol* symbol = findSymbol(project_, object.symbolId);
        if (!symbol) {
            drawPlaceholder(Rect::fromCenter({0.0, 0.0}, objectWidth(object), objectHeight(object)));
            break;
        }
        Rect sb = geometry::symbolBounds(*symbol, &project_, depth + 1);
        Point center = sb.center();
        canvas_.translate(-center.x, -center.y);
        drawSymbolInternal(*symbol, frame, effectiveAlpha, depth + 1);
        break;
    }
    case ObjectType::Group:
        for (const auto& child : object.children) {
            drawObject(child, frame, effectiveAlpha, depth + 1);
        }
        break;
    }
    canvas_.restore();
}

void SceneRenderer::drawShape(const Object& object) {
    Rect bounds = geometry::localBounds(object, &project_);
    for (const auto& path : object.paths) {
        canvas_.beginPath();
        for (const auto& sub : path.subpaths) {
            if (sub.nodes.empty()) continue;
            canvas_.moveTo(sub.nodes[0].x, sub.nodes[0].y);
            const std::size_t n = sub.nodes.size();
            const std::size_t segments = sub.closed ? n : n - 1;
            for (std::size_t i = 0; i < segments; ++i) {
                const PathNode& a = sub.nodes[i];
                const PathNode& b = sub.nodes[(i + 1) % n];
                if (a.hasOut || b.hasIn) {
                    double c1x = a.hasOut ? a.outX : a.x;
                    double c1y = a.hasOut ? a.outY : a.y;
                    double c2x = b.hasIn ? b.inX : b.x;
                    double c2y = b.hasIn ? b.inY : b.y;
                    canvas_.cubicTo(c1x, c1y, c2x, c2y, b.x, b.y);
                } else {
                    canvas_.lineTo(b.x, b.y);
                }
            }
            if (sub.closed) {
                canvas_.closePath();
            }
        }
        if (object.fill.type != FillType::None) {
            canvas_.fillPath(object.fill, bounds);
        }
        if (object.stroke.enabled && object.stroke.width > 0.0) {
            canvas_.strokePath(object.stroke);
        }
    }
}

void SceneRenderer::drawPlaceholder(const Rect& localRect) {
    canvas_.save();
    FillStyle fill;
    fill.type = FillType::Solid;
    fill.color = Color::fromHex("#6b2a2a");
    fill.color.a = 0.55;
    StrokeStyle stroke;
    stroke.enabled = true;
    stroke.color = Color::fromHex("#e06a6a");
    stroke.width = 1.0;
    canvas_.beginPath();
    canvas_.moveTo(localRect.left(), localRect.top());
    canvas_.lineTo(localRect.right(), localRect.top());
    canvas_.lineTo(localRect.right(), localRect.bottom());
    canvas_.lineTo(localRect.left(), localRect.bottom());
    canvas_.closePath();
    canvas_.fillPath(fill, localRect);
    canvas_.strokePath(stroke);
    canvas_.restore();
}

} // namespace fbr::render
