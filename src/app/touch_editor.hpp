#pragma once
#include "openbl/game/touch_layout.hpp"
#include <SDL3/SDL.h>
#include <map>
#include <iterator>
#include <utility>

namespace openbl::app::touch {
// Edits exactly the geometry used in play. No gameplay events leave this mode.
struct LayoutEditor {
    bool active = false;
    int result = 0, selected = -1; // 1 Save, 2 Cancel.
    game::TouchLayout draft{}, original{};
    using Id = std::pair<SDL_TouchID, SDL_FingerID>;
    struct Point { float x, y; };
    std::map<Id, Point> points;
    bool opacity_drag = false;
    void open(const game::TouchLayout& layout) {
        original = draft = layout;
        active = true; result = 0; selected = -1; points.clear(); opacity_drag = false;
    }
    void finish(bool save) {
        if (!save) draft = original;
        result = save ? 1 : 2; active = false; points.clear(); opacity_drag = false;
    }
    float span() const {
        if (points.size() < 2) return 0;
        auto a = points.begin(), b = std::next(a);
        return std::hypot(a->second.x - b->second.x, a->second.y - b->second.y);
    }
    void event(const SDL_Event& e, float width) {
        if (!active) return;
        if (e.type == SDL_EVENT_WINDOW_FOCUS_LOST || e.type == SDL_EVENT_WILL_ENTER_BACKGROUND) {
            points.clear(); opacity_drag = false; return;
        }
        if (e.type != SDL_EVENT_FINGER_DOWN && e.type != SDL_EVENT_FINGER_MOTION &&
            e.type != SDL_EVENT_FINGER_UP && e.type != SDL_EVENT_FINGER_CANCELED) return;
        const auto& t = e.tfinger;
        const Id id{t.touchID, t.fingerID};
        const float x = t.x * width, y = t.y;
        const float left = (width - .80f) * .5f;
        if (e.type == SDL_EVENT_FINGER_DOWN) {
            if (y > .915f) {
                if (x >= width - .26f) finish(true);
                else if (x >= width - .56f) finish(false);
                else if (x < .27f) { draft = {}; selected = -1; points.clear(); }
                else if (selected >= 0 && x >= left && x <= left + .80f && points.empty()) {
                    opacity_drag = true;
                    draft[static_cast<std::size_t>(selected)].opacity = std::clamp((x-left)/.80f, .15f, 1.f);
                    points[id] = {x,y};
                }
                return;
            }
            if (points.empty()) {
                // Last drawn is topmost; select that one when controls overlap.
                for (std::size_t i = draft.size(); i-- > 0;) {
                    const auto b = game::place_touch_button(i, draft[i], width);
                    if (std::hypot(x - b.x, y - b.y) <= b.radius) { selected = static_cast<int>(i); break; }
                }
            }
            if (selected >= 0) points[id] = {x,y};
            return;
        }
        const auto it = points.find(id);
        if (it == points.end()) return;
        if (e.type == SDL_EVENT_FINGER_UP || e.type == SDL_EVENT_FINGER_CANCELED) {
            points.erase(it); opacity_drag = false; return;
        }
        if (selected < 0) return;
        auto& b = draft[static_cast<std::size_t>(selected)];
        const float old_span = span(), dx = x - it->second.x, dy = y - it->second.y;
        it->second = {x,y};
        if (opacity_drag) b.opacity = std::clamp((x-left)/.80f, .15f, 1.f);
        else if (points.size() >= 2) {
            if (old_span > .01f) b.size = game::touch_layout_value(2, b.size * span() / old_span);
        } else {
            const auto p = game::place_touch_button(static_cast<std::size_t>(selected), b, width);
            b.x = std::clamp(p.x + dx, p.radius, width-p.radius) / width;
            b.y = std::clamp(p.y + dy, p.radius, 1.f-p.radius);
        }
    }
};
} // namespace openbl::app::touch
