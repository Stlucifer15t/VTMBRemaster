// Standalone SDL3 event test. Link src/platform/window.cpp and SDL3. No window or game data required.
#ifdef NDEBUG
#undef NDEBUG
#endif
#include "../src/app/touch_controls.hpp"
#include "../src/app/fps_overlay.hpp"
#include <cassert>
#include <cstdio>
using namespace openbl;
using namespace openbl::app::touch;

static void check_fps_placement() {
    Controls pad;
    for (auto [w, h] : {std::pair{600.f, 270.f}, {800.f, 360.f}, {1200.f, 540.f}, {1280.f, 720.f},
                        {1440.f, 1080.f}, {2400.f, 1080.f}, {2520.f, 1080.f}}) {
        for (auto mode : {Controls::Play, Controls::Computer}) {
            for (bool custom : {false, true}) {
                pad.custom_layout = {};
                if (custom) {
                    pad.custom_layout[8] = {.22f, .06f, 1.8f, 1.f}; // Large, relocated Pause.
                    pad.custom_layout[0] = {.41f, .06f, 1.6f, .7f};
                }
                pad.layout(mode, w / h, 0);
                const auto obstacles = pad.fps_exclusions(h);
                float cell = std::max(2.f, std::round(h / 270.f));
                const auto panel = fps_overlay_bounds(w, h, cell, 10, obstacles);
                assert(panel.w > 0 && panel.x >= 0 && panel.x + panel.w <= w);
                assert(panel.y >= 0 && panel.y + panel.h <= h);
                for (const auto& r : obstacles) {
                    assert(panel.x >= r.x + r.w || panel.x + panel.w <= r.x ||
                           panel.y >= r.y + r.h || panel.y + panel.h <= r.y);
                }
                if (mode == Controls::Play) {
                    const auto& pause = pad.buttons[8];
                    assert(pause.icon == Pause);
                    assert(panel.x >= (pause.x + pause.r) * h || panel.x + panel.w <= (pause.x - pause.r) * h ||
                           panel.y >= (pause.y + pause.r) * h || panel.y + panel.h <= (pause.y - pause.r) * h);
                }
            }
        }
    }
}

