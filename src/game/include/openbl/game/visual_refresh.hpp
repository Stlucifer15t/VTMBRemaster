#pragma once
#include <cmath>

namespace openbl::game {
// Only auxiliary pictures are throttled. Simulation, dialogue, camera actors
// and quests keep their normal ticks. First use / time rewind always refreshes.
inline bool refresh_picture(double now, bool visible, double interval, double& last) {
    if (!std::isfinite(now)) return false;
    if (last >= 0 && now >= last && (!visible || now - last < interval)) return false;
    last = now;
    return true;
}
} // namespace openbl::game
