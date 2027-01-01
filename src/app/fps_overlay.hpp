#pragma once

#include "openbl/render/ui_renderer.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <span>

// Touch controls and the overlay share render pixels, even when the phone
// stretches a smaller render target over the panel. Leave the controls alone.
inline openbl::render::UiRect fps_overlay_bounds(float width, float height, float cell, std::size_t length,
                                                std::span<const openbl::render::UiRect> controls) {
    const float inset = std::max(6.0f, std::round(height * 0.025f));
    const float w = (static_cast<float>(length) * 6.0f + 1.0f) * cell, h = 9.0f * cell;
    if (controls.empty()) return {inset, inset, w, h};

    // Reserve enough for "FPS 9999.0" so crossing 10 or 100 FPS cannot
    // move the panel between gaps. Prefer the first free spot on the top row.
    const float slot = std::min(61.0f * cell, width - 2 * inset);
    const float gap = std::max(3.0f, std::round(height * .015f));
    const float top = std::max(inset, std::round(.062f * height - h / 2));
    for (float y = top; y + h <= height - inset; y += h + gap) {
        float x = inset;
        while (w <= slot && x + slot <= width - inset) {
            float next = x;
            for (const auto& r : controls) {
                if (r.w <= 0 || r.h <= 0 || y + h + gap <= r.y || y >= r.y + r.h + gap ||
                    x + slot + gap <= r.x || x >= r.x + r.w + gap) continue;
                next = std::max(next, std::ceil(r.x + r.w + gap));
            }
            if (next == x) return {x, y, w, h};
            x = next;
        }
    }
    return {}; // No free space in this layout: keep buttons accessible.
}

// Diagnostic text must work without any particular game's font scheme, even
// while a cutscene hides/fades the HUD. These original 5x7 glyphs use only
// solid UI rectangles (one batched draw), with a height relative to the frame.
template <class Ui>
inline void draw_fps_overlay(Ui& ui, float fps, std::span<const openbl::render::UiRect> controls = {}) {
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
    const float cell = std::max(2.0f, std::round(ui.height() / 270.0f));
    const auto panel = fps_overlay_bounds(ui.width(), ui.height(), cell, std::char_traits<char>::length(text), controls);
    if (panel.w <= 0) return;
    const float saved_opacity = ui.opacity();
    ui.set_opacity(1.0f);
    ui.fill(panel, UiColor{0, 0, 0, 0.85f});
    float x = panel.x + cell;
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
                    ui.fill({x + col * cell, panel.y + (row + 1) * cell, cell, cell}, UiColor{1, 0, 0, 1});
                }
            }
        }
    }
    ui.set_opacity(saved_opacity);
}
