#pragma once

namespace fbr::animation {

// Frame-accurate playback clock independent of any UI framework.
class Playback {
public:
    void setFrameRate(double framesPerSecond);
    double frameRate() const { return frameRate_; }

    void setTotalFrames(int frames);
    int totalFrames() const { return totalFrames_; }

    void setLooping(bool looping) { looping_ = looping; }
    bool looping() const { return looping_; }

    void play();
    void stop();
    void togglePlay() { playing_ ? stop() : play(); }
    bool isPlaying() const { return playing_; }

    void seek(int frame);
    int currentFrame() const;
    double position() const { return position_; }

    // Advances playback by a real-time delta in seconds.
    // Returns true when the integer frame changed.
    bool advance(double seconds);

private:
    bool playing_ = false;
    bool looping_ = true;
    double frameRate_ = 24.0;
    double position_ = 0.0; // fractional frame index
    int totalFrames_ = 1;
};

} // namespace fbr::animation
