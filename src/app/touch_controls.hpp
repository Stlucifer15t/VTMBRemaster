#pragma once
#include "openbl/platform/window.hpp"
#include "openbl/render/ui_renderer.hpp"
#include "openbl/game/touch_layout.hpp"
#include "touch_art.hpp"
#include <SDL3/SDL.h>
#include <map>
#include <string>

namespace openbl::app::touch {
struct Option {
    std::string key, label;
    int level = 0;
    bool pack = false;
};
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
    std::vector<Option> choices;
    std::unique_ptr<rhi::Texture> atlas;
    float width = 2;
    float swipe_gain = 1;
    game::TouchLayout custom_layout{};
    bool crouch = false, hack = false;
    bool terminal_can_hack = false, terminal_hacking = false;
    bool show_keyboard = false, submit_terminal = false, hack_terminal = false, exit_terminal = false;
    Icon picker = Count;
    int page = 0, selected = -1;
    static constexpr int per_page = 6;
    bool activate = false, active = false;
    std::string equipped_pack, quick_label;
    float half_panel() const { return std::min(.69f, width * .48f); }
    int pages() const { return std::max(1, (int(choices.size()) + per_page - 1) / per_page); }
    void close_picker() {
        picker = Count;
        page = 0;
        selected = -1;
        choices.clear();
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
    bool dismiss = false, skip = false;
    double last_tap = -1;
    float tap_x = 0, tap_y = 0;
    bool inside_skip(float x, float y) const {
        return x >= width - .36f && x <= width - .035f && y >= .035f && y <= .155f;
    }
    static render::UiRect terminal_button_rect(const Button& b) {
        return {b.x - .135f, .02f, .27f, .17f};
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
        show_keyboard = submit_terminal = hack_terminal = exit_terminal = false;
        crouch = false;
        directions = 0;
    }
    void layout(Mode next, float aspect, int) {
        if (mode != next || std::abs(width - aspect) > 0.02f)
            clear();
        mode = next;
        width = aspect;
        buttons.clear();
        if (mode == Computer) {
            buttons.push_back({Keyboard, .20f, .085f, .072f});
            buttons.push_back({Submit, .49f, .085f, .072f});
            if (terminal_can_hack || terminal_hacking)
                buttons.push_back({Terminal, .78f, .085f, .072f});
            buttons.push_back({Back, width - .15f, .085f, .072f});
        } else if (mode == Panel) {
            buttons.push_back({Back, width - 0.09f, 0.09f, 0.068f});
        } else if (mode == Play) {
            const Icon icons[] = {Claw, Fangs, Blood, hack ? Terminal : Use, Leap, Sneak, Arsenal, Reload,
                                  Pause, Pack, Sheet, Console, View, Cast};
            static_assert(std::size(icons) == game::kTouchButtons.size());
            for (std::size_t i = 0; i < game::kTouchButtons.size(); ++i) {
                const auto b = game::place_touch_button(i, custom_layout[i], width);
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
        dismiss = skip = false;
        show_keyboard = submit_terminal = hack_terminal = exit_terminal = false;
        for (const auto& e : events) {
            if (e.type == SDL_EVENT_WINDOW_FOCUS_LOST || e.type == SDL_EVENT_WILL_ENTER_BACKGROUND) {
                clear();
                continue;
            }
            if (mode == Hidden)
                continue;
            auto& t = e.tfinger;
            Id id{t.touchID, t.fingerID};
            float x = t.x * width, y = t.y;
            if (picker != Count) {
                if (e.type != SDL_EVENT_FINGER_DOWN) continue;
                const float dx = x - width * .5f, half = half_panel();
                if (std::abs(dx) >= half || y < .055f || y > .945f || (y < .18f && dx > half - .19f)) {
                    close_picker();
                } else if (y >= .19f && y < .64f) {
                    const int index = page * per_page + 2 * int((y - .19f) / .15f) + (dx >= 0 ? 1 : 0);
                    if (index < int(choices.size())) selected = index;
                } else if (y >= .65f && y < .78f && std::abs(dx) > half * .48f) {
                    const int to = std::clamp(page + (dx < 0 ? -1 : 1), 0, pages() - 1);
                    if (page != to) { page = to; selected = -1; }
                } else if (y >= .79f && y < .925f && std::abs(dx) < half * .55f && selected >= 0) {
                    select(picker, choices[static_cast<std::size_t>(selected)]);
                    close_picker();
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
                if (e.type == SDL_EVENT_FINGER_DOWN) {
                    if (!fingers.empty()) {
                        clear(); // A pinch is neither a tap nor a hold.
                    } else if (mode == Hint || inside_skip(x, y)) {
                        fingers[id] = {{Count, x, y, 0}, x, y, now};
                    }
                } else if (auto it = fingers.find(id); it != fingers.end()) {
                    const auto& f = it->second;
                    if (e.type == SDL_EVENT_FINGER_CANCELED ||
                        (mode == Cinema ? !inside_skip(x, y) : std::hypot(x - f.x, y - f.y) > .045f)) {
                        clear();
                    } else if (e.type == SDL_EVENT_FINGER_UP) {
                        if (mode == Hint && now - f.began <= .28) {
                            dismiss = now - last_tap <= .35 && std::hypot(x - tap_x, y - tap_y) <= .09f;
                            last_tap = dismiss ? -1 : now;
                            tap_x = x;
                            tap_y = y;
                        } else if (mode == Cinema && now - f.began >= 1) {
                            skip = true;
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
                    if (b.icon == Keyboard) show_keyboard = true;
                    if (b.icon == Submit) submit_terminal = true;
                    if (b.icon == Terminal && terminal_can_hack && !terminal_hacking) hack_terminal = true;
                    if (b.icon == Back) exit_terminal = true;
                    continue;
                }
                if (b.icon == Blood || b.icon == Arsenal) {
                    fingers.clear();
                    directions = 0;
                    picker = b.icon;
                    choices = list(b.icon);
                    continue;
                }
                fingers[id] = {b, x, y, now};
                if (b.icon == Cast)
                    activate = true;
                else if (b.icon == View)
                    change_view = true;
                else if (b.icon == Pause || b.icon == Back)
                    input.press(Key::Escape);
                else if (b.icon == Sneak)
                    crouch = !crouch;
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
        if (mode == Cinema && !fingers.empty() && now - fingers.begin()->second.began >= 1) {
            skip = true;
            fingers.clear();
        }
        unsigned active = 0;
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
                        active |= 1u << k;
                        send(input, keys[k], !(directions & (1u << k)));
                    }
            } else if (mode == Play &&
                       (icon == Claw || icon == Fangs || icon == Leap || icon == Use || icon == Terminal)) {
                send(input, action(icon), false);
            }
        }
        directions = active;
        if (crouch && mode == Play)
            send(input, "+duck", false);
    }
    void draw(render::UiRenderer& ui, double now) {
        if (!atlas || mode == Hidden)
            return;
        float h = ui.height();
        float old = ui.opacity();
        ui.set_opacity(1);
        auto stamp = [&](Icon icon, float x, float y, float r, bool lit = false) {
            if (lit)
                r *= .93f;
            ui.atlas(*atlas, {(x - r) * h, (y - r) * h, 2 * r * h, 2 * r * h},
                     {(icon % 4) * .25f, (icon / 4) * .2f, .25f, .2f},
                     lit ? render::UiColor{1, .27f, .32f, 1} : render::UiColor{1, 1, 1, .87f});
        };
        auto label = [&](float x, float y, std::string text) {
            if (auto font = ui.font("Dlg_Base")) {
                auto w = ui.text_width(*font, text);
                ui.text(*font, x * h - w / 2, y * h + font->ascent() / 2, text, {1, .94f, .84f, 1});
            }
        };
        if (picker != Count) {
            const float cx = width * .5f, half = half_panel();
            const auto bar = [&](float x, float y, float w, float height, render::UiColor color) {
                ui.fill({(cx + x) * h, y * h, w * h, height * h}, color);
            };
            const render::UiColor silver{.73f,.65f,.61f,.85f}, red{.53f,.035f,.095f,1};
            ui.fill({0,0,ui.width(),h}, {.01f,0,.01f,.58f});
            bar(-half,.055f,half*2,.89f,{.045f,.026f,.04f,.98f});
            bar(-half,.055f,half*2,.003f,silver);
            bar(-half,.942f,half*2,.003f,silver);
            stamp(picker, cx-half+.09f,.12f,.063f);
            label(cx,.12f,picker == Blood ? "Disciplines & blood packs" : "Weapons");
            label(cx+half-.095f,.12f,"Close");
            if (choices.empty()) label(cx,.41f,"Nothing available");
            for (int k = 0; k < per_page; ++k) {
                const int index = page * per_page + k;
                if (index >= int(choices.size())) break;
                const float left = k % 2 ? 0.f : -half, top = .19f + .15f * float(k/2);
                bar(left+.012f,top+.005f,half-.024f,.14f,index == selected ? red : render::UiColor{.13f,.09f,.115f,1});
                bar(left+.012f,top+.005f,.005f,.14f,index == selected ? silver : red);
                std::string name = choices[static_cast<std::size_t>(index)].label;
                const float mid = cx + left + half*.5f;
                if (auto font = ui.font("Dlg_Base"); font && ui.text_width(*font,name) > (half-.05f)*h) {
                    auto cut = name.rfind(' ',name.size()/2+3);
                    if (cut == std::string::npos) cut = name.size()/2;
                    label(mid,top+.046f,name.substr(0,cut));
                    label(mid,top+.103f,name.substr(cut));
                } else label(mid,top+.075f,name);
            }
            if (page) label(cx-half*.74f,.71f,"< Prev");
            if (page+1 < pages()) label(cx+half*.74f,.71f,"Next >");
            if (pages() > 1) label(cx,.71f,std::to_string(page+1)+" / "+std::to_string(pages()));
            bar(-half*.55f,.79f,half*1.1f,.135f,selected >= 0 ? red : render::UiColor{.14f,.12f,.135f,1});
            label(cx,.855f,selected >= 0 ? "Equip" : "Select an item");
            ui.set_opacity(old);
            return;
        }
        if (mode == Computer) {
            // Keep the actions above the IME and away from the terminal's
            // command line. Labelled backgrounds also enlarge the hit targets.
            for (const auto& b : buttons) {
                const char* name = b.icon == Keyboard ? "Keyboard" : b.icon == Submit ? "Enter" :
                                   b.icon == Terminal ? (terminal_hacking ? "Hacking..." : "Hack") : "Exit";
                const auto r = terminal_button_rect(b);
                ui.fill({r.x * h, r.y * h, r.w * h, r.h * h}, {.065f,.07f,.085f,.96f});
                stamp(b.icon, b.x, .072f, .049f, b.icon == Terminal && terminal_hacking);
                label(b.x, .151f, name);
            }
            ui.set_opacity(old);
            return;
        }
        if (mode == Cinema) {
            const float left = (width - .36f) * h;
            ui.fill({left, .035f * h, .325f * h, .12f * h}, {.05f, .01f, .01f, .82f});
            const float progress = fingers.empty() ? 0 : static_cast<float>(std::clamp(now - fingers.begin()->second.began, 0., 1.));
            ui.fill({left, .145f * h, .325f * h, .01f * h}, {.35f, .04f, .04f, 1});
            ui.fill({left, .145f * h, .325f * h * progress, .01f * h}, {1, .2f, .18f, 1});
            label(width - .1975f, .09f, "Hold to skip");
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
        for (auto b : buttons) {
            bool lit = (b.icon == Cast && active) || (b.icon == Sneak && crouch) ||
                       std::any_of(fingers.begin(), fingers.end(),
                                   [&](auto& p) { return p.second.button.icon == b.icon; });
            ui.set_opacity(b.opacity);
            stamp(b.icon, b.x, b.y, b.r, lit);
        }
        ui.set_opacity(1);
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
