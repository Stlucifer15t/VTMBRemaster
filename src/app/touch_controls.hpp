#pragma once
#include "openbl/platform/window.hpp"
#include "openbl/render/ui_renderer.hpp"
#include "openbl/game/touch_layout.hpp"
#include "touch_art.hpp"
#include "touch_editor.hpp"
#include "touch_wheel.hpp"
#include <SDL3/SDL.h>
#include <map>
#include <string>

namespace openbl::app::touch {
struct Controls {
    enum Mode { Hidden, Play, Dialogue, Computer, Panel, Hint, Cinema } mode = Hidden;
    struct Button {
        Icon icon;
        float x, y, r;
        float opacity = 1;
    };
    struct Finger {
        Button button;
        float x, y;
        double began;
    };
    using Id = std::pair<SDL_TouchID, SDL_FingerID>;
    std::map<Id, Finger> fingers;
    std::vector<SDL_Event> events;
    std::vector<Button> buttons;
    Wheel wheel;
    std::optional<Id> wheel_finger;
    std::unique_ptr<rhi::Texture> atlas;
    float width = 2;
    float swipe_gain = 1;
    game::TouchLayout custom_layout{};
    LayoutEditor editor;
    bool layout_saved = false;
    bool crouch = false, hack = false;
    bool terminal_can_hack = false, terminal_hacking = false, keyboard_visible = false;
    bool show_keyboard = false, hide_keyboard = false, submit_terminal = false, hack_terminal = false, exit_terminal = false;
    bool activate = false, active = false;
    std::string equipped_pack, quick_label;
    void close_picker() {
        wheel = {};
        wheel_finger.reset();
    }
    unsigned directions = 0;
    void event(const SDL_Event& e) {
        switch (e.type) {
        case SDL_EVENT_FINGER_DOWN:
        case SDL_EVENT_FINGER_MOTION:
        case SDL_EVENT_FINGER_UP:
        case SDL_EVENT_FINGER_CANCELED:
        case SDL_EVENT_WINDOW_FOCUS_LOST:
        case SDL_EVENT_WILL_ENTER_BACKGROUND:
            events.push_back(e);
            break;
        }
    }
    std::vector<render::UiRect> reply_rows;
    bool change_view = false;
    bool dismiss = false, skip = false, hint_ready = true;
    double last_tap = -1;
    float tap_x = 0, tap_y = 0;
    bool inside_skip(float x, float y) const {
        return x >= width - .51f && x <= width - .035f && y >= .035f && y <= .155f;
    }
    static render::UiRect terminal_button_rect(const Button& b) {
        return {b.x - .135f, .02f, .27f, .17f};
    }
    // Use the same resolved positions as draw(), including overrides from
    // saved layouts. The fixed Edit button has a slightly larger touch area.
    auto fps_exclusions(float h) const {
        std::array<render::UiRect, game::kTouchButtons.size() + 1> rects{};
        if (wheel.icon != Count) {
            // Reserve the header, the central preview, the navigation row
            // and each visible item's hit area in place of the hidden pad.
            static_assert(game::kTouchButtons.size() + 1 >= Wheel::max_items + 3);
            const float cx = width * .5f;
            const float title = h < 260 ? .24f : .16f;
            rects[0] = {(cx - title) * h, 0, (.62f + title) * h, .115f * h};
            if (wheel.icon == Blood) rects[1] = {(cx - .24f) * h, .31f * h, .48f * h, .31f * h};
            if (wheel.items.empty()) rects[1] = {(cx - .4f) * h, .35f * h, .8f * h, .25f * h};
            rects[2] = {(cx - .55f) * h, .865f * h, 1.1f * h, .135f * h};
            for (int i = 0; i < wheel.visible(); ++i) {
                const auto r = wheel.item_rect(width, i);
                rects[3 + static_cast<std::size_t>(i)] = {r.x * h, r.y * h, r.w * h, r.h * h};
            }
            return rects;
        }
        for (std::size_t i = 0; i < buttons.size() && i < game::kTouchButtons.size(); ++i) {
            const auto& b = buttons[i];
            const auto r = mode == Computer ? terminal_button_rect(b)
                                            : render::UiRect{b.x - b.r, b.y - b.r, 2 * b.r, 2 * b.r};
            rects[i] = {r.x * h, r.y * h, r.w * h, r.h * h};
        }
        if (mode == Play) {
            rects.back() = editor.active ? render::UiRect{(width * .5f - .42f) * h, 0, .84f * h, .055f * h}
                                         : render::UiRect{(.265f - .048f) * h, (.062f - .048f) * h, .096f * h, .096f * h};
        }
        return rects;
    }
    bool contains(const Button& b, float x, float y) const {
        if (mode != Computer)
            return std::hypot(x - b.x, y - b.y) <= b.r;
        const auto r = terminal_button_rect(b);
        return x >= r.x && x < r.x + r.w && y >= r.y && y < r.y + r.h;
    }
    void clear() {
        last_tap = -1;
        dismiss = skip = false;
        fingers.clear();
        close_picker();
        activate = false;
        show_keyboard = hide_keyboard = submit_terminal = hack_terminal = exit_terminal = false;
        crouch = false;
        directions = 0;
    }
    void layout(Mode next, float aspect, int) {
        if (mode != next || std::abs(width - aspect) > 0.02f)
            clear();
        if (next != Play && editor.active) editor.finish(false);
        mode = next;
        width = aspect;
        buttons.clear();
        if (mode == Computer) {
            buttons.push_back({Keyboard, .20f, .085f, .072f});
            buttons.push_back({Submit, .49f, .085f, .072f});
            // Keep Hack visible while the computer is open. It is disabled by
            // the input handler until a password prompt can actually be hacked.
            buttons.push_back({Terminal, .78f, .085f, .072f});
            buttons.push_back({Back, width - .15f, .085f, .072f});
        } else if (mode == Panel) {
            buttons.push_back({Back, width - 0.09f, 0.09f, 0.068f});
        } else if (mode == Play) {
            const Icon icons[] = {Claw, Fangs, Blood, hack ? Terminal : Use, Leap, Sneak, Arsenal, Reload,
                                  Pause, Pack, Sheet, Console, View, Cast};
            static_assert(std::size(icons) == game::kTouchButtons.size());
            for (std::size_t i = 0; i < game::kTouchButtons.size(); ++i) {
                const auto b = game::place_touch_button(i, editor.active ? editor.draft[i] : custom_layout[i], width);
                buttons.push_back({icons[i], b.x, b.y, b.radius, b.opacity});
            }
        }
    }
    static const char* action(Icon icon) {
        switch (icon) {
        case Claw:
            return "+attack";
        case Fangs:
            return "+feed";
        case Use:
        case Terminal:
            return "+use";
        case Leap:
            return "+jump";
        case Sneak:
            // The simulation toggles stance on the rising edge. A second
            // touch-side toggle would swallow every other tap.
            return "+duck";
        case Reload:
            return "+reload";
        case Pack:
            return "slot6";
        case Sheet:
            return "+chareditor";
        case Console:
            return "toggleconsole";
        default:
            return nullptr;
        }
    }
    static void send(platform::Input& input, const char* cmd, bool edge) {
        const auto name = std::string("console:") + cmd;
        if (edge)
            input.press(name);
        else
            input.hold(name);
    }
    template <class List, class Select>
    void update(platform::Input& input, double now, List list, Select select) {
        using platform::Key;
        activate = change_view = false;
        layout_saved = false;
        dismiss = skip = false;
        show_keyboard = hide_keyboard = submit_terminal = hack_terminal = exit_terminal = false;
        if (wheel.icon != Count && input.pressed(Key::Escape)) {
            close_picker();
            events.clear();
            input = {};
            return;
        }
        for (const auto& e : events) {
            if (editor.active) {
                editor.event(e, width);
                if (!editor.active) {
                    layout_saved = editor.result == 1;
                    custom_layout = editor.draft;
                    fingers.clear(); directions = 0;
                    break; // No editor gesture may become an attack/selection.
                }
                continue;
            }
            if (e.type == SDL_EVENT_WINDOW_FOCUS_LOST || e.type == SDL_EVENT_WILL_ENTER_BACKGROUND) {
                clear();
                continue;
            }
            if (mode == Hidden)
                continue;
            auto& t = e.tfinger;
            Id id{t.touchID, t.fingerID};
            float x = t.x * width, y = t.y;
            if (mode == Play && wheel.icon == Count && e.type == SDL_EVENT_FINGER_DOWN &&
                std::hypot(x - .265f, y - .062f) <= .048f) {
                clear(); editor.open(custom_layout); continue;
            }
            if (wheel.icon != Count) {
                const int hit = wheel.hit(width, x, y);
                if (e.type == SDL_EVENT_FINGER_DOWN && !wheel_finger) {
                    wheel_finger = id;
                    wheel.pressed = hit;
                } else if (wheel_finger == id) {
                    if (e.type == SDL_EVENT_FINGER_CANCELED) {
                        wheel_finger.reset();
                        wheel.pressed = Wheel::none;
                    } else if (e.type == SDL_EVENT_FINGER_MOTION && wheel.pressed >= 0 && hit >= 0) {
                        wheel.pressed = hit;
                    } else if (e.type == SDL_EVENT_FINGER_UP) {
                        wheel_finger.reset();
                        if (auto pick = wheel.release(hit)) {
                            select(wheel.icon, *pick);
                            close_picker();
                        }
                        if (wheel.icon == Count) break; // No input from the closing batch reaches gameplay.
                    }
                }
                continue;
            }
            if (mode == Dialogue && e.type == SDL_EVENT_FINGER_DOWN) {
                bool hit = false;
                for (std::size_t i = 0; i < reply_rows.size() && i < 9; ++i) {
                    const auto& row = reply_rows[i];
                    if (t.x >= row.x && t.x < row.x + row.w && y >= row.y && y < row.y + row.h) {
                        input.press(static_cast<Key>(static_cast<int>(Key::Num1) + static_cast<int>(i)));
                        hit = true;
                        break;
                    }
                }
                if (hit) continue;
            }
            if (mode == Cinema || mode == Hint) {
                if (mode == Hint && !hint_ready) {
                    last_tap = -1;
                    fingers.clear();
                    continue;
                }
                if (e.type == SDL_EVENT_FINGER_DOWN) {
                    if (!fingers.empty()) {
                        clear(); // A pinch is neither a tap nor a hold.
                    } else if (mode == Hint || inside_skip(x, y)) {
                        fingers[id] = {{Count, x, y, 0}, x, y, now};
                    } else {
                        last_tap = -1;
                    }
                } else if (auto it = fingers.find(id); it != fingers.end()) {
                    const auto& f = it->second;
                    if (e.type == SDL_EVENT_FINGER_CANCELED ||
                        (mode == Cinema ? !inside_skip(x, y) : std::hypot(x - f.x, y - f.y) > .045f)) {
                        clear();
                    } else if (e.type == SDL_EVENT_FINGER_UP) {
                        if (now - f.began <= .28 && std::hypot(x - f.x, y - f.y) <= .045f) {
                            const bool twice = last_tap >= 0 && now - last_tap <= .35 && std::hypot(x - tap_x, y - tap_y) <= .09f;
                            if (twice && mode == Hint) dismiss = true;
                            if (twice && mode == Cinema) skip = true;
                            last_tap = twice ? -1 : now;
                            tap_x = x;
                            tap_y = y;
                        } else {
                            if (mode == Cinema && now - f.began >= 1) skip = true;
                            last_tap = -1;
                        }
                        fingers.erase(it);
                    }
                }
                continue;
            }
            if (e.type == SDL_EVENT_FINGER_DOWN) {
                Button b{Count, x, y, 0};
                for (auto a : buttons)
                    if (contains(a, x, y)) {
                        b = a;
                        break;
                    }
                if (b.icon == Count && mode == Computer) {
                    // Tap the central terminal/input area, not an unrelated
                    // screen edge. Opening a computer never summons the IME.
                    if (x > width * .15f && x < width * .85f && y > .22f && y < .92f)
                        show_keyboard = true;
                    continue;
                }
                if (b.icon == Count && mode != Play)
                    continue;
                if (b.icon == Count && x < width * .42f)
                    b = {Stick, x, y, .148f};
                if (std::any_of(fingers.begin(), fingers.end(),
                                [&](auto& p) { return p.second.button.icon == b.icon; }))
                    continue;
                if (mode == Computer) {
                    // Discrete terminal actions, never held keys. In particular
                    // Hack must not leak Ctrl-C into typing or another screen.
                    if (b.icon == Keyboard) {
                        hide_keyboard = keyboard_visible;
                        show_keyboard = !keyboard_visible;
                    }
                    if (b.icon == Submit) submit_terminal = true;
                    if (b.icon == Terminal && terminal_can_hack && !terminal_hacking) hack_terminal = true;
                    if (b.icon == Back) exit_terminal = true;
                    continue;
                }
                if (b.icon == Blood || b.icon == Arsenal) {
                    fingers.clear();
                    directions = 0;
                    input = {};
                    activate = change_view = false;
                    wheel.open(b.icon, list(b.icon));
                    continue;
                }
                fingers[id] = {b, x, y, now};
                if (b.icon == Cast)
                    activate = true;
                else if (b.icon == View)
                    change_view = true;
                else if (b.icon == Pause || b.icon == Back)
                    input.press(Key::Escape);
                else if (auto cmd = action(b.icon))
                    send(input, cmd, true);
                continue;
            }
            auto it = fingers.find(id);
            if (it == fingers.end())
                continue;
            auto& f = it->second;
            auto icon = f.button.icon;
            if (e.type != SDL_EVENT_FINGER_CANCELED) {
                if (icon == Count)
                    input.touch_look((x - f.x) * 1350 * swipe_gain, (y - f.y) * 1350 * swipe_gain);
                f.x = x;
                f.y = y;
            }
            if (e.type == SDL_EVENT_FINGER_UP || e.type == SDL_EVENT_FINGER_CANCELED) {
                fingers.erase(it);
            }
        }
        events.clear();
        if (editor.active || layout_saved || editor.result == 2) {
            editor.result = 0;
            layout(mode, width, 0);
            return;
        }
        if (mode == Cinema && !fingers.empty() && now - fingers.begin()->second.began >= 1) {
            skip = true;
            last_tap = -1;
            fingers.clear();
        }
        if (wheel.icon != Count) return;
        unsigned held_directions = 0;
        for (auto& [id, f] : fingers) {
            auto icon = f.button.icon;
            if (icon == Stick) {
                float dx = f.x - f.button.x, dy = f.y - f.button.y, dist = std::hypot(dx, dy);
                if (dist < .025f)
                    continue;
                if (dist < .092f)
                    send(input, "+speed", false);
                const char* keys[] = {"+forward", "+back", "+moveleft", "+moveright"};
                float weights[] = {-dy, dy, -dx, dx};
                for (unsigned k = 0; k < 4; ++k)
                    if (weights[k] > .38f * dist) {
                        held_directions |= 1u << k;
                        send(input, keys[k], !(directions & (1u << k)));
                    }
            } else if (mode == Play &&
                       (icon == Claw || icon == Fangs || icon == Leap || icon == Use || icon == Terminal)) {
                send(input, action(icon), false);
            }
        }
        directions = held_directions;
    }
    void draw(render::UiRenderer& ui, double now) {
        if (!atlas || mode == Hidden)
            return;
        float h = ui.height();
        float old = ui.opacity();
        ui.set_opacity(1);
        auto stamp = [&](Icon icon, float x, float y, float r, ButtonState state = ButtonState::Normal) {
            ui.atlas(*atlas, {(x - r) * h, (y - r) * h, 2 * r * h, 2 * r * h},
                     {(icon % kArtColumns) / float(kArtColumns),
                      atlas_row(icon, state) / float(kArtRows * kArtStates),
                      1.f / kArtColumns, 1.f / (kArtRows * kArtStates)}, {1, 1, 1, .87f});
        };
        auto label = [&](float x, float y, std::string text, float max_width = .7f,
                         render::UiColor color = render::UiColor{.87f, .85f, .82f, 1}, bool heading = false) {
            auto font = heading ? ui.face("Vamp_Small", std::max(12, static_cast<int>(h * .034f))) : nullptr;
            // Dlg_Base's smallest scheme bucket is 15 px even at quarter
            // resolution. Pick the nearest installed size for these overlays.
            if (!font && (wheel.icon != Count || mode == Hint || mode == Cinema))
                font = ui.face("Vamp_Dialog_Base", std::max(9, static_cast<int>(std::lround(h * .0275f))), 900);
            if (!font) font = ui.face("Tahoma", std::max(10, static_cast<int>(h * .025f)));
            if (!font) font = ui.font("Dlg_Base");
            if (font) {
                if (ui.text_width(*font, text) > max_width*h) {
                    while (!text.empty() && ui.text_width(*font, text + "...") > max_width*h) text.pop_back();
                    text += "...";
                }
                auto w = ui.text_width(*font, text);
                ui.text(*font, x * h - w / 2, y * h + font->ascent() / 2, text, color);
            }
        };
        // Rectangles here are the existing drawing bounds, never hit geometry.
        auto plate = [&](render::UiRect r, ButtonState state = ButtonState::Normal) {
            r = {r.x*h, r.y*h, r.w*h, r.h*h};
            const float edge = std::max(1.f, h * .0015f);
            ui.fill(r, {.28f, .27f, .26f, .97f});
            ui.fill({r.x+edge, r.y+edge, r.w-2*edge, r.h-2*edge},
                    state == ButtonState::Pressed ? render::UiColor{.17f,.085f,.11f,.98f}
                                                  : render::UiColor{.065f,.073f,.085f,.97f});
            ui.fill({r.x+edge, r.y+edge, r.w-2*edge, edge}, {.36f,.34f,.31f,.65f});
            if (state == ButtonState::Selected || state == ButtonState::Pressed)
                ui.fill({r.x+r.w*.22f,r.y+r.h-3*edge,r.w*.56f,edge}, {.62f,.15f,.20f,1});
        };
        if (wheel.icon != Count) {
            draw_wheel(ui, wheel, width, stamp, label, plate);
            ui.set_opacity(old);
            return;
        }
        if (mode == Computer) {
            // Keep the actions above the IME and away from the terminal's
            // command line. Labelled backgrounds also enlarge the hit targets.
            for (const auto& b : buttons) {
                const char* name = b.icon == Keyboard ? (keyboard_visible ? "Hide keyboard" : "Keyboard") : b.icon == Submit ? "Enter" :
                                   b.icon == Terminal ? (terminal_hacking ? "Hacking..." : "Hack") : "Exit";
                const auto r = terminal_button_rect(b);
                const bool disabled = b.icon == Terminal && !terminal_can_hack && !terminal_hacking;
                const bool selected = (b.icon == Terminal && terminal_hacking) || (b.icon == Keyboard && keyboard_visible);
                const bool pressed = (b.icon == Submit && submit_terminal) || (b.icon == Back && exit_terminal) ||
                                     (b.icon == Terminal && hack_terminal) || (b.icon == Keyboard && (show_keyboard || hide_keyboard));
                const auto state = disabled ? ButtonState::Disabled : pressed ? ButtonState::Pressed :
                                   selected ? ButtonState::Selected : ButtonState::Normal;
                plate(r, state);
                stamp(b.icon, b.x, .072f, .049f, state);
                label(b.x, .151f, name, .7f, disabled ? render::UiColor{.46f,.46f,.47f,1}
                                                                   : render::UiColor{.87f,.85f,.82f,1});
            }
            ui.set_opacity(old);
            return;
        }
        if (mode == Hint && hint_ready) {
            plate({width * .5f - .25f, .891f, .5f, .078f});
            label(width * .5f, .93f, "Double-tap to skip", .46f);
        } else if (mode == Cinema) {
            const float left = (width - .51f) * h;
            plate({left/h, .035f, .475f, .12f});
            const float progress = fingers.empty() ? 0 : static_cast<float>(std::clamp(now - fingers.begin()->second.began, 0., 1.));
            ui.fill({left, .145f * h, .475f * h, .01f * h}, {.18f, .16f, .17f, 1});
            ui.fill({left, .145f * h, .475f * h * progress, .01f * h}, {.60f, .13f, .18f, 1});
            if (h < 260.f) {
                label(width - .2725f, .065f, "Double-tap or hold", .45f);
                label(width - .2725f, .115f, "to skip", .45f);
            } else label(width - .2725f, .09f, "Double-tap or hold to skip", .45f);
        }
        bool moving = false;
        for (auto& [id, f] : fingers)
            if (f.button.icon == Stick) {
                moving = true;
                auto b = f.button;
                stamp(Stick, b.x, b.y, b.r);
                float dx = f.x - b.x, dy = f.y - b.y, k = .108f / std::max(.108f, std::hypot(dx, dy));
                stamp(Knob, b.x + dx * k, b.y + dy * k, .065f);
            }
        if (!moving && mode == Play) {
            stamp(Stick, .265f, .735f, .148f);
            stamp(Knob, .265f, .735f, .065f);
        }
        for (const auto& b : buttons) {
            const bool pressed = std::any_of(fingers.begin(), fingers.end(),
                                             [&](auto& p) { return p.second.button.icon == b.icon; });
            const bool selected = (b.icon == Cast && active) || (b.icon == Sneak && crouch) ||
                                  (editor.active && editor.selected >= 0 &&
                                   static_cast<std::size_t>(editor.selected) == static_cast<std::size_t>(&b - buttons.data()));
            ui.set_opacity(b.opacity);
            stamp(b.icon, b.x, b.y, b.r, pressed ? ButtonState::Pressed : selected ? ButtonState::Selected : ButtonState::Normal);
        }
        ui.set_opacity(1);
        if (mode == Play && editor.active) {
            plate({width*.5f-.42f, 0, .84f, .055f});
            plate({0, .915f, width, .085f});
            label(width*.5f,.027f,"Drag / pinch to resize",.8f);
            label(.13f,.93f,"Reset",.24f);
            label(width-.41f,.93f,"Cancel",.26f);
            label(width-.13f,.93f,"Save",.24f);
            if (editor.selected >= 0) {
                const auto i = static_cast<std::size_t>(editor.selected);
                const auto& b = buttons[i];
                label(b.x, std::clamp(b.y + b.r + .025f,.17f,.84f), game::kTouchButtons[i].label, .35f);
                const float left = (width-.80f)*.5f;
                ui.fill({left*h,.95f*h,.80f*h,.008f*h},{.28f,.27f,.27f,1});
                ui.fill({(left+.80f*editor.draft[i].opacity-.008f)*h,.93f*h,.016f*h,.04f*h},{.64f,.20f,.25f,1});
                label(width*.5f,.905f,"Opacity " + std::to_string(static_cast<int>(editor.draft[i].opacity*100)) +
                      "% / Size " + std::to_string(static_cast<int>(editor.draft[i].size*100)) + "%",.85f);
            } else label(width*.5f,.93f,"Tap a control to select it",.9f);
            ui.set_opacity(old);
            return;
        }
        if (mode == Play) {
            stamp(Edit, .265f, .062f, .039f);
        }
        if (mode == Play && !quick_label.empty()) {
            auto name = quick_label;
            if (auto font = ui.font("Dlg_Base")) {
                while (!name.empty() && ui.text_width(*font, name) > .39f*h) name.pop_back();
            }
            const auto cast = std::find_if(buttons.begin(), buttons.end(), [](const auto& b) { return b.icon == Cast; });
            if (cast != buttons.end()) {
                ui.set_opacity(cast->opacity);
                label(cast->x, cast->y > .78f ? cast->y - cast->r - .03f : cast->y + cast->r + .025f, name);
            }
        }
        ui.set_opacity(old);
    }
};
} // namespace openbl::app::touch
