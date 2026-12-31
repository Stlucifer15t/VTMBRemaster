#pragma once
#include "openbl/rhi/rhi.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <span>
#include <vector>

namespace openbl::app::touch {
enum Icon {
    Claw,
    Fangs,
    Blood,
    Use,
    Leap,
    Sneak,
    Arsenal,
    Reload,
    Pack,
    Sheet,
    Console,
    Pause,
    Terminal,
    Stick,
    Knob,
    Back,
    View,
    Cast,
    Keyboard,
    Submit,
    Edit,
    Count
};

// Appearance only: these states never enable, disable or dispatch an action.
enum class ButtonState { Normal, Pressed, Selected, Disabled };
constexpr unsigned kArtTile = 96, kArtColumns = 7, kArtRows = 3, kArtStates = 4;
static_assert(Count == kArtColumns * kArtRows);
using Ink = std::array<unsigned char, 4>;
constexpr unsigned atlas_row(Icon icon, ButtonState state) {
    return static_cast<unsigned>(icon) / kArtColumns + static_cast<unsigned>(state) * kArtRows;
}

// One startup atlas, not additional per-frame geometry or textures. The
// original analog's two tiles are preserved in every state, byte for byte.
inline auto atlas_pixels() {
    constexpr unsigned tile = kArtTile, side = tile * kArtColumns;
    std::vector<Ink> pixels(side * tile * kArtRows * kArtStates);
    for (unsigned cell = 0; cell < Count * kArtStates; ++cell) {
        const auto state = static_cast<ButtonState>(cell / Count);
        const int id = static_cast<int>(cell % Count);
        const bool analog = id == Stick || id == Knob;
        const bool pressed = !analog && state == ButtonState::Pressed;
        const bool selected = !analog && state == ButtonState::Selected;
        const bool disabled = !analog && state == ButtonState::Disabled;
        const Ink silver = analog ? Ink{248, 238, 219, 255} : disabled ? Ink{111, 112, 114, 255} : Ink{232, 212, 188, 255};
        const Ink shadow = analog ? Ink{23, 14, 22, 255} : Ink{18, 19, 22, 255};
        const Ink garnet = analog ? Ink{209, 25, 53, 255} : disabled ? Ink{83, 72, 76, 255} : Ink{217, 29, 42, 255};
        const Ink glint = analog ? Ink{255, 173, 161, 255} : disabled ? Ink{122, 119, 118, 255} : Ink{183, 132, 126, 255};
        const Ink steel = analog ? Ink{149, 145, 155, 255} : disabled ? Ink{91, 92, 94, 255} : Ink{161, 157, 151, 255};
        constexpr int n = tile * 2;
        std::vector<Ink> art(n * n);
        for (int y = 0; y < n; ++y)
            for (int x = 0; x < n; ++x) {
                float u = (x + 0.5f) / 3 - 32, v = (y + 0.5f) / 3 - 32;
                float r = std::hypot(u, v);
                auto& c = art[y * n + x];
                if (!analog && id != Back && id != Keyboard && id != Submit && id != Terminal) {
                    // Smoked glass and a thin, directionally lit metal rim.
                    if (r > 30) continue;
                    c = pressed ? Ink{91, 8, 16, 220} : selected ? Ink{55, 5, 10, 210} : Ink{12, 7, 7, 169};
                    if (r > 28.6f) c = pressed || selected ? garnet : disabled ? steel :
                        u + v < 0 ? Ink{225, 201, 173, 237} : Ink{150, 105, 87, 226};
                    else if (r > 27.8f) c = shadow;
                    else if (r > 25.8f && (id == Claw || pressed)) c = garnet;
                    continue;
                }
                if (!analog) {
                    // A clipped metal plate, inscribed in the unchanged round
                    // hit area. No visible corners outside the touch target.
                    const auto plate = [](float a, float b, float inset) {
                        return std::abs(a) <= 25 - inset && std::abs(b) <= 24 - inset &&
                               std::abs(a) + std::abs(b) <= 42 - 1.4f * inset;
                    };
                    if (!plate(u, v, 0)) {
                        if (plate(u, v - 1.2f, -.4f)) c = {0, 0, 0, 92};
                        continue;
                    }
                    c = disabled ? Ink{22, 23, 26, 225} : pressed ? Ink{42, 23, 29, 245} : Ink{21, 23, 27, 239};
                    // Directional bevels: a worn top edge, a recessed bottom.
                    if (!plate(u, v, .8f))
                        c = disabled ? Ink{62, 63, 66, 235} : v < 0 ? Ink{123, 119, 112, 248} : Ink{64, 63, 64, 245};
                    else if (!plate(u, v, 1.6f)) c = {9, 10, 13, 255};
                    else if (!plate(u, v, 2.1f)) c = {47, 46, 47, 245};
                    if (pressed && plate(u, v, 2.2f) && !plate(u, v, 3.2f)) c = {131, 37, 52, 245};
                    // A single narrow selection rule, not an all-over tint.
                    if (selected && v > 20 && v < 21 && std::abs(u) < 12) c = {172, 47, 62, 255};
                    // Two quiet engraved corner nicks; no filigree around icons.
                    if (!disabled && v > -20 && v < -19.4f && std::abs(u) > 16 && std::abs(u) < 20)
                        c = {107, 96, 87, 245};
                    continue;
                }
                if (r > 30)
                    continue;
                if (id == Stick) {
                    c = r > 29 ? Ink{212, 199, 187, 148} : Ink{11, 7, 14, 69};
                    if (r > 24 && r < 28 && std::min(std::abs(u), std::abs(v)) < 1)
                        c = silver;
                    continue;
                }
                // Broken silver crescents with a tapered crimson edge on combat actions.
                // Utility glyphs float against a smoke vignette to keep the top strip light.
                const bool combat = id == Claw || id == Fangs || id == Cast;
                const bool utility = id == Pause || id == Pack || id == Sheet || id == Console || id == View;
                const float angle = std::atan2(v, u);
                const float taper = std::sin(2 * angle + .6f);
                const auto alpha = static_cast<unsigned char>(std::clamp((30-r)*24,0.f,utility ? 120.f : 166.f));
                c = {8, 5, 12, alpha};
                if (utility) continue;
                if (combat && r < 25) c = {static_cast<unsigned char>(34 + (25-r)*2), 4, 14, 193};
                if (r > 27 - 1.3f*taper && r < 28.3f + .45f*taper)
                    c = combat ? garnet : Ink{210,204,198,172};
                if (combat && r > 29 && taper > .18f) c = silver;
                if (r > 23 && r < 26 && std::abs(u) < (r-23)*.75f) c = silver;
            }
        // Scan convert concave paths with the even-odd fill rule.
        auto path = [&](Ink ink, std::initializer_list<int> points) {
            auto p = points.begin();
            int count = static_cast<int>(points.size());
            std::vector<float> cuts;
            for (int row = 0; row < n; ++row) {
                float y = (row + 0.5f) / 3;
                cuts.clear();
                for (int i = 0, j = count - 2; i < count; j = i, i += 2) {
                    if ((p[i + 1] > y) != (p[j + 1] > y))
                        cuts.push_back(p[i] + (y - p[i + 1]) * (p[j] - p[i]) / (p[j + 1] - p[i + 1]));
                }
                std::sort(cuts.begin(), cuts.end());
                for (std::size_t k = 1; k < cuts.size(); k += 2)
                    for (int x = std::max(0, int(std::ceil(3 * cuts[k - 1] - 0.5f)));
                         x < n && x + 0.5f < 3 * cuts[k]; ++x)
                        if (analog || (std::abs((x + .5f) / 3 - 32) <= 22 && std::abs(y - 32) <= 21))
                            art[row * n + x] = ink;
            }
        };
        switch (id) {
        case Edit:
            path(silver,{14,47,17,37,40,14,50,24,27,47,14,50});
            path(shadow,{17,46,19,40,24,45});
            path(shadow,{34,20,36,18,46,28,44,30});
            path(silver,{32,48,51,48,51,50,30,50});
            break;
        case Cast: // A pointed bat mantle around the quick-use bloodstone.
            path(silver,{9,21, 20,24, 28,31, 27,21, 32,25, 37,21, 36,31, 44,24, 55,21,
                         50,27, 49,35, 44,32, 41,40, 37,37, 32,50, 27,37, 23,40, 20,32, 15,35, 14,27});
            path(shadow,{18,27, 28,32, 32,27, 36,32, 46,27, 38,35, 32,44, 26,35});
            path(garnet,{32,29,36,34,32,42,28,34});
            path(glint,{32,30,33,33,30,35});
            break;
        case Claw: // Three tapered rents.
            path(silver,{10,36,18,24,30,15,40,12,28,21,19,30,14,42,16,31});
            path(silver,{16,49,24,32,37,20,51,14,37,26,32,34,32,30,24,39});
            path(silver,{26,53,34,38,44,29,53,25,41,38,39,44,38,41});
            path(garnet,{18,49,28,36,24,45,23,43});
            break;
        case Fangs:
            path(garnet, {10, 27, 24, 19, 32, 22, 40, 19, 54, 27, 46, 39, 37, 46, 27, 46, 18, 39});
            path(shadow, {12, 28, 32, 26, 52, 28, 39, 41, 25, 41});
            path(silver,
                 {14, 28, 50, 28, 45, 31, 41, 45, 39, 31, 34, 32, 32, 30, 30, 32, 25, 31, 23, 45, 19, 31});
            path(glint, {25, 42, 32, 43, 39, 42, 34, 45, 30, 45});
            break;
        case Blood:
            // Blood-red ankh, with a flared stem and open loop.
            path(garnet,{29,31,22,23,21,17,24,12,28,10,36,10,40,12,43,17,42,23,35,31,
                         48,28,48,36,34,33,36,53,28,53,30,33,16,36,16,28});
            path(shadow,{32,28,26,21,26,17,29,14,35,14,38,17,38,21});
            path(glint,{23,18,25,13,30,11,26,15});
            break;
        case Use: // antique key
            path(silver, {12, 42, 29, 25, 30, 19, 37, 13, 45, 14, 51, 20, 50, 28, 44, 34,
                          37, 34, 30, 40, 33, 44, 29, 48, 25, 44, 22, 47, 24, 50, 20, 52});
            path(shadow, {34, 23, 40, 17, 47, 23, 41, 30});
            path(garnet, {37, 23, 40, 20, 44, 23, 41, 27});
            break;
        case Leap:
        case Sneak:
            if (id == Leap) {
                path(silver, {13, 40, 29, 20, 32, 13, 35, 20, 51, 40, 39, 35, 32, 28, 24, 36});
                path(garnet, {22, 44, 32, 33, 42, 44, 32, 40});
            } else {
                path(silver, {12, 28, 23, 22, 32, 21, 42, 22, 52, 28, 43, 36, 33, 39, 23, 37});
                path(shadow, {17, 29, 25, 26, 32, 25, 40, 26, 47, 29, 38, 35, 26, 35});
                path(garnet, {32, 23, 36, 29, 32, 37, 28, 29});
                path(steel, {19, 40, 32, 44, 45, 40, 32, 49});
            }
            break;
        case Arsenal:
            path(silver,{12,22,16,22,17,19,20,22,48,22,49,19,52,19,52,30,39,30,36,37,
                         26,37,23,46,24,49,11,49,17,31,12,29});
            path(shadow,{28,30,36,30,34,35,27,35});
            path(shadow,{15,25,51,25,51,27,15,27});
            path(steel,{18,34,24,34,21,46,14,46});
            break;
        case Reload:
            path(silver, {13, 32, 17, 21, 26, 15, 37, 15, 45, 20, 51, 15, 50,
                          31, 35, 29, 41, 24, 35, 20, 27, 20, 20, 25, 17, 33});
            path(garnet, {51, 32, 47, 43, 38, 49, 27, 49, 19, 44, 13, 49, 14,
                          33, 29, 35, 23, 40, 29, 44, 37, 44, 44, 39, 47, 31});
            break;
        case Pack:
            path(silver, {15, 24, 24, 23, 26, 16, 38, 16, 40, 23, 49, 24, 47, 46, 17, 46});
            path(shadow, {28, 23, 29, 19, 35, 19, 36, 23});
            path(shadow, {18, 29, 32, 35, 46, 29, 46, 33, 32, 39, 18, 33});
            path(garnet, {32, 30, 36, 35, 32, 41, 28, 35});
            break;
        case Sheet:
            path(silver,{12,50,14,44,26,38,26,34,22,28,22,19,26,14,32,12,38,14,42,19,
                         42,28,38,34,38,38,50,44,52,50});
            path(steel,{32,14,39,19,39,28,35,34,32,35});
            path(shadow,{25,39,32,43,39,39,32,48});
            break;
        case Console:
        case Terminal:
            if (id == Terminal) {
                path(silver, {13, 18, 51, 18, 51, 43, 35, 43, 35, 46, 43, 46,
                              43, 49, 21, 49, 21, 46, 29, 46, 29, 43, 13, 43});
                path(shadow, {16, 21, 48, 21, 48, 40, 16, 40});
            }
            path(silver, {20, 23, 32, 30, 20, 39, 20, 34, 26, 30, 20, 27});
            path(garnet, {32, 35, 44, 35, 44, 38, 32, 38});
            break;
        case Pause:
            path(silver, {23, 18, 29, 20, 29, 44, 23, 46});
            path(silver, {35, 20, 41, 18, 41, 46, 35, 44});
            break;
        case Knob:
            path(garnet, {32, 15, 44, 32, 32, 49, 20, 32});
            path(silver, {32, 22, 35, 32, 32, 42, 29, 32});
            break;
        case View: // Eye, split iris and reflected light.
            path(silver, {10,32, 19,23, 32,18, 45,23, 54,32, 44,40, 32,46, 20,41});
            path(shadow, {15,32, 24,26, 32,23, 41,26, 49,32, 40,38, 32,41, 23,37});
            path(garnet, {24,32, 27,25, 33,23, 40,30, 39,36, 32,41, 26,37});
            path(silver, {31,25, 35,31, 32,39, 30,33});
            path(glint, {35,26, 39,29, 36,31});
            break;
        case Back:
            path(silver, {14, 32, 32, 16, 32, 26, 49, 26, 49, 37, 32, 37, 32, 48});
            break;
        case Keyboard:
            path(silver, {10, 19, 54, 19, 54, 46, 10, 46});
            path(shadow, {13, 22, 51, 22, 51, 43, 13, 43});
            for (int row = 0; row < 2; ++row)
                for (int col = 0; col < 5; ++col) {
                    const int x = 16 + 7 * col, y = 25 + 6 * row;
                    path(silver, {x,y, x+4,y, x+4,y+3, x,y+3});
                }
            path(silver, {22, 38, 43, 38, 43, 40, 22, 40});
            break;
        case Submit:
            path(silver, {43, 17, 49, 17, 49, 36, 27, 36, 27, 44, 13, 32, 27, 20,
                          27, 29, 43, 29});
            break;
        default:
            break;
        }
        for (unsigned y = 0; y < tile; ++y)
            for (unsigned x = 0; x < tile; ++x) {
                auto& dst = pixels[(atlas_row(static_cast<Icon>(id), state) * tile + y) * side + id % kArtColumns * tile + x];
                for (int c = 0; c < 4; ++c) {
                    int sum = 0;
                    for (int dy = 0; dy < 2; ++dy)
                        for (int dx = 0; dx < 2; ++dx)
                            sum += art[(2 * y + dy) * n + 2 * x + dx][c];
                    dst[c] = static_cast<unsigned char>(sum / 4);
                }
            }
    }
    return pixels;
}

inline auto make_atlas(rhi::Device& device) {
    const auto pixels = atlas_pixels();
    const auto mip = std::as_bytes(std::span(pixels));
    return device.create_texture({kArtTile * kArtColumns, kArtTile * kArtRows * kArtStates, 1,
                                  rhi::Format::RGBA8_UNorm, false}, std::span(&mip, 1));
}
} // namespace openbl::app::touch
