#include "../src/app/fps_overlay.hpp"

#include <doctest/doctest.h>

#include <vector>

namespace {
struct OverlayCanvas {
    struct Rect { openbl::render::UiRect bounds; openbl::render::UiColor color; };
    float w, h, alpha = 0.0f;
    std::vector<Rect> rects;
    float width() const { return w; }
    float height() const { return h; }
    float opacity() const { return alpha; }
    void set_opacity(float value) { alpha = value; }
    void fill(openbl::render::UiRect bounds, openbl::render::UiColor color) {
        color.a *= alpha;
        rects.push_back({bounds, color});
    }
};
}

TEST_CASE("FPS overlay: readable red digits stay on screen even when HUD opacity is zero") {
    for (const auto size : {std::pair{600.0f, 270.0f}, std::pair{800.0f, 360.0f},
                            std::pair{2400.0f, 1080.0f}}) {
        OverlayCanvas canvas{size.first, size.second};
        draw_fps_overlay(canvas, 2.4f);
        REQUIRE(canvas.rects.size() > 30);
        CHECK(canvas.opacity() == 0.0f); // Preserve the caller's HUD fade.
        CHECK(canvas.rects[0].color.a == doctest::Approx(0.85f));
        const auto& panel = canvas.rects[0].bounds;
        CHECK(panel.h >= 18.0f);
        CHECK(panel.h <= std::max(18.0f, canvas.h * .04f));
        for (std::size_t i = 1; i < canvas.rects.size(); ++i) {
            const auto& r = canvas.rects[i];
            CHECK(r.color.r == 1.0f);
            CHECK(r.color.g == 0.0f);
            CHECK(r.color.b == 0.0f);
            CHECK(r.color.a == 1.0f);
            CHECK(r.bounds.x >= panel.x);
            CHECK(r.bounds.y >= panel.y);
            CHECK(r.bounds.x + r.bounds.w <= panel.x + panel.w);
            CHECK(r.bounds.y + r.bounds.h <= panel.y + panel.h);
            CHECK(r.bounds.x + r.bounds.w <= canvas.w);
            CHECK(r.bounds.y + r.bounds.h <= canvas.h);
        }
    }
}

TEST_CASE("FPS overlay: full rows of controls push the whole counter down without moving between digit counts") {
    const std::array<openbl::render::UiRect, 2> toolbar{{{0, 0, 310, 58}, {300, 0, 300, 61}}};
    float top = 0;
    for (float rate : {9.9f, 30.f, 120.f, 9999.f}) {
        OverlayCanvas canvas{600, 270};
        draw_fps_overlay(canvas, rate, toolbar);
        REQUIRE_FALSE(canvas.rects.empty());
        const auto panel = canvas.rects.front().bounds;
        if (top == 0) top = panel.y;
        CHECK(panel.y == top);
        CHECK(top > 61);
        for (const auto& r : canvas.rects) {
            CHECK(r.bounds.y >= panel.y);
            CHECK(r.bounds.y + r.bounds.h <= panel.y + panel.h);
            CHECK(r.bounds.x + r.bounds.w <= canvas.w);
        }
    }
}
