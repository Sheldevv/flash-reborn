#include "flashreborn/animation/TimelineEval.h"

#include "flashreborn/animation/Easing.h"
#include "flashreborn/document/TimelineOps.h"

#include <algorithm>

namespace fbr::animation {

namespace {

const Object* findById(const std::vector<Object>& objects, const std::string& id) {
    for (const auto& object : objects) {
        if (object.id == id) return &object;
    }
    return nullptr;
}

} // namespace

double tweenProgress(const FrameSpan& span, const FrameSpan& next, int frame) {
    int duration = next.start - span.start;
    if (duration <= 0) return 0.0;
    return clampValue(static_cast<double>(frame - span.start) / static_cast<double>(duration), 0.0, 1.0);
}

void applyTween(Object& current, const Object& target, double t) {
    current.transform.x = lerp(current.transform.x, target.transform.x, t);
    current.transform.y = lerp(current.transform.y, target.transform.y, t);
    current.transform.rotation = lerpAngle(current.transform.rotation, target.transform.rotation, t);
    current.transform.scaleX = lerp(current.transform.scaleX, target.transform.scaleX, t);
    current.transform.scaleY = lerp(current.transform.scaleY, target.transform.scaleY, t);
    current.transform.alpha = lerp(current.transform.alpha, target.transform.alpha, t);

    current.fill.color = lerpColor(current.fill.color, target.fill.color, t);
    current.fill.color2 = lerpColor(current.fill.color2, target.fill.color2, t);
    current.fill.angle = lerpAngle(current.fill.angle, target.fill.angle, t);
    current.stroke.color = lerpColor(current.stroke.color, target.stroke.color, t);
    current.stroke.width = lerp(current.stroke.width, target.stroke.width, t);

    current.text.color = lerpColor(current.text.color, target.text.color, t);
    current.text.fontSize = lerp(current.text.fontSize, target.text.fontSize, t);
    current.text.letterSpacing = lerp(current.text.letterSpacing, target.text.letterSpacing, t);

    if (current.type == ObjectType::Group) {
        for (auto& child : current.children) {
            if (const Object* targetChild = findById(target.children, child.id)) {
                applyTween(child, *targetChild, t);
            }
        }
    }
}

bool hasTweenableObjects(const FrameSpan& from, const FrameSpan& to) {
    for (const auto& object : from.objects) {
        if (findById(to.objects, object.id)) return true;
    }
    return false;
}

std::vector<Object> layerObjectsAt(const Layer& layer, int frame) {
    int index = timeline::spanIndexAt(layer, frame);
    if (index < 0) return {};
    const FrameSpan& span = layer.spans[static_cast<std::size_t>(index)];
    std::vector<Object> objects = span.objects;
    if (span.tween.type == TweenType::None) return objects;
    if (static_cast<std::size_t>(index) + 1 >= layer.spans.size()) return objects;
    const FrameSpan& next = layer.spans[static_cast<std::size_t>(index) + 1];
    double raw = tweenProgress(span, next, frame);
    double eased = applyEasing(span.tween, raw);
    for (auto& object : objects) {
        if (const Object* target = findById(next.objects, object.id)) {
            applyTween(object, *target, eased);
        }
    }
    return objects;
}

} // namespace fbr::animation