int main() {
    check_fps_placement();
    Controls pad;
    platform::Input input;
    int selected = 0;
    int assigned_slot = -1;
    auto step = [&](double now) {
        input = {};
        pad.update(
            input, now,
            [](Icon) {
                std::vector<Option> options;
                for (int i = 1; i <= 9; ++i) options.push_back({"key", "Power", i, i == 9});
                return options;
            },
            [&](Icon, const Option& o) { selected = o.level; if (o.assign) assigned_slot = o.slot; });
    };
    auto event = [&](int id, Uint32 type, float x, float y) {
        SDL_Event e{};
        e.type = type;
        e.tfinger.fingerID = id;
        e.tfinger.x = x / 2;
        e.tfinger.y = y;
        pad.event(e);
    };
    for (float aspect : {1.6f, 16.f/9, 2.f, 20.f/9}) {
        pad.layout(Controls::Play, aspect, 0);
        for (const auto& a : pad.buttons) {
            assert(std::hypot(a.x - .265f, a.y - .062f) > a.r + .048f);
            assert(std::hypot(a.x - .265f, a.y - .735f) > a.r + .148f);
            for (const auto& b : pad.buttons)
                if (&a != &b) assert(std::hypot(a.x-b.x, a.y-b.y) > a.r+b.r);
        }
    }
    pad.layout(Controls::Play, 2, 0);
    event(1, SDL_EVENT_FINGER_DOWN, .3, .6);
    event(1, SDL_EVENT_FINGER_MOTION, .3, .45);
    event(2, SDL_EVENT_FINGER_DOWN, 1, .4);
    event(2, SDL_EVENT_FINGER_MOTION, 1.1, .45);
    event(3, SDL_EVENT_FINGER_DOWN, 1.760, .854);
    step(1);
    assert(input.down("console:+forward") && input.pressed("console:+attack") && input.mouse_dx() > 120);
    step(1.1);
    assert(input.down("console:+attack") && !input.pressed("console:+attack") && input.mouse_dx() == 0);
    event(3, SDL_EVENT_FINGER_CANCELED, 0, 0);
    step(1.2);
    assert(!input.down("console:+attack") && input.down("console:+forward"));
    for (int i = 0; i < 10; ++i) pad.quick_slots.push_back({"key", "Power", i+1, false, i});
    event(4, SDL_EVENT_FINGER_DOWN, 1.743, .682);
    event(4, SDL_EVENT_FINGER_UP, 1.743, .682);
    step(1.3);
    assert(pad.picker == Blood && !input.pressed("console:vdiscipline_last"));
    auto pick = [&](float x, float y) {
        event(4, SDL_EVENT_FINGER_DOWN, x, y);
        event(4, SDL_EVENT_FINGER_UP, x, y);
        step(2);
        assert(!input.down("console:+attack") && !input.down("console:+forward"));
    };
    auto wheel_pick = [&](int index, int count) {
        const auto [x,y] = pad.wheel_point(index,count);
        pick(x,y);
    };
    wheel_pick(2,10);
    assert(pad.selected == 2 && selected == 0); // Selecting never auto-casts.
    pick(.74f,.93f); // Reassign slot 3.
    assert(pad.assigning && pad.selected_slot == 2);
    pick(1.45f,.93f);
    assert(pad.page == 1);
    wheel_pick(3,6); // Clear + nine powers: page two's fourth is power 9.
    assert(pad.selected == 9 && selected == 0);
    pick(1,.93f);
    assert(selected == 9 && assigned_slot == 2 && !pad.assigning && pad.picker == Blood);
    pick(1.26f,.93f);
    assert(selected == 3 && pad.picker == Count); // Actual slots supplied by caller.
    pick(1.890f,.692f);
    assert(pad.picker == Arsenal);
    wheel_pick(1,10);
    pick(1.26f,.93f);
    assert(selected == 2 && pad.picker == Count);
    pick(.476f,.728f);
    assert(pad.activate);
    step(2.1);
    assert(!pad.activate);
    pad.active = true;
    pick(.476f,.728f);
    assert(pad.activate);
    pick(1.743f,.682f);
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
    event(6, SDL_EVENT_FINGER_DOWN, 1.596, .721);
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
    event(13, SDL_EVENT_FINGER_DOWN, .370, .062);
    step(15);
    assert(pad.change_view);
    step(15.1);
    assert(!pad.change_view);
    pad.clear();
    pad.custom_layout[0] = {.5f, .5f, 1.5f, .3f};
    pad.layout(Controls::Play, 2, 0);
    assert(pad.buttons[0].x == 1.f && pad.buttons[0].y == .5f);
    assert(std::abs(pad.buttons[0].r - .129f) < .0001f);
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
    // The computer toolbar always shows Keyboard, Enter, Hack and Exit. Hack
    // only acts while a password is asked and no hack is already under way.
    // Taps set their own flags and never leak Ctrl-C (or movement) into input.
    auto tap_at = [&](float x, float y, double at) {
        event(31, SDL_EVENT_FINGER_DOWN, x, y);
        step(at);
    };
    pad.terminal_can_hack = false;
    pad.terminal_hacking = false;
    pad.layout(Controls::Computer, 2, 0);
    assert(pad.buttons.size() == 4);
    tap_at(.20f, .085f, 19);
    assert(pad.show_keyboard && !pad.submit_terminal && !pad.hack_terminal && !pad.exit_terminal);
    assert(!input.pressed(platform::Key::Ctrl) && !input.pressed(platform::Key::C) &&
           !input.down("console:+forward") && input.mouse_dx() == 0);
    step(19.1);
    assert(!pad.show_keyboard);
    // Labels and rectangular backgrounds are tappable, not just the glyph.
    tap_at(.08f, .17f, 19.11);
    assert(pad.show_keyboard);
    tap_at(.20f, .195f, 19.12);
    assert(!pad.show_keyboard); // Just below the visible rectangle.
    pad.keyboard_visible = true;
    tap_at(.20f, .085f, 19.13);
    assert(pad.hide_keyboard && !pad.show_keyboard);
    pad.keyboard_visible = false;
    tap_at(1.f,.7f,19.14); // Terminal input area explicitly brings typing back.
    assert(pad.show_keyboard && !pad.hide_keyboard);
    tap_at(.49f, .085f, 19.2);
    assert(pad.submit_terminal && !pad.show_keyboard && !pad.hack_terminal && !pad.exit_terminal);
    tap_at(.78f, .085f, 19.3); // Visible but inert until a password is asked.
    assert(!pad.hack_terminal && !input.pressed(platform::Key::Ctrl) && !input.pressed(platform::Key::C));
    pad.terminal_can_hack = true;
    pad.layout(Controls::Computer, 2, 0);
    assert(pad.buttons.size() == 4);
    bool has_hack = false;
    for (const auto& b : pad.buttons) has_hack = has_hack || b.icon == Terminal;
    assert(has_hack);
    tap_at(.78f, .085f, 19.4);
    assert(pad.hack_terminal && !input.pressed(platform::Key::Ctrl) && !input.pressed(platform::Key::C) &&
           !input.pressed("CTRL") && !input.down("console:+forward"));
    pad.terminal_hacking = true;
    pad.layout(Controls::Computer, 2, 0);
    tap_at(.78f, .085f, 19.5); // Already hacking: shown, but inert.
    assert(!pad.hack_terminal);
    event(32, SDL_EVENT_FINGER_DOWN, 1.0f, .4f);
    event(32, SDL_EVENT_FINGER_MOTION, 1.1f, .5f);
    step(19.51);
    assert(input.mouse_dx() == 0 && input.mouse_dy() == 0 && pad.fingers.empty());
    pad.terminal_can_hack = false;
    pad.terminal_hacking = false;
    pad.layout(Controls::Computer, 2, 0);
    tap_at(1.85f, .085f, 19.6);
    assert(pad.exit_terminal && !pad.hack_terminal && !input.pressed(platform::Key::Escape));
    // Outside Computer mode the toolbar is not there at all.
    pad.terminal_can_hack = true;
    pad.layout(Controls::Play, 2, 0);
    for (const auto& b : pad.buttons) assert(b.icon != Keyboard && b.icon != Submit);
    tap_at(.20f, .30f, 19.7);
    assert(!pad.show_keyboard && !pad.submit_terminal && !pad.hack_terminal && !pad.exit_terminal);
    pad.terminal_can_hack = false;
    pad.layout(Controls::Hidden, 2, 0);
    step(19.8);
    assert(!pad.hack_terminal && !pad.show_keyboard);
    // Edit the real HUD: no attack/look, pinch has bounded scale, Cancel
    // restores all values, Save returns the layout for config persistence.
    pad.custom_layout = {};
    pad.layout(Controls::Play, 2, 0);
    tap_at(.265f,.062f,20);
    assert(pad.editor.active && !input.down("console:+attack"));
    event(41,SDL_EVENT_FINGER_DOWN,1.760f,.854f);
    event(41,SDL_EVENT_FINGER_MOTION,1.5f,.55f);
    step(20.1);
    assert(pad.editor.selected == 0 && pad.editor.draft[0].x < .8f);
    assert(!input.down("console:+attack") && input.mouse_dx() == 0);
    event(42,SDL_EVENT_FINGER_DOWN,1.6f,.55f);
    event(42,SDL_EVENT_FINGER_MOTION,1.68f,.55f);
    step(20.2);
    assert(pad.editor.draft[0].size > 1.7f && pad.editor.draft[0].size <= 1.8f);
    event(41,SDL_EVENT_FINGER_UP,1.5f,.55f);
    event(42,SDL_EVENT_FINGER_UP,1.68f,.55f);
    step(20.3);
    tap_at(.8f,.95f,20.4);
    assert(pad.editor.draft[0].opacity < .4f);
    tap_at(1.59f,.93f,20.5);
    assert(!pad.editor.active && !pad.layout_saved && pad.custom_layout[0] == game::TouchButtonLayout{});
    tap_at(.265f,.062f,21);
    event(43,SDL_EVENT_FINGER_DOWN,1.760f,.854f);
    event(43,SDL_EVENT_FINGER_MOTION,1.5f,.55f);
    step(21.1);
    tap_at(1.87f,.93f,21.2);
    assert(pad.layout_saved && !pad.editor.active && pad.custom_layout[0].x < .8f);
    step(21.3);
    assert(!pad.layout_saved && !input.down("console:+attack"));
    // Pause is an edge press: opening the menu must not also trigger an attack,
    // and keeping the finger down must not toggle the menu again.
    pad.clear();
    pad.layout(Controls::Play, 2, 0);
    const auto pause = std::find_if(pad.buttons.begin(), pad.buttons.end(),
                                    [](const auto& b) { return b.icon == Pause; });
    assert(pause != pad.buttons.end());
    event(51, SDL_EVENT_FINGER_DOWN, pause->x, pause->y);
    step(22);
    assert(input.pressed(platform::Key::Escape));
    assert(!input.pressed(platform::MouseButton::Left) && !input.pressed("console:+attack"));
    step(22.1);
    assert(!input.pressed(platform::Key::Escape));
    event(51, SDL_EVENT_FINGER_UP, pause->x, pause->y);
    step(22.2);
    assert(!input.pressed(platform::Key::Escape) && !input.pressed("console:+attack"));
    // A UI click consumed by a menu cannot remain as +attack for the game.
    platform::Input click;
    click.press(platform::MouseButton::Left);
    click.hold("MOUSE2");
    assert(click.pressed(platform::MouseButton::Left) && click.pressed("MOUSE1") && click.down("MOUSE1"));
    click.consume_left_click();
    assert(!click.pressed(platform::MouseButton::Left) && !click.pressed("MOUSE1") && !click.down("MOUSE1"));
    assert(click.down("MOUSE2"));
    puts("touch regression passed");
}
