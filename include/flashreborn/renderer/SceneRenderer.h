#pragma once

#include "flashreborn/document/Document.h"
#include "flashreborn/renderer/Canvas.h"

#include <functional>

namespace fbr::render {

struct RenderOptions {
    double opacity = 1.0;
    bool drawBackground = true;
};

// Walks a project's scenes and symbols and draws them through a Canvas.
// It owns no framework types, so the same code runs in Studio, tests, and tools.
class SceneRenderer {
public:
    SceneRenderer(const Project& project, Canvas& canvas);

    // Maps a project asset id to a Canvas image id (0 when the asset is unavailable).
    std::function<int(const std::string& assetId)> imageProvider;

    void drawScene(const Scene& scene, int frame, const RenderOptions& options = {});
    // Draws symbol content with its stage bounds centered on the current origin.
    void drawSymbol(const Symbol& symbol, int frame, double opacity = 1.0);

private:
    const Project& project_;
    Canvas& canvas_;

    void drawLayer(const Layer& layer, int frame, double alpha, int depth);
    void drawObject(const Object& object, int frame, double alpha, int depth);
    void drawShape(const Object& object);
    void drawPlaceholder(const Rect& localRect);
    void drawSymbolInternal(const Symbol& symbol, int frame, double alpha, int depth);
};

} // namespace fbr::render
