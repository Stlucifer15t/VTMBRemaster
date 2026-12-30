#pragma once

#include "openbl/render/ui_renderer.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>

// Diagnostic text must work without any particular game's font scheme, even
// while a cutscene hides/fades the HUD. These original 5x7 glyphs use only
// solid UI rectangles (one batched draw), with a height relative to the frame.
template <class Ui>
inline void draw_fps_overlay(Ui& ui, float fps) {
    using namespace openbl::render;
    constexpr std::array<std::array<unsigned, 7>, 10> digits{{
        {{14, 17, 19, 21, 25, 17, 14}}, {{4, 12, 4, 4, 4, 4, 14}},
        {{14, 17, 1, 2, 4, 8, 31}}, {{30, 1, 1, 14, 1, 1, 30}},
        {{2, 6, 10, 18, 31, 2, 2}}, {{31, 16, 16, 30, 1, 1, 30}},
        {{14, 16, 16, 30, 17, 17, 14}}, {{31, 1, 2, 4, 8, 8, 8}},
        {{14, 17, 17, 14, 17, 17, 14}}, {{14, 17, 17, 15, 1, 1, 14}}
    }};
    char text[32];
    std::snprintf(text, sizeof text, "FPS %.1f", static_cast<double>(std::clamp(fps, 0.0f, 9999.0f)));
    const float cell = std::max(1.0f, std::round(ui.height() / 180.0f));
    const float inset = std::max(6.0f, std::round(ui.height() * 0.025f));
    const float saved_opacity = ui.opacity();
    ui.set_opacity(1.0f);
    const std::size_t length = std::char_traits<char>::length(text);
    ui.fill({inset, inset, (static_cast<float>(length) * 6.0f + 1.0f) * cell, 9.0f * cell},
            UiColor{0, 0, 0, 0.85f});
    float x = inset + cell;
    for (const char* p = text; *p; ++p, x += 6.0f * cell) {
        std::array<unsigned, 7> rows{};
        if (*p >= '0' && *p <= '9') rows = digits[*p - '0'];
        else if (*p == 'F') rows = {31, 16, 16, 30, 16, 16, 16};
        else if (*p == 'P') rows = {30, 17, 17, 30, 16, 16, 16};
        else if (*p == 'S') rows = {15, 16, 16, 14, 1, 1, 30};
        else if (*p == '.') rows = {0, 0, 0, 0, 0, 12, 12};
        for (unsigned row = 0; row < 7; ++row) {
            for (unsigned col = 0; col < 5; ++col) {
                if (rows[row] & (1u << (4 - col))) {
                    ui.fill({x + col * cell, inset + (row + 1) * cell, cell, cell}, UiColor{1, 0, 0, 1});
                }
            }
        }
    }
    ui.set_opacity(saved_opacity);
}
