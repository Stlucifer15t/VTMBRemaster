#pragma once
#include "openbl/platform/window.hpp"
#include "openbl/render/ui_renderer.hpp"
#include "touch_art.hpp"
#include <SDL3/SDL.h>
#include <map>
#include <string>

namespace openbl::app::touch {
struct Option {
    std::string key, label;
    int level = 0;
};
struct Controls {
    enum Mode { Hidden, Play, Dialogue, Computer, Panel, Hint, Cinema } mode = Hidden;
    struct Button {
        Icon icon;
        float x, y, r;
        int reply = 0;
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
    bool crouch = false, hack = false;
    int wheel = -1, hovered = -1;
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
    void clear() {
        last_tap = -1;
        dismiss = skip = false;
        fingers.clear();
        choices.clear();
        wheel = hovered = -1;
        crouch = false;
        directions = 0;
    }
    void layout(Mode next, float aspect, int replies) {
        if (mode != next || std::abs(width - aspect) > 0.02f)
            clear();
        mode = next;
        width = aspect;
        buttons.clear();
        if (mode == Dialogue) {
            int n = std::clamp(replies, 1, 9);
            for (int i = 0; i < n; ++i)
                buttons.push_back({Knob, width / 2 + (i - (n - 1) * 0.5f) * 0.125f, 0.16f, 0.06f, i + 1});
        } else if (mode == Computer || mode == Panel) {
            buttons.push_back({Back, width - 0.09f, 0.09f, 0.068f});
            if (mode == Computer)
                buttons.push_back({Terminal, width - 0.24f, 0.09f, 0.068f});
        } else if (mode == Play) {
            buttons = {
                {Claw, width - .224f, .701f, .113f},    {Fangs, width - .403f, .635f, .081f},
                {Blood, width - .288f, .501f, .089f},   {hack ? Terminal : Use, width - .105f, .511f, .073f},
                {Leap, width - .092f, .865f, .073f},    {Sneak, width - .39f, .843f, .072f},
                {Arsenal, width - .493f, .423f, .077f}, {Reload, width - .112f, .347f, .064f},
                {Pause, width - .102f, .088f, .058f},   {Pack, width - .239f, .088f, .058f},
                {Sheet, width - .376f, .088f, .058f},   {Console, .112f, .165f, .058f},
                {View, width - .514f, .088f, .06f}};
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
    void highlight(const Finger& f) {
        hovered = -1;
        const float x = f.x - f.button.x, y = f.y - f.button.y;
        if (choices.empty() || std::hypot(x, y) < .077f)
            return;
        hovered =
            static_cast<int>(std::round((std::atan2(y, x) + 1.57079633f) * choices.size() / 6.28318531f));
        hovered = (hovered + static_cast<int>(choices.size())) % static_cast<int>(choices.size());
    }
    template <class List, class Select>
    void update(platform::Input& input, double now, List list, Select select) {
        using platform::Key;
        change_view = false;
        dismiss = skip = false;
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
                    if (std::hypot(x - a.x, y - a.y) <= a.r) {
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
                if ((b.icon == Blood || b.icon == Arsenal) && wheel != -1)
                    continue;
                fingers[id] = {b, x, y, now};
                if (b.reply)
                    input.press(static_cast<Key>(static_cast<int>(Key::Num1) + b.reply - 1));
                else if (b.icon == View)
                    change_view = true;
                else if (b.icon == Pause || b.icon == Back)
                    input.press(Key::Escape);
                else if (mode == Computer && b.icon == Terminal) {
                    input.hold(Key::Ctrl);
                    input.press(Key::C);
                } else if (b.icon == Sneak)
                    crouch = !crouch;
                else if (b.icon == Blood || b.icon == Arsenal) {
                    wheel = b.icon;
                    choices = list(b.icon);
                    hovered = -1;
                } else if (auto cmd = action(b.icon))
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
                    input.touch_look((x - f.x) * 1350, (y - f.y) * 1350);
                f.x = x;
                f.y = y;
                if (icon == Blood || icon == Arsenal)
                    highlight(f);
            }
            if (e.type == SDL_EVENT_FINGER_UP || e.type == SDL_EVENT_FINGER_CANCELED) {
                if (icon == Blood || icon == Arsenal) {
                    if (e.type == SDL_EVENT_FINGER_UP) {
                        if (hovered >= 0)
                            select(icon, choices[hovered]);
                        else if (now - f.began < .28)
                            send(input, icon == Blood ? "vdiscipline_last" : "lastinv", true);
                    }
                    wheel = hovered = -1;
                    choices.clear();
                }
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
            bool lit = (b.icon == Sneak && crouch) ||
                       std::any_of(fingers.begin(), fingers.end(),
                                   [&](auto& p) { return p.second.button.icon == b.icon; });
            stamp(b.icon, b.x, b.y, b.r, lit);
        }
        for (auto b : buttons)
            if (b.reply)
                label(b.x, b.y, std::to_string(b.reply));
        for (auto& [id, f] : fingers)
            if (f.button.icon == wheel && (now - f.began >= .28 || hovered >= 0)) {
                auto b = f.button;
                float radius = .195f;
                for (std::size_t i = 0; i < choices.size(); ++i) {
                    float angle = 6.28318531f * i / choices.size() - 1.57079633f;
                    float x = b.x + std::cos(angle) * radius, y = b.y + std::sin(angle) * radius;
                    stamp(Knob, x, y, .051f, int(i) == hovered);
                    label(x, y, std::to_string(i + 1));
                }
                auto text =
                    hovered >= 0 ? choices[hovered].label : (wheel == Blood ? "Disciplines" : "Weapons");
                ui.fill({(width * .5f - .29f) * h, .245f * h, .58f * h, .075f * h}, {.04f, .02f, .04f, .9f});
                label(width * .5f, .28f, text);
            }
        ui.set_opacity(old);
    }
};
} // namespace openbl::app::touch
