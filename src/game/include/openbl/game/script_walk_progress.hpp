#pragma once

#include <algorithm>
#include <optional>

namespace openbl::game {

// OpenBL's recovery for a cutscene actor that shuffles/circles without
// getting nearer its script mark. A successful sideways step is not progress.
// Only elapsed simulation time counts: pausing must not exhaust the budget.
class ScriptWalkProgress {
public:
    static constexpr float kStallSeconds = 6.0f;
    bool stalled(float distance, float dt) {
        if (!nearest_ || distance <= *nearest_ - 2.0f) {
            nearest_ = distance;
            stalled_seconds_ = 0;
            return false;
        }
        stalled_seconds_ += std::max(dt, 0.0f);
        return stalled_seconds_ >= kStallSeconds;
    }

private:
    std::optional<float> nearest_;
    float stalled_seconds_ = 0;
};

} // namespace openbl::game
