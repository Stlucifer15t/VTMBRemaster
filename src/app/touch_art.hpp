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
    Count
};

// A single RGBA atlas, drawn once at startup. Coordinates in the silhouettes
// are in a 64-unit engraving; coverage is sampled at twice the output density.
inline auto make_atlas(rhi::Device& device) {
    constexpr unsigned tile = 96, side = tile * 4;
    using Ink = std::array<unsigned char, 4>;
    constexpr Ink silver{248, 238, 219, 255}, shadow{23, 14, 22, 255}, garnet{209, 25, 53, 255},
        glint{255, 173, 161, 255}, steel{149, 145, 155, 255};
    std::vector<Ink> pixels(side * tile * 5);
    for (int id = 0; id < Count; ++id) {
        constexpr int n = tile * 2;
        std::vector<Ink> art(n * n);
        for (int y = 0; y < n; ++y)
            for (int x = 0; x < n; ++x) {
                float u = (x + 0.5f) / 3 - 32, v = (y + 0.5f) / 3 - 32;
                float r = std::hypot(u, v);
                auto& c = art[y * n + x];
                if (r > 30)
                    continue;
                if (id == Stick) {
                    c = r > 29 ? Ink{212, 199, 187, 148} : Ink{11, 7, 14, 69};
                    if (r > 24 && r < 28 && std::min(std::abs(u), std::abs(v)) < 1)
                        c = silver;
                    continue;
                }
                const bool major = id == Claw || id == Fangs || id == Blood;
                // Faceted dark enamel, warm bevel and four inset ruby studs.
                const float a = std::abs(u), b = std::abs(v);
                const float edge = major ? r : std::max({a, b, (a+b)*.707107f}) * 1.06f;
                if (edge > 29.7f) continue;
                const float shine = std::clamp(.47f - (u + v) / 83 + .19f*std::cos(.22f*u), 0.f, 1.f);
                const auto gold = static_cast<unsigned char>(90 + 159*shine);
                const Ink bevel{gold, static_cast<unsigned char>(gold*.83f), static_cast<unsigned char>(gold*.63f), 244};
                const auto wine = static_cast<unsigned char>((major ? 76 : 32) * (1.f - r/36) + 12);
                c = {wine, 9, 18, 196};
                if (edge > 28.8f) c = shadow;
                else if (edge > 27.f) c = bevel;
                else if (edge > 25.5f) c = shadow;
                else if (edge > 24.6f) c = major ? garnet : steel;
                const float stud = std::min(a,b) + std::abs(std::max(a,b) - 26);
                if (stud < 3.6f) c = bevel;
                if (stud < 2.3f) c = v < -26 ? glint : garnet;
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
                        art[row * n + x] = ink;
            }
        };
        switch (id) {
        case Claw: // Splayed talons, an open palm and a slashed cuff.
            path(silver, {20, 47, 21, 39, 16, 30, 12, 28, 16, 25, 21, 28, 25, 33, 22, 21, 23, 15,
                          27, 12, 26, 19, 30, 29, 30, 16, 34, 10, 37, 11, 34, 17, 35, 29, 40, 17,
                          46, 14, 43, 20, 39, 32, 46, 25, 52, 25, 47, 29, 41, 39, 35, 44, 34, 51});
            path(shadow, {24, 35, 31, 32, 37, 33, 30, 35, 27, 40});
            path(garnet, {18, 47, 36, 43, 33, 48, 23, 51});
            break;
        case Fangs:
            path(garnet, {10, 27, 24, 19, 32, 22, 40, 19, 54, 27, 46, 39, 37, 46, 27, 46, 18, 39});
            path(shadow, {12, 28, 32, 26, 52, 28, 39, 41, 25, 41});
            path(silver,
                 {14, 28, 50, 28, 45, 31, 41, 45, 39, 31, 34, 32, 32, 30, 30, 32, 25, 31, 23, 45, 19, 31});
            path(glint, {25, 42, 32, 43, 39, 42, 34, 45, 30, 45});
            break;
        case Blood:
            path(silver,
                 {32, 10, 37, 21, 45, 33, 46, 39, 43, 46, 37, 51, 29, 52, 21, 48, 17, 40, 19, 32, 28, 20});
            path(garnet,
                 {32, 15, 36, 24, 43, 34, 44, 39, 41, 45, 36, 49, 29, 50, 23, 46, 20, 40, 21, 33, 29, 22});
            path(glint, {23, 38, 25, 32, 30, 26, 26, 37, 27, 44, 24, 42});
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
            path(steel, {15, 14, 24, 18, 44, 39, 48, 35, 50, 38, 46, 42, 51,
                         48, 47, 51, 41, 46, 37, 50, 34, 47, 38, 43, 17, 22});
            path(silver, {49, 13, 46, 23, 25, 43, 29, 48, 26, 50, 22, 46, 16,
                          52, 12, 48, 18, 42, 14, 38, 17, 35, 21, 39, 40, 17});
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
            path(silver, {15, 19, 29, 15, 32, 19, 35, 15, 49, 19, 47, 44, 36, 46, 32, 50, 28, 46, 17, 44});
            path(shadow, {19, 22, 30, 20, 31, 44, 20, 41});
            path(shadow, {34, 20, 45, 22, 44, 41, 34, 44});
            path(garnet, {36, 20, 40, 21, 40, 34, 38, 31, 36, 34});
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
        default:
            break;
        }
        for (unsigned y = 0; y < tile; ++y)
            for (unsigned x = 0; x < tile; ++x) {
                auto& dst = pixels[(id / 4 * tile + y) * side + id % 4 * tile + x];
                for (int c = 0; c < 4; ++c) {
                    int sum = 0;
                    for (int dy = 0; dy < 2; ++dy)
                        for (int dx = 0; dx < 2; ++dx)
                            sum += art[(2 * y + dy) * n + 2 * x + dx][c];
                    dst[c] = static_cast<unsigned char>(sum / 4);
                }
            }
    }
    const auto mip = std::as_bytes(std::span(pixels));
    return device.create_texture({side, tile * 5, 1, rhi::Format::RGBA8_UNorm, false}, std::span(&mip, 1));
}
} // namespace openbl::app::touch
