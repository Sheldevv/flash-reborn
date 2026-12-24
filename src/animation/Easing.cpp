#include "flashreborn/animation/Easing.h"

#include <algorithm>
#include <cmath>

namespace fbr::animation {

namespace {

double bezierComponent(double a, double b, double t) {
    // Cubic bezier with endpoints 0 and 1: B(t) = 3(1-t)^2 t a + 3(1-t) t^2 b + t^3
    double u = 1.0 - t;
    return 3.0 * u * u * t * a + 3.0 * u * t * t * b + t * t * t;
}

double bezierSlope(double a, double b, double t) {
    double u = 1.0 - t;
    return 3.0 * u * u * a + 6.0 * u * t * (b - a) + 3.0 * t * t * (1.0 - b);
}

} // namespace

EasingCurve easingCurve(const Tween& tween) {
    switch (tween.easing) {
    case EasingType::Linear: return {0.0, 0.0, 1.0, 1.0};
    case EasingType::EaseIn: return {0.42, 0.0, 1.0, 1.0};
    case EasingType::EaseOut: return {0.0, 0.0, 0.58, 1.0};
    case EasingType::EaseInOut: return {0.42, 0.0, 0.58, 1.0};
    case EasingType::Custom:
        return {clampValue(tween.x1, 0.0, 1.0), tween.y1, clampValue(tween.x2, 0.0, 1.0), tween.y2};
    }
    return {0.0, 0.0, 1.0, 1.0};
}

double cubicBezierY(double x1, double y1, double x2, double y2, double x) {
    if (x <= 0.0) return 0.0;
    if (x >= 1.0) return 1.0;
    // Newton-Raphson on x(t) = x.
    double t = x;
    for (int i = 0; i < 8; ++i) {
        double error = bezierComponent(x1, x2, t) - x;
        if (std::abs(error) < 1e-7) return bezierComponent(y1, y2, t);
        double slope = bezierSlope(x1, x2, t);
        if (std::abs(slope) < 1e-6) break;
        t -= error / slope;
        if (t < 0.0 || t > 1.0) break;
    }
    // Bisection fallback.
    double low = 0.0;
    double high = 1.0;
    t = x;
    for (int i = 0; i < 40; ++i) {
        double value = bezierComponent(x1, x2, t);
        if (std::abs(value - x) < 1e-7) break;
        if (value < x) low = t;
        else high = t;
        t = (low + high) * 0.5;
    }
    return bezierComponent(y1, y2, t);
}

double applyEasing(const Tween& tween, double t) {
    t = clampValue(t, 0.0, 1.0);
    if (tween.easing == EasingType::Linear || tween.type == TweenType::None) {
        return t;
    }
    EasingCurve curve = easingCurve(tween);
    return cubicBezierY(curve.x1, curve.y1, curve.x2, curve.y2, t);
}

} // namespace fbr::animation
