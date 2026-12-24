#include "QtCanvas.h"

#include <QBrush>
#include <QColor>
#include <QFontMetricsF>
#include <QLinearGradient>
#include <QPen>
#include <QRadialGradient>
#include <QTransform>

#include <algorithm>
#include <cmath>

namespace fbr::render {

namespace {

QColor toQColor(const Color& c) {
    return QColor::fromRgbF(static_cast<float>(clampValue(c.r, 0.0, 1.0)),
                            static_cast<float>(clampValue(c.g, 0.0, 1.0)),
                            static_cast<float>(clampValue(c.b, 0.0, 1.0)),
                            static_cast<float>(clampValue(c.a, 0.0, 1.0)));
}

Qt::PenCapStyle toCap(StrokeCap cap) {
    switch (cap) {
    case StrokeCap::Butt: return Qt::FlatCap;
    case StrokeCap::Round: return Qt::RoundCap;
    case StrokeCap::Square: return Qt::SquareCap;
    }
    return Qt::RoundCap;
}

Qt::PenJoinStyle toJoin(StrokeJoin join) {
    switch (join) {
    case StrokeJoin::Miter: return Qt::MiterJoin;
    case StrokeJoin::Round: return Qt::RoundJoin;
    case StrokeJoin::Bevel: return Qt::BevelJoin;
    }
    return Qt::RoundJoin;
}

} // namespace

QtCanvas::QtCanvas(QPainter& painter) : painter_(painter) {}

int QtCanvas::registerImage(const QImage& image) {
    int id = nextImageId_++;
    images_[id] = image;
    return id;
}

void QtCanvas::clearImages() { images_.clear(); }

void QtCanvas::save() { painter_.save(); }

void QtCanvas::restore() { painter_.restore(); }

void QtCanvas::translate(double x, double y) { painter_.translate(x, y); }

void QtCanvas::rotateDegrees(double degrees) { painter_.rotate(degrees); }

void QtCanvas::scale(double sx, double sy) { painter_.scale(sx, sy); }

void QtCanvas::setTransform(double a, double b, double c, double d, double e, double f) {
    painter_.setTransform(QTransform(a, b, c, d, e, f), true);
}

void QtCanvas::setOpacity(double alpha) {
    painter_.setOpacity(clampValue(alpha, 0.0, 1.0));
}

void QtCanvas::clipRect(double x, double y, double width, double height) {
    painter_.setClipRect(QRectF(x, y, width, height), Qt::IntersectClip);
}

void QtCanvas::beginPath() { path_ = QPainterPath(); }

void QtCanvas::moveTo(double x, double y) { path_.moveTo(x, y); }

void QtCanvas::lineTo(double x, double y) { path_.lineTo(x, y); }

void QtCanvas::cubicTo(double c1x, double c1y, double c2x, double c2y, double x, double y) {
    path_.cubicTo(c1x, c1y, c2x, c2y, x, y);
}

void QtCanvas::closePath() { path_.closeSubpath(); }

void QtCanvas::fillPath(const FillStyle& fill, const Rect& bounds) {
    if (fill.type == FillType::None) return;
    QBrush brush;
    if (fill.type == FillType::Solid) {
        brush = QBrush(toQColor(fill.color));
    } else {
        QColor c1 = toQColor(fill.color);
        QColor c2 = toQColor(fill.color2);
        Point center = bounds.center();
        if (fill.type == FillType::LinearGradient) {
            double rad = degToRad(fill.angle);
            double dx = std::cos(rad);
            double dy = std::sin(rad);
            double half = 0.5 * (std::abs(dx) * bounds.width + std::abs(dy) * bounds.height);
            QLinearGradient gradient(center.x - dx * half, center.y - dy * half, center.x + dx * half,
                                     center.y + dy * half);
            gradient.setColorAt(0.0, c1);
            gradient.setColorAt(1.0, c2);
            brush = QBrush(gradient);
        } else {
            double radius = std::max(1.0, 0.5 * std::max(bounds.width, bounds.height));
            QRadialGradient gradient(center.x, center.y, radius);
            gradient.setColorAt(0.0, c1);
            gradient.setColorAt(1.0, c2);
            brush = QBrush(gradient);
        }
    }
    painter_.setPen(Qt::NoPen);
    painter_.setBrush(brush);
    painter_.drawPath(path_);
}

void QtCanvas::strokePath(const StrokeStyle& stroke) {
    if (!stroke.enabled || stroke.width <= 0.0) return;
    QPen pen(toQColor(stroke.color), stroke.width, Qt::SolidLine, toCap(stroke.cap), toJoin(stroke.join));
    painter_.setPen(pen);
    painter_.setBrush(Qt::NoBrush);
    painter_.drawPath(path_);
}

void QtCanvas::drawText(const TextStyle& style, const Rect& box) {
    painter_.save();
    QFont font(QString::fromStdString(style.fontFamily.empty() ? std::string("DejaVu Sans") : style.fontFamily));
    font.setPixelSize(std::max(1, static_cast<int>(std::lround(style.fontSize))));
    font.setBold(style.bold);
    font.setItalic(style.italic);
    if (style.letterSpacing != 0.0) {
        font.setLetterSpacing(QFont::AbsoluteSpacing, style.letterSpacing);
    }
    painter_.setFont(font);
    painter_.setPen(toQColor(style.color));
    int flags = Qt::TextWordWrap | Qt::AlignTop;
    switch (style.align) {
    case TextAlign::Left: flags |= Qt::AlignLeft; break;
    case TextAlign::Center: flags |= Qt::AlignHCenter; break;
    case TextAlign::Right: flags |= Qt::AlignRight; break;
    }
    painter_.drawText(QRectF(box.x, box.y, box.width, box.height), flags, QString::fromStdString(style.content));
    painter_.restore();
}

void QtCanvas::drawImage(int imageId, double x, double y, double width, double height) {
    auto it = images_.find(imageId);
    if (it == images_.end() || it->second.isNull()) return;
    painter_.drawImage(QRectF(x, y, width, height), it->second);
}

bool QtCanvas::hasImage(int imageId) const { return images_.find(imageId) != images_.end(); }

} // namespace fbr::render
