#include "openbl/game/script_walk_progress.hpp"

#include <doctest/doctest.h>

#include <cmath>

using openbl::game::ScriptWalkProgress;

TEST_CASE("Cutscene progress: sideways movement cannot keep a forced walk alive forever") {
    for (const float dt : {1.0f / 60, 1.0f / 15}) {
        ScriptWalkProgress progress;
        bool stalled = false;
        float elapsed = 0;
        for (int frame = 0; frame < 6000 && !stalled; ++frame) {
            stalled = progress.stalled(100 + std::sin(static_cast<float>(frame)) * 0.25f, dt);
            elapsed += dt;
        }
        CHECK(stalled);
        CHECK(elapsed >= ScriptWalkProgress::kStallSeconds);
        CHECK(elapsed < ScriptWalkProgress::kStallSeconds + 3 * dt);
        // Three failed attempts and the two existing retry pauses finish
        // before the exit camera's 29-second cleanup cancels the walk.
        CHECK(3 * elapsed + 2 * 1.5f + 2.5f < 29.0f);
    }
}

TEST_CASE("Cutscene progress: a long walk that advances does not time out") {
    ScriptWalkProgress progress;
    for (int frame = 0; frame < 1800; ++frame) {
        CHECK_FALSE(progress.stalled(1000 - static_cast<float>(frame) * 0.2f, 1.0f / 30));
    }
}

TEST_CASE("Cutscene progress: paused frames, short detours and new attempts keep their budget") {
    ScriptWalkProgress progress;
    CHECK_FALSE(progress.stalled(100, 0));
    for (int frame = 0; frame < 1000; ++frame) {
        CHECK_FALSE(progress.stalled(100, 0));
    }
    CHECK_FALSE(progress.stalled(110, 4));
    CHECK_FALSE(progress.stalled(97, 0.1f)); // Useful progress resets the timer.
    CHECK_FALSE(progress.stalled(110, 4));
    progress = {};
    CHECK_FALSE(progress.stalled(100, 0.1f));
    CHECK_FALSE(progress.stalled(100, 4));
    CHECK(progress.stalled(100, 2));
}
