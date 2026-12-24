#pragma once

#include "flashreborn/renderer/Canvas.h"

#include <QFont>
#include <QImage>
#include <QPainter>
#include <QPainterPath>

#include <map>

namespace fbr::render {

// QPainter implementation of the Canvas interface. Qt types never leak into the
// document model or the scene renderer.
class QtCanvas : public Canvas {
public:
    explicit QtCanvas(QPainter& painter);

    // Copies an image into the canvas registry and returns its id (existing ids are kept).
    int registerImage(const QImage& image);
    void clearImages();

    void save() override;
    void restore() override;
    void translate(double x, double y) override;
    void rotateDegrees(double degrees) override;
    void scale(double sx, double sy) override;
    void setTransform(double a, double b, double c, double d, double e, double f) override;
    void setOpacity(double alpha) override;
    void clipRect(double x, double y, double width, double height) override;

    void beginPath() override;
    void moveTo(double x, double y) override;
    void lineTo(double x, double y) override;
    void cubicTo(double c1x, double c1y, double c2x, double c2y, double x, double y) override;
    void closePath() override;

    void fillPath(const FillStyle& fill, const Rect& bounds) override;
    void strokePath(const StrokeStyle& stroke) override;
    void drawText(const TextStyle& style, const Rect& box) override;
    void drawImage(int imageId, double x, double y, double width, double height) override;
    bool hasImage(int imageId) const override;

private:
    QPainter& painter_;
    QPainterPath path_;
    std::map<int, QImage> images_;
    int nextImageId_ = 1;
};

} // namespace fbr::render
