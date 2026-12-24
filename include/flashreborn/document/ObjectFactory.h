#pragma once

#include "flashreborn/document/Document.h"

#include <string>
#include <vector>

namespace fbr::factory {

// Bounding box of path geometry (anchors and handles), optionally expanded by a stroke.
Rect pathBounds(const std::vector<VectorPath>& paths, double strokeWidth = 0.0);

// Creates a shape object and normalizes its geometry so local (0,0) is near its center.
Object createShape(const std::vector<VectorPath>& paths, const FillStyle& fill, const StrokeStyle& stroke,
                   const std::string& name = "Shape");
Object createRect(const Rect& rect, const FillStyle& fill, const StrokeStyle& stroke, double cornerRadius = 0.0,
                  const std::string& name = "Rectangle");
Object createEllipse(const Rect& rect, const FillStyle& fill, const StrokeStyle& stroke,
                     const std::string& name = "Ellipse");
Object createLine(const Point& a, const Point& b, const StrokeStyle& stroke, const std::string& name = "Line");
Object createPencil(const std::vector<Point>& points, const FillStyle& fill, const StrokeStyle& stroke,
                    const std::string& name = "Pencil");
Object createText(const Point& center, const std::string& content = "Text", const std::string& name = "Text");
Object createBitmap(const std::string& assetId, double width, double height, const Point& center,
                    const std::string& name = "Image");
Object createInstance(const std::string& symbolId, double width, double height, const Point& center,
                      const std::string& name = "Instance");
Object createGroup(std::vector<Object> children, const std::string& name = "Group");

// Moves path coordinates so the geometry is centered around local (0,0). The old center is
// added to transform.x/y, so the object does not move on the Stage.
void normalizeShape(Object& shape);

} // namespace fbr::factory
