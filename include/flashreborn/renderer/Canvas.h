#pragma once

#include "flashreborn/document/Document.h"

namespace fbr::render {

// Backend-neutral drawing surface. Coordinates are in the current user space, with
// y pointing down and positive rotation turning clockwise. The QPainter backend lives
// in src/renderer/QtCanvas. A future GPU backend only has to implement this interface.
class Canvas {
public:
    virtual ~Canvas() = default;

    virtual void save() = 0;
    virtual void restore() = 0;
    virtual void translate(double x, double y) = 0;
    virtual void rotateDegrees(double degrees) = 0;
    virtual void scale(double sx, double sy) = 0;
    // Multiplies the current transform by the matrix [a c e; b d f; 0 0 1].
    virtual void setTransform(double a, double b, double c, double d, double e, double f) = 0;

    // Absolute opacity for the current save state (0..1).
    virtual void setOpacity(double alpha) = 0;
    // Intersects the current clip with the given rectangle.
    virtual void clipRect(double x, double y, double width, double height) = 0;

    virtual void beginPath() = 0;
    virtual void moveTo(double x, double y) = 0;
    virtual void lineTo(double x, double y) = 0;
    virtual void cubicTo(double c1x, double c1y, double c2x, double c2y, double x, double y) = 0;
    virtual void closePath() = 0;

    virtual void fillPath(const FillStyle& fill, const Rect& bounds) = 0;
    virtual void strokePath(const StrokeStyle& stroke) = 0;

    // Draws text inside the given box in the current user space.
    virtual void drawText(const TextStyle& style, const Rect& box) = 0;

    // Draws an image registered with the backend. (x, y) is the top-left corner.
    virtual void drawImage(int imageId, double x, double y, double width, double height) = 0;
    virtual bool hasImage(int imageId) const = 0;
};

} // namespace fbr::render
