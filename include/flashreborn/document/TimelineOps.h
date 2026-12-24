#pragma once

#include "flashreborn/document/Document.h"

#include <string>
#include <vector>

namespace fbr::timeline {

// ---- Queries ----------------------------------------------------------------

int layerFrames(const Layer& layer);
int totalFrames(const std::vector<Layer>& layers);
int spanIndexAt(const Layer& layer, int frame);
FrameSpan* spanAt(Layer& layer, int frame);
const FrameSpan* spanAt(const Layer& layer, int frame);
const FrameSpan* nextSpan(const Layer& layer, const FrameSpan* span);

// ---- Frame and keyframe editing ---------------------------------------------

Layer makeLayer(const std::string& name);
FrameSpan makeSpan(int start, int length, std::vector<Object> objects = {});

// F5: adds one frame at the playhead, extending the current span and shifting later spans.
bool insertFrame(Layer& layer, int frame);
// F6: creates a keyframe at the playhead duplicating the current content.
bool insertKeyframe(Layer& layer, int frame);
// F7: creates a keyframe at the playhead with no content.
bool insertBlankKeyframe(Layer& layer, int frame);
// Shift+F5: removes the frame at the playhead and shifts later frames left.
bool deleteFrame(Layer& layer, int frame);
// Clears the keyframe at the playhead so previous content continues through it.
bool clearKeyframe(Layer& layer, int frame);

bool createTween(Layer& layer, int frame, TweenType type);
bool removeTween(Layer& layer, int frame);
bool setFrameLabel(Layer& layer, int frame, const std::string& label);

struct FrameClip {
    std::vector<FrameSpan> spans; // starts relative to 0
    int totalLength = 0;
};

FrameClip copyFrames(const Layer& layer, int start, int end);
// Overwrites frames in [frame, frame + clip.totalLength) and extends the layer if needed.
bool pasteFrames(Layer& layer, int frame, const FrameClip& clip);

// ---- Layer editing ----------------------------------------------------------

void addLayer(std::vector<Layer>& layers, Layer layer, int index = -1);
bool removeLayer(std::vector<Layer>& layers, int index);
bool moveLayer(std::vector<Layer>& layers, int from, int to);
std::string uniqueLayerName(const std::vector<Layer>& layers, const std::string& base);

} // namespace fbr::timeline
