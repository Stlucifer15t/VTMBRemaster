#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>

namespace openbl::game {

// Stable configuration order, independent of the artwork's atlas indices.
struct TouchButtonDefinition {
    const char* key;
    const char* label;
    float edge, y, radius; // Height units; edge is distance from right unless left is true.
    bool left = false;
};
inline constexpr std::array<TouchButtonDefinition, 14> kTouchButtons{{
    {"attack", "Attack", .240f, .854f, .086f}, {"feed", "Feed", .404f, .721f, .055f},
    {"disciplines", "Disciplines", .257f, .682f, .058f}, {"interact", "Interact", .404f, .862f, .055f},
    {"jump", "Jump", .084f, .842f, .056f}, {"crouch", "Crouch", .487f, .882f, .056f, true},
    {"weapons", "Weapons", .110f, .692f, .056f}, {"reload", "Reload", .388f, .062f, .039f},
    {"pause", "Pause", .159f, .062f, .039f, true}, {"inventory", "Inventory", .177f, .062f, .039f},
    {"character", "Character", .074f, .062f, .039f}, {"console", "Console", .283f, .062f, .039f},
    {"camera", "Camera", .370f, .062f, .039f, true}, {"cast", "Cast", .476f, .728f, .062f, true}
}};

struct TouchButtonLayout {
    float x = -1, y = -1; // Normalized screen coordinates; -1 keeps the default edge anchor.
    float size = 1, opacity = 1;
    bool operator==(const TouchButtonLayout&) const = default;
};
using TouchLayout = std::array<TouchButtonLayout, kTouchButtons.size()>;

inline float swipe_input_gain(float multiplier, float mouse_sensitivity) {
    const float swipe = std::isfinite(multiplier) ? std::clamp(multiplier, .25f, 4.f) : 1.f;
    const float mouse = std::isfinite(mouse_sensitivity) ? std::clamp(mouse_sensitivity, 1.f, 20.f) : 3.f;
    return swipe * 3.f / mouse;
}

// Used by both the config reader and native settings boundary. A corrupt
// config must never make a control non-finite, invisible or unreachable.
inline float touch_layout_value(int property, float value) {
    if (!std::isfinite(value)) return property < 2 ? -1.f : 1.f;
    if (property < 2) return value < 0 ? -1.f : std::clamp(value, 0.f, 1.f);
    return property == 2 ? std::clamp(value, .6f, 1.8f) : std::clamp(value, .15f, 1.f);
}
inline float& touch_property(TouchButtonLayout& button, int property) {
    switch (property) { case 0: return button.x; case 1: return button.y; case 2: return button.size; default: return button.opacity; }
}
struct TouchPlacement { float x, y, radius, opacity; };
inline TouchPlacement place_touch_button(std::size_t index, const TouchButtonLayout& custom, float aspect) {
    const auto& d = kTouchButtons[index];
    const float radius = std::min(d.radius * touch_layout_value(2, custom.size), std::min(aspect, 1.f) * .25f);
    const float x = custom.x < 0 ? (d.left ? d.edge : aspect - d.edge) : touch_layout_value(0, custom.x) * aspect;
    const float y = custom.y < 0 ? d.y : touch_layout_value(1, custom.y);
    return {std::clamp(x, radius, aspect - radius), std::clamp(y, radius, 1.f - radius), radius,
            touch_layout_value(3, custom.opacity)};
}
} // namespace openbl::game
