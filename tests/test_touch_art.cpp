#include <doctest/doctest.h>
#include "../src/app/touch_art.hpp"

using namespace openbl::app::touch;

namespace {
const auto& art() {
    static const auto pixels = atlas_pixels();
    return pixels;
}
Ink pixel(Icon icon, ButtonState state, unsigned x, unsigned y) {
    return art()[(atlas_row(icon, state) * kArtTile + y) * kArtTile * kArtColumns +
                 static_cast<unsigned>(icon) % kArtColumns * kArtTile + x];
}
bool same_tile(Icon icon, ButtonState a, ButtonState b) {
    for (unsigned y = 0; y < kArtTile; ++y)
        for (unsigned x = 0; x < kArtTile; ++x)
            if (pixel(icon, a, x, y) != pixel(icon, b, x, y)) return false;
    return true;
}
}

TEST_CASE("Touch art: icon IDs and atlas cells stay stable") {
    static_assert(Claw == 0 && Fangs == 1 && Blood == 2 && Use == 3 && Leap == 4 && Sneak == 5);
    static_assert(Arsenal == 6 && Reload == 7 && Pack == 8 && Sheet == 9 && Console == 10 && Pause == 11);
    static_assert(Terminal == 12 && Stick == 13 && Knob == 14 && Back == 15);
    static_assert(View == 16 && Cast == 17 && Keyboard == 18 && Submit == 19 && Edit == 20 && Count == 21);
    CHECK(art().size() == kArtTile * kArtTile * kArtColumns * kArtRows * kArtStates);
    for (unsigned state = 0; state < kArtStates; ++state) {
        for (int id = 0; id < Count; ++id) {
            const auto icon = static_cast<Icon>(id);
            const auto s = static_cast<ButtonState>(state);
            CHECK(atlas_row(icon, s) < kArtRows * kArtStates);
            CHECK(pixel(icon, s, 0, 0)[3] == 0);
            CHECK(pixel(icon, s, 95, 95)[3] == 0);
        }
    }
}

TEST_CASE("Touch art: every button has distinct pressed selected and disabled visuals") {
    for (int id = 0; id < Count; ++id) {
        if (id == Stick || id == Knob) continue;
        const auto icon = static_cast<Icon>(id);
        CHECK_FALSE(same_tile(icon, ButtonState::Normal, ButtonState::Pressed));
        CHECK_FALSE(same_tile(icon, ButtonState::Normal, ButtonState::Selected));
        CHECK_FALSE(same_tile(icon, ButtonState::Normal, ButtonState::Disabled));
        CHECK_FALSE(same_tile(icon, ButtonState::Selected, ButtonState::Pressed));
    }
}

TEST_CASE("Touch art: analog art never receives the new button skin") {
    for (const auto icon : {Stick, Knob}) {
        for (const auto state : {ButtonState::Pressed, ButtonState::Selected, ButtonState::Disabled})
            CHECK(same_tile(icon, ButtonState::Normal, state));
    }
    // Original analog background is translucent purple-black, not a metal plate.
    CHECK(pixel(Stick, ButtonState::Normal, 48, 48) == Ink{11, 7, 14, 69});
}

TEST_CASE("Touch art: disabled glyphs are muted and selection has a crimson rim") {
    const auto normal = pixel(Pause, ButtonState::Normal, 38, 48);
    const auto disabled = pixel(Pause, ButtonState::Disabled, 38, 48);
    CHECK(normal[0] > disabled[0]);
    CHECK(normal[1] > disabled[1]);
    CHECK(normal[2] > disabled[2]);
    const auto rule = pixel(Pause, ButtonState::Selected, 48, 91);
    CHECK(rule[0] > 2 * rule[1]);
    CHECK(rule[0] > 2 * rule[2]);
}
