#pragma once

#include "flashreborn/document/Document.h"

#include <vector>

namespace fbr::animation {

// Returns the objects of a layer at a frame, with motion tweens applied.
// Returns an empty list when the layer has no content at that frame.
std::vector<Object> layerObjectsAt(const Layer& layer, int frame);

// Raw progress (0..1) of a tweened span at a frame toward the next span.
double tweenProgress(const FrameSpan& span, const FrameSpan& next, int frame);

// Interpolates "current" toward "target" by eased progress t.
// Matching is by object id; groups interpolate their children recursively.
void applyTween(Object& current, const Object& target, double t);

// True when at least one top-level object id exists in both spans.
bool hasTweenableObjects(const FrameSpan& from, const FrameSpan& to);

} // namespace fbr::animation
