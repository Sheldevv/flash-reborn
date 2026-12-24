#pragma once

#include "flashreborn/document/Document.h"

namespace fbr::animation {

struct EasingCurve {
    double x1 = 0.0;
    double y1 = 0.0;
    double x2 = 1.0;
    double y2 = 1.0;
};

// Returns the cubic-bezier control points for a tween's easing setting.
EasingCurve easingCurve(const Tween& tween);

// Evaluates an easing at normalized progress t in [0, 1].
double applyEasing(const Tween& tween, double t);

// Solves the cubic-bezier y for a given x using the CSS timing-function method.
double cubicBezierY(double x1, double y1, double x2, double y2, double x);

} // namespace fbr::animation
