#pragma once

#include <cmath>
#include <string>
#include <algorithm>

namespace fbr {

constexpr double kPi = 3.14159265358979323846;

inline double degToRad(double degrees) { return degrees * kPi / 180.0; }
inline double radToDeg(double radians) { return radians * 180.0 / kPi; }
inline double clampValue(double value, double low, double high) {
    return value < low ? low : (value > high ? high : value);
}
inline double lerp(double a, double b, double t) { return a + (b - a) * t; }

// Interpolates angles along the shortest arc.
inline double lerpAngle(double a, double b, double t) {
    if (t <= 0.0) return a;
    if (t >= 1.0) return b;
    double delta = std::fmod(b - a + 540.0, 360.0) - 180.0;
    double result = a + delta * t;
    if (result > 180.0) result = std::fmod(result + 180.0, 360.0) - 180.0;
    return result;
}

struct Color {
    double r = 0.0;
    double g = 0.0;
    double b = 0.0;
    double a = 1.0;

    static Color fromRGBA8(int r8, int g8, int b8, int a8 = 255);
    static Color fromHex(const std::string& hex);
    static Color fromHex(const std::string& hex, const Color& fallback);
    std::string toHex() const;
    Color withAlpha(double alpha) const { return Color{r, g, b, alpha}; }
    Color scaled(double factor) const {
        return Color{clampValue(r * factor, 0.0, 1.0), clampValue(g * factor, 0.0, 1.0),
                     clampValue(b * factor, 0.0, 1.0), a};
    }

    bool operator==(const Color& other) const {
        return r == other.r && g == other.g && b == other.b && a == other.a;
    }
    bool operator!=(const Color& other) const { return !(*this == other); }
};

inline Color lerpColor(const Color& a, const Color& b, double t) {
    return Color{lerp(a.r, b.r, t), lerp(a.g, b.g, t), lerp(a.b, b.b, t), lerp(a.a, b.a, t)};
}

struct Point {
    double x = 0.0;
    double y = 0.0;

    Point operator+(const Point& o) const { return {x + o.x, y + o.y}; }
    Point operator-(const Point& o) const { return {x - o.x, y - o.y}; }
    Point operator*(double s) const { return {x * s, y * s}; }
    Point operator/(double s) const { return {x / s, y / s}; }
    double length() const { return std::sqrt(x * x + y * y); }
    double distanceTo(const Point& o) const { return (*this - o).length(); }
};

struct Size {
    double width = 0.0;
    double height = 0.0;
};

struct Rect {
    double x = 0.0;
    double y = 0.0;
    double width = 0.0;
    double height = 0.0;

    static Rect fromCenter(const Point& center, double width, double height) {
        return {center.x - width / 2.0, center.y - height / 2.0, width, height};
    }
    double left() const { return x; }
    double top() const { return y; }
    double right() const { return x + width; }
    double bottom() const { return y + height; }
    Point center() const { return {x + width / 2.0, y + height / 2.0}; }
    bool isEmpty() const { return width <= 0.0 || height <= 0.0; }
    bool contains(const Point& p) const {
        return p.x >= x && p.x <= x + width && p.y >= y && p.y <= y + height;
    }
    bool intersects(const Rect& o) const {
        return left() <= o.right() && right() >= o.left() && top() <= o.bottom() && bottom() >= o.top();
    }
    Rect united(const Rect& o) const {
        if (isEmpty()) return o;
        if (o.isEmpty()) return *this;
        double l = std::min(left(), o.left());
        double t = std::min(top(), o.top());
        double r = std::max(right(), o.right());
        double b = std::max(bottom(), o.bottom());
        return {l, t, r - l, b - t};
    }
    Rect expanded(double amount) const {
        return {x - amount, y - amount, width + 2.0 * amount, height + 2.0 * amount};
    }
    Rect normalized() const {
        Rect r = *this;
        if (r.width < 0) { r.x += r.width; r.width = -r.width; }
        if (r.height < 0) { r.y += r.height; r.height = -r.height; }
        return r;
    }
};

struct Transform {
    double x = 0.0;
    double y = 0.0;
    double rotation = 0.0; // degrees, clockwise on screen
    double scaleX = 1.0;
    double scaleY = 1.0;
    double alpha = 1.0;

    bool operator==(const Transform& o) const {
        return x == o.x && y == o.y && rotation == o.rotation && scaleX == o.scaleX &&
               scaleY == o.scaleY && alpha == o.alpha;
    }
};

inline Point transformPoint(const Transform& t, const Point& local) {
    double sx = local.x * t.scaleX;
    double sy = local.y * t.scaleY;
    double rad = degToRad(t.rotation);
    double c = std::cos(rad);
    double s = std::sin(rad);
    return {t.x + sx * c - sy * s, t.y + sx * s + sy * c};
}

inline Point inverseTransformPoint(const Transform& t, const Point& world) {
    double dx = world.x - t.x;
    double dy = world.y - t.y;
    double rad = degToRad(-t.rotation);
    double c = std::cos(rad);
    double s = std::sin(rad);
    double rx = dx * c - dy * s;
    double ry = dx * s + dy * c;
    return {t.scaleX != 0.0 ? rx / t.scaleX : 0.0, t.scaleY != 0.0 ? ry / t.scaleY : 0.0};
}

// Parent transform applied after the child's own transform.
inline Transform composeTransform(const Transform& parent, const Transform& child) {
    Transform out;
    out.x = parent.x + child.x * parent.scaleX * std::cos(degToRad(parent.rotation)) -
            child.y * parent.scaleY * std::sin(degToRad(parent.rotation));
    out.y = parent.y + child.x * parent.scaleX * std::sin(degToRad(parent.rotation)) +
            child.y * parent.scaleY * std::cos(degToRad(parent.rotation));
    out.rotation = parent.rotation + child.rotation;
    out.scaleX = parent.scaleX * child.scaleX;
    out.scaleY = parent.scaleY * child.scaleY;
    out.alpha = parent.alpha * child.alpha;
    return out;
}

} // namespace fbr
