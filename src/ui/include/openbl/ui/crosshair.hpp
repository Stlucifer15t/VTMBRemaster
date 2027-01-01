#pragma once

#include "openbl/game/crosshair.hpp"
#include "openbl/render/ui_renderer.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <string_view>

namespace openbl::ui {

inline render::UiColor crosshair_color(int index, render::UiColor automatic) {
    static constexpr std::array<render::UiColor, game::kCrosshairColors.size()> palette{{
        {}, {1, 1, 1, 1}, {1, .13f, .13f, 1}, {.18f, 1, .26f, 1},
        {.08f, .95f, 1, 1}, {1, .8f, .12f, 1}, {1, .28f, .85f, 1}}};
    return index > 0 && static_cast<std::size_t>(index) < palette.size()
               ? palette[static_cast<std::size_t>(index)] : automatic;
}

// Small, outlined pixel masks drawn in the existing HUD batch. No weapon
// data, hit testing, camera projection or accuracy state is changed here.
template<class Canvas>
void draw_aim_mark(Canvas& ui, game::CrosshairShape shape, render::UiColor tint) {
    using S = game::CrosshairShape;
    using Mask = std::array<unsigned, 9>;
    static constexpr Mask dot{0, 0, 0, 0x38, 0x38, 0x38, 0, 0, 0};
    static constexpr Mask plus{16, 16, 16, 16, 511, 16, 16, 16, 16};
    static constexpr Mask dash{0, 0, 0, 0, 511, 0, 0, 0, 0};
    static constexpr Mask ring{0x38, 0x0c6, 0x082, 0x101, 0x101, 0x101, 0x082, 0x0c6, 0x38};
    static constexpr Mask diagonal{257, 130, 68, 40, 16, 40, 68, 130, 257};
    if (shape == S::Off) return;
    const auto& mask = shape == S::Plus ? plus : shape == S::Dash ? dash : shape == S::Ring ? ring :
                       shape == S::Diagonal ? diagonal : dot;
    const float unit = std::max(1.f, std::round(ui.height() / 480.f));
    const float left = std::floor((ui.width() - 9 * unit) / 2), top = std::floor((ui.height() - 9 * unit) / 2);
    for (bool border : {true, false}) {
        const float pad = border ? unit : 0.f;
        for (std::size_t y = 0; y < mask.size(); ++y) {
            for (unsigned x = 0; x < 9;) {
                if (!(mask[y] & (1u << x))) { ++x; continue; }
                const unsigned first = x;
                while (x < 9 && (mask[y] & (1u << x))) ++x;
                ui.fill({left + static_cast<float>(first) * unit - pad, top + static_cast<float>(y) * unit - pad,
                         static_cast<float>(x - first) * unit + 2 * pad, unit + 2 * pad},
                        border ? render::UiColor{0, 0, 0, .82f} : tint);
            }
        }
    }
}

// Change only the centre. The gun's four accuracy pieces still respond to
// movement, firing and zoom when the player chooses a different shape.
template<class Canvas, class Crosshair>
void draw_aim_center(Canvas& ui, const Crosshair& sight, std::string_view sprite, render::UiColor sprite_tint) {
    using S = game::CrosshairShape;
    if (sight.shape == S::Off) return;
    if (sight.shape == S::Automatic) {
        if (!sprite.empty()) {
            if (const auto size = ui.image_size(sprite)) {
                const float unit = ui.height() / 768.f;
                const float w = std::round(unit * size->first), h = std::round(unit * size->second);
                if (w > 0 && h > 0) {
                    ui.image(sprite, {std::trunc((ui.width() - w) * .5f), std::trunc((ui.height() - h) * .5f), w, h},
                             crosshair_color(sight.color, sprite_tint));
                    return;
                }
            }
        }
        if (!sight.fallback_dot) return;
    }
    const auto tint = sight.iff == 2 ? render::UiColor{1, .13f, .13f, 1} :
                      (sight.iff == 1 || sight.aimed) ? render::UiColor{.18f, 1, .26f, 1} : render::UiColor{};
    draw_aim_mark(ui, sight.shape == S::Automatic ? S::Dot : sight.shape, crosshair_color(sight.color, tint));
}

} // namespace openbl::ui
