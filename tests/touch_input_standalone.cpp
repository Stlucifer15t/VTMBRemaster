// Standalone SDL3 event test. Link src/platform/window.cpp and SDL3. No window or game data required.
#ifdef NDEBUG
#undef NDEBUG
#endif
#include "../src/app/touch_controls.hpp"
#include <cassert>
#include <cstdio>
using namespace openbl;
using namespace openbl::app::touch;
int main() {
    Controls pad;
    platform::Input input;
    int selected = 0;
    auto step = [&](double now) {
        input = {};
        pad.update(
            input, now,
            [](Icon) {
                std::vector<Option> options;
                for (int i = 1; i <= 9; ++i) options.push_back({"key", "Power", i, i == 9});
                return options;
            },
            [&](Icon, const Option& o) { selected = o.level; });
    };
    auto event = [&](int id, Uint32 type, float x, float y) {
        SDL_Event e{};
        e.type = type;
        e.tfinger.fingerID = id;
        e.tfinger.x = x / 2;
        e.tfinger.y = y;
        pad.event(e);
    };
    pad.layout(Controls::Play, 2, 0);
    event(1, SDL_EVENT_FINGER_DOWN, .3, .6);
    event(1, SDL_EVENT_FINGER_MOTION, .3, .45);
    event(2, SDL_EVENT_FINGER_DOWN, 1, .4);
    event(2, SDL_EVENT_FINGER_MOTION, 1.1, .45);
    event(3, SDL_EVENT_FINGER_DOWN, 1.78, .7);
    step(1);
    assert(input.down("console:+forward") && input.pressed("console:+attack") && input.mouse_dx() > 120);
    step(1.1);
    assert(input.down("console:+attack") && !input.pressed("console:+attack") && input.mouse_dx() == 0);
    event(3, SDL_EVENT_FINGER_CANCELED, 0, 0);
    step(1.2);
    assert(!input.down("console:+attack") && input.down("console:+forward"));
    event(4, SDL_EVENT_FINGER_DOWN, 1.712, .501);
    event(4, SDL_EVENT_FINGER_UP, 1.712, .501);
    step(1.3);
    assert(pad.picker == Blood && !input.pressed("console:vdiscipline_last"));
    auto pick = [&](float x, float y) {
        event(4, SDL_EVENT_FINGER_DOWN, x, y);
        event(4, SDL_EVENT_FINGER_UP, x, y);
        step(2);
        assert(!input.down("console:+attack") && !input.down("console:+forward"));
    };
    pick(1.5f,.71f);
    assert(pad.page == 1);
    pick(.7f,.42f);
    assert(pad.selected == 8 && selected == 0);
    pick(1,.85f);
    assert(selected == 9 && pad.picker == Count);
    pick(1.507f,.423f);
    assert(pad.picker == Arsenal);
    pick(1.27f,.25f);
    pick(1,.85f);
    assert(selected == 2 && pad.picker == Count);
    pick(1.423f,.661f);
    assert(pad.activate);
    step(2.1);
    assert(!pad.activate);
    pad.active = true;
    pick(1.423f,.661f);
    assert(pad.activate);
    pick(1.712f,.501f);
    pick(.1f,.4f);
    assert(pad.picker == Count && selected == 2);
    pad.layout(Controls::Dialogue, 2, 3);
    event(5, SDL_EVENT_FINGER_DOWN, 1, .16);
    step(3);
    assert(pad.buttons.empty() && !input.pressed(platform::Key::Num2) && !input.down("console:+forward"));
    pad.layout(Controls::Hidden, 2, 0);
    step(4);
    assert(pad.fingers.empty());
    pad.layout(Controls::Play, 2, 0);
    event(6, SDL_EVENT_FINGER_DOWN, 1.6, .63);
    step(5);
    assert(input.down("console:+feed"));
    event(6, SDL_EVENT_WINDOW_FOCUS_LOST, 0, 0);
    step(6);
    assert(!input.down("console:+feed"));
    pad.layout(Controls::Cinema, 2, 0);
    event(1, SDL_EVENT_FINGER_DOWN, 1.8, .09);
    step(7);
    step(7.95);
    assert(!pad.skip);
    step(8.01);
    assert(pad.skip);
    step(8.1);
    assert(!pad.skip);
    event(1, SDL_EVENT_FINGER_DOWN, 1.8, .09);
    event(1, SDL_EVENT_FINGER_MOTION, 1, .5);
    step(9);
    step(10.1);
    assert(!pad.skip);
    pad.layout(Controls::Hint, 2, 0);
    auto tap = [&](double at) {
        event(2, SDL_EVENT_FINGER_DOWN, 1.78, .7);
        event(2, SDL_EVENT_FINGER_UP, 1.78, .7);
        step(at);
        assert(!input.down("console:+attack"));
    };
    tap(11);
    assert(!pad.dismiss);
    tap(11.5);
    assert(!pad.dismiss);
    tap(11.7);
    assert(pad.dismiss);
    step(12);
    assert(!pad.dismiss);
    pad.layout(Controls::Dialogue, 2, 3);
    pad.reply_rows = {{.2f, .60f, .6f, .08f}, {.2f, .68f, .6f, .14f}};
    event(11, SDL_EVENT_FINGER_DOWN, 1.1, .78);
    step(13);
    assert(input.pressed(platform::Key::Num2) && !input.down("console:+attack"));
    event(12, SDL_EVENT_FINGER_DOWN, .1, .78);
    step(14);
    assert(!input.pressed(platform::Key::Num2));
    pad.layout(Controls::Play, 2, 0);
    event(13, SDL_EVENT_FINGER_DOWN, 1.486, .088);
    step(15);
    assert(pad.change_view);
    step(15.1);
    assert(!pad.change_view);
    pad.clear();
    pad.custom_layout[0] = {.5f, .5f, 1.5f, .3f};
    pad.layout(Controls::Play, 2, 0);
    assert(pad.buttons[0].x == 1.f && pad.buttons[0].y == .5f);
    assert(std::abs(pad.buttons[0].r - .1695f) < .0001f);
    assert(pad.buttons[0].opacity == .3f);
    event(21, SDL_EVENT_FINGER_DOWN, 1.12f, .5f);
    step(16);
    assert(input.down("console:+attack")); // Drawn size and hitbox change together.
    pad.clear();
    pad.swipe_gain = 1;
    event(22, SDL_EVENT_FINGER_DOWN, .95f, .20f);
    event(22, SDL_EVENT_FINGER_MOTION, 1.05f, .20f);
    step(17);
    const float normal = input.mouse_dx();
    assert(normal > 100);
    pad.clear();
    pad.swipe_gain = 2;
    event(23, SDL_EVENT_FINGER_DOWN, .95f, .20f);
    event(23, SDL_EVENT_FINGER_MOTION, 1.05f, .20f);
    step(18);
    assert(std::abs(input.mouse_dx() - normal * 2) < .01f);
    puts("touch regression passed");
}
