#pragma once

#include <algorithm>
#include <array>
#include <cstddef>

// The time the game steps by each frame. Vsync's raw intervals scatter about
// the display's; stepping by their mean avoids uneven movement between evenly
// displayed frames. Time owed is paid back a twentieth per frame. Intervals
// far from the usual reset history and pass through unchanged. FPS diagnostics
// use the raw clock instead: this clock deliberately redistributes time.
class FramePacer {
public:
    float step(float raw) {
        if (count_ >= 4) {
            const float usual = mean();
            if (raw > usual * 2.5f || raw < usual * 0.25f) {
                count_ = 0;
                // mean() reads the first count_ entries while refilling. If
                // next_ survives a reset, it reads stale loading intervals.
                next_ = 0;
                owed_ = 0.0f;
                return raw;
            }
        }
        recent_[next_] = raw;
        next_ = (next_ + 1) % recent_.size();
        count_ = std::min(count_ + 1, recent_.size());
        if (count_ < 4) {
            return raw;
        }
        const float usual = mean();
        const float used = usual + std::clamp(owed_ * 0.05f, -0.1f * usual, 0.1f * usual);
        owed_ += raw - used;
        return used;
    }

private:
    float mean() const {
        float sum = 0.0f;
        for (std::size_t i = 0; i < count_; ++i) {
            sum += recent_[i];
        }
        return sum / static_cast<float>(count_);
    }
    std::array<float, 20> recent_{};
    std::size_t next_ = 0, count_ = 0;
    float owed_ = 0.0f;
};
