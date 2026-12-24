#include "flashreborn/animation/Playback.h"

#include <algorithm>
#include <cmath>

namespace fbr::animation {

void Playback::setFrameRate(double framesPerSecond) {
    if (framesPerSecond > 0.0) frameRate_ = framesPerSecond;
}

void Playback::setTotalFrames(int frames) {
    totalFrames_ = std::max(1, frames);
    if (position_ >= static_cast<double>(totalFrames_)) {
        position_ = static_cast<double>(totalFrames_ - 1);
    }
}

void Playback::play() {
    if (!playing_ && position_ >= static_cast<double>(totalFrames_ - 1) && !looping_) {
        position_ = 0.0;
    }
    playing_ = true;
}

void Playback::stop() {
    playing_ = false;
}

void Playback::seek(int frame) {
    position_ = static_cast<double>(std::clamp(frame, 0, totalFrames_ - 1));
}

int Playback::currentFrame() const {
    int frame = static_cast<int>(std::floor(position_ + 1e-9));
    return std::clamp(frame, 0, totalFrames_ - 1);
}

bool Playback::advance(double seconds) {
    if (!playing_ || seconds <= 0.0) return false;
    int before = currentFrame();
    position_ += seconds * frameRate_;
    if (position_ >= static_cast<double>(totalFrames_)) {
        if (looping_) {
            position_ = std::fmod(position_, static_cast<double>(totalFrames_));
        } else {
            position_ = static_cast<double>(totalFrames_ - 1);
            playing_ = false;
        }
    }
    return currentFrame() != before;
}

} // namespace fbr::animation
