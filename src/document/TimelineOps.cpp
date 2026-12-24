#include "flashreborn/document/TimelineOps.h"

#include "flashreborn/core/Uuid.h"

#include <algorithm>
#include <utility>

namespace fbr::timeline {

int layerFrames(const Layer& layer) {
    return layer.spans.empty() ? 0 : layer.spans.back().end();
}

int totalFrames(const std::vector<Layer>& layers) {
    int total = 0;
    for (const auto& layer : layers) {
        total = std::max(total, layerFrames(layer));
    }
    return total;
}

int spanIndexAt(const Layer& layer, int frame) {
    for (std::size_t i = 0; i < layer.spans.size(); ++i) {
        if (layer.spans[i].contains(frame)) return static_cast<int>(i);
    }
    return -1;
}

FrameSpan* spanAt(Layer& layer, int frame) {
    int index = spanIndexAt(layer, frame);
    return index >= 0 ? &layer.spans[static_cast<std::size_t>(index)] : nullptr;
}

const FrameSpan* spanAt(const Layer& layer, int frame) {
    int index = spanIndexAt(layer, frame);
    return index >= 0 ? &layer.spans[static_cast<std::size_t>(index)] : nullptr;
}

const FrameSpan* nextSpan(const Layer& layer, const FrameSpan* span) {
    if (!span) return nullptr;
    for (std::size_t i = 0; i + 1 < layer.spans.size(); ++i) {
        if (&layer.spans[i] == span) return &layer.spans[i + 1];
    }
    return nullptr;
}

Layer makeLayer(const std::string& name) {
    Layer layer;
    layer.id = ids::generate("layer");
    layer.name = name;
    layer.spans.push_back(makeSpan(0, 1));
    return layer;
}

FrameSpan makeSpan(int start, int length, std::vector<Object> objects) {
    FrameSpan span;
    span.start = start;
    span.length = std::max(1, length);
    span.objects = std::move(objects);
    return span;
}

bool insertFrame(Layer& layer, int frame) {
    if (frame < 0) return false;
    if (layer.spans.empty()) {
        layer.spans.push_back(makeSpan(0, frame + 1));
        return true;
    }
    for (auto& span : layer.spans) {
        if (frame < span.start) {
            // Frame falls in a gap (should not happen with contiguous spans); extend the previous span.
            break;
        }
        if (span.contains(frame)) {
            ++span.length;
            return true;
        }
    }
    // At or after the end of the layer: extend the last span.
    if (frame >= layerFrames(layer)) {
        ++layer.spans.back().length;
        return true;
    }
    return false;
}

namespace {

// Splits the layer at `frame` and returns the index of the new span starting at frame.
// When duplicateContent is true, the new span copies the previous span's objects.
// Returns -1 when a keyframe already exists at frame (or frame is invalid).
int splitAt(Layer& layer, int frame, bool duplicateContent, bool stopPreviousTween) {
    if (frame < 0) return -1;
    if (layer.spans.empty()) {
        layer.spans.push_back(makeSpan(0, frame + 1));
        return static_cast<int>(layer.spans.size()) - 1;
    }
    int total = layerFrames(layer);
    if (frame >= total) {
        FrameSpan span = makeSpan(frame, 1);
        if (duplicateContent) {
            span.objects = layer.spans.back().objects;
        }
        if (stopPreviousTween) {
            layer.spans.back().tween = Tween{};
        }
        layer.spans.push_back(std::move(span));
        return static_cast<int>(layer.spans.size()) - 1;
    }
    int index = spanIndexAt(layer, frame);
    if (index < 0) return -1;
    FrameSpan& span = layer.spans[static_cast<std::size_t>(index)];
    if (frame == span.start) {
        return -1; // already a keyframe
    }
    FrameSpan tail;
    tail.start = frame;
    tail.length = span.end() - frame;
    if (duplicateContent) {
        tail.objects = span.objects;
    }
    if (stopPreviousTween) {
        span.tween = Tween{};
    }
    span.length = frame - span.start;
    layer.spans.insert(layer.spans.begin() + index + 1, std::move(tail));
    return index + 1;
}

} // namespace

bool insertKeyframe(Layer& layer, int frame) {
    return splitAt(layer, frame, true, false) >= 0;
}

bool insertBlankKeyframe(Layer& layer, int frame) {
    // A blank keyframe ends a motion tween on the span before it.
    return splitAt(layer, frame, false, true) >= 0;
}

bool deleteFrame(Layer& layer, int frame) {
    int index = spanIndexAt(layer, frame);
    if (index < 0) return false;
    std::size_t i = static_cast<std::size_t>(index);
    std::size_t shiftFrom = 0;
    if (layer.spans[i].length > 1) {
        --layer.spans[i].length;
        shiftFrom = i + 1;
    } else {
        layer.spans.erase(layer.spans.begin() + static_cast<std::ptrdiff_t>(i));
        shiftFrom = i;
    }
    for (std::size_t k = shiftFrom; k < layer.spans.size(); ++k) {
        --layer.spans[k].start;
    }
    return true;
}

bool clearKeyframe(Layer& layer, int frame) {
    int index = spanIndexAt(layer, frame);
    if (index < 0) return false;
    std::size_t i = static_cast<std::size_t>(index);
    if (layer.spans[i].start != frame) return false;
    if (i == 0) {
        if (layer.spans.size() == 1) {
            layer.spans[0].objects.clear();
            layer.spans[0].label.clear();
            layer.spans[0].tween = Tween{};
        } else {
            layer.spans[1].start = 0;
            layer.spans[1].length += layer.spans[0].length;
            layer.spans[1].label.clear();
            layer.spans.erase(layer.spans.begin());
        }
        return true;
    }
    layer.spans[i - 1].length += layer.spans[i].length;
    layer.spans.erase(layer.spans.begin() + static_cast<std::ptrdiff_t>(i));
    return true;
}

bool createTween(Layer& layer, int frame, TweenType type) {
    int index = spanIndexAt(layer, frame);
    if (index < 0) return false;
    std::size_t i = static_cast<std::size_t>(index);
    if (type == TweenType::None) {
        layer.spans[i].tween = Tween{};
        return true;
    }
    if (i + 1 >= layer.spans.size()) {
        // Motion tweens need the next keyframe as their destination.
        return false;
    }
    layer.spans[i].tween.type = type;
    return true;
}

bool removeTween(Layer& layer, int frame) {
    return createTween(layer, frame, TweenType::None);
}

bool setFrameLabel(Layer& layer, int frame, const std::string& label) {
    FrameSpan* span = spanAt(layer, frame);
    if (!span) return false;
    span->label = label;
    return true;
}

FrameClip copyFrames(const Layer& layer, int start, int end) {
    if (end < start) std::swap(start, end);
    start = std::max(0, start);
    FrameClip clip;
    clip.totalLength = end - start + 1;
    for (const auto& span : layer.spans) {
        int s = std::max(span.start, start);
        int e = std::min(span.end(), end + 1);
        if (s >= e) continue;
        FrameSpan piece;
        piece.start = s - start;
        piece.length = e - s;
        piece.objects = span.objects;
        piece.label = (span.start >= start) ? span.label : std::string();
        piece.tween = span.tween;
        if (e < span.end()) {
            piece.tween.type = TweenType::None;
        }
        clip.spans.push_back(std::move(piece));
    }
    // The last copied span must not keep a tween that points outside the copied range.
    if (!clip.spans.empty()) {
        FrameSpan& last = clip.spans.back();
        if (last.start + last.length >= clip.totalLength) {
            last.tween.type = TweenType::None;
        }
    }
    return clip;
}

bool pasteFrames(Layer& layer, int frame, const FrameClip& clip) {
    if (frame < 0 || clip.totalLength <= 0) return false;
    int clipEnd = frame + clip.totalLength;
    std::vector<FrameSpan> result;

    auto appendPiece = [&result](int start, int length, std::vector<Object> objects, Tween tween,
                                 const std::string& label) {
        if (length <= 0) return;
        if (start < 0) {
            length += start;
            start = 0;
            if (length <= 0) return;
        }
        int cursor = result.empty() ? 0 : result.back().end();
        if (cursor < start) {
            FrameSpan gap;
            gap.start = cursor;
            gap.length = start - cursor;
            result.push_back(std::move(gap));
            cursor = start;
        } else if (cursor > start) {
            int overlap = cursor - start;
            length -= overlap;
            if (length <= 0) return;
            start = cursor;
        }
        FrameSpan piece;
        piece.start = start;
        piece.length = length;
        piece.objects = std::move(objects);
        piece.tween = tween;
        piece.label = label;
        result.push_back(std::move(piece));
    };

    // 1. Keep spans before the paste point.
    for (const auto& span : layer.spans) {
        if (span.start >= frame) break;
        int e = std::min(span.end(), frame);
        if (e <= span.start) continue;
        Tween tw = (e == frame) ? Tween{} : span.tween;
        appendPiece(span.start, e - span.start, span.objects, tw, span.label);
    }

    // 2. Insert pasted spans, filling gaps inside the clip with blank spans.
    int pastedEnd = frame;
    for (std::size_t k = 0; k < clip.spans.size(); ++k) {
        const FrameSpan& cs = clip.spans[k];
        if (cs.start < 0 || cs.start >= clip.totalLength) continue;
        int len = std::min(cs.length, clip.totalLength - cs.start);
        if (len <= 0) continue;
        bool hasNextInClip = k + 1 < clip.spans.size() &&
                             clip.spans[k + 1].start == cs.start + len &&
                             cs.start + len < clip.totalLength;
        Tween tw = hasNextInClip ? cs.tween : Tween{};
        appendPiece(frame + cs.start, len, cs.objects, tw, cs.label);
        pastedEnd = std::max(pastedEnd, frame + cs.start + len);
    }
    if (pastedEnd < clipEnd) {
        appendPiece(pastedEnd, clipEnd - pastedEnd, {}, Tween{}, std::string());
    }

    // 3. Keep (or trim) spans after the pasted range.
    for (const auto& span : layer.spans) {
        int s = std::max(span.start, clipEnd);
        int e = span.end();
        if (e <= s) continue;
        std::string label = span.start >= clipEnd ? span.label : std::string();
        appendPiece(s, e - s, span.objects, span.tween, label);
    }

    layer.spans = std::move(result);
    return true;
}

void addLayer(std::vector<Layer>& layers, Layer layer, int index) {
    if (index < 0 || index > static_cast<int>(layers.size())) {
        layers.push_back(std::move(layer));
    } else {
        layers.insert(layers.begin() + index, std::move(layer));
    }
}

bool removeLayer(std::vector<Layer>& layers, int index) {
    if (index < 0 || index >= static_cast<int>(layers.size())) return false;
    layers.erase(layers.begin() + index);
    return true;
}

bool moveLayer(std::vector<Layer>& layers, int from, int to) {
    int count = static_cast<int>(layers.size());
    if (from < 0 || from >= count || to < 0 || to >= count) return false;
    if (from == to) return true;
    Layer layer = std::move(layers[static_cast<std::size_t>(from)]);
    layers.erase(layers.begin() + from);
    to = std::min(to, static_cast<int>(layers.size()));
    layers.insert(layers.begin() + to, std::move(layer));
    return true;
}

std::string uniqueLayerName(const std::vector<Layer>& layers, const std::string& base) {
    std::vector<std::string> names;
    names.reserve(layers.size());
    for (const auto& layer : layers) names.push_back(layer.name);
    return uniqueName(names, base);
}

} // namespace fbr::timeline
