#pragma once

#include "touch_art.hpp"
#include "openbl/render/ui_renderer.hpp"

#include <algorithm>
#include <cmath>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace openbl::app::touch {

struct Option {
    enum class Kind { Discipline, Weapon, BloodPack };
    std::string key, label;
    Kind kind = Kind::Discipline;
    int level = 0, count = 0;
    bool current = false, active = false, ranged = false;
    int rank = 0; // Instant disciplines have a rank but no individual power to select.
    int loaded = -1, reserve = 0;
    std::string art{}, selected_art{}, orb{};
    float art_width = 100, art_height = 64;

    bool belongs_to(Icon picker) const {
        if (picker == Arsenal) return kind == Kind::Weapon;
        return picker == Blood && (kind == Kind::Discipline || kind == Kind::BloodPack);
    }
};

using WheelMenu = std::vector<Option>;

// The gun opens a list of carried weapons. The ankh keeps the discipline
// wheel. Both are direct selectors, independent of the keyboard hotkeys.
struct Wheel {
    static constexpr int weapon_rows = 4, max_items = 2 * weapon_rows;
    static constexpr int none = -1, close = -2, previous = -3, next = -4;
    Icon icon = Count;
    WheelMenu items;
    int page = 0, pressed = none;

    void open(Icon category, WheelMenu choices) {
        *this = {};
        icon = category;
        std::erase_if(choices, [&](const Option& o) { return !o.belongs_to(icon); });
        items = std::move(choices);
    }
    int per_page() const { return icon == Arsenal ? max_items : 6; }
    int first() const { return page * per_page(); }
    int pages() const { return std::max(1, (static_cast<int>(items.size()) + per_page() - 1) / per_page()); }
    int visible() const { return std::min(per_page(), static_cast<int>(items.size()) - first()); }

    // Drawing, tapping and the FPS exclusions share these bounds. Use a
    // single wide column for a small inventory and two for a full pack.
    render::UiRect item_rect(float width, int index) const {
        const int count = std::max(visible(), 1);
        if (icon == Arsenal) {
            const int cols = count > weapon_rows ? 2 : 1;
            const int rows = (count + cols - 1) / cols;
            const float span = std::min(width - .1f, cols == 1 ? 1.04f : 1.66f);
            const float step = rows < weapon_rows ? .205f : .174f;
            const float w = (span - (cols - 1) * .035f) / cols;
            return {(width - span) * .5f + (index % cols) * (w + .035f),
                    .49f + (index / cols - .5f * rows) * step + .007f, w, step - .014f};
        }
        const float angle = (count == 2 ? 0.f : -1.57079633f) + 6.2831853f * static_cast<float>(index) / static_cast<float>(count);
        const float x = width * .5f + std::min(.46f, width * .32f) * std::cos(angle);
        const float y = .465f + .273f * std::sin(angle);
        return {x - .145f, y - .092f, .29f, .21f};
    }
    int hit(float width, float x, float y) const {
        const float dx = x - width * .5f;
        if (y < .115f && dx > .34f) return close;
        for (int i = 0; i < visible(); ++i) {
            const auto r = item_rect(width, i);
            if (x >= r.x && x <= r.x + r.w && y >= r.y && y <= r.y + r.h) return first() + i;
        }
        if (std::abs(dx) > .65f) return close;
        if (y >= .865f) {
            if (dx < -.215f && page > 0) return previous;
            if (dx > .215f && page + 1 < pages()) return next;
        }
        return none;
    }
    std::optional<Option> release(int at) {
        const int down = std::exchange(pressed, none);
        if (down != at || at == none) return {};
        if (at == close) {
            *this = {};
        } else if (at == next || at == previous) {
            page = std::clamp(page + (at == next ? 1 : -1), 0, pages() - 1);
        } else if (at >= first() && at < first() + visible()) {
            return items[static_cast<std::size_t>(at)];
        }
        return {};
    }
};

// Resolve the same HUD materials and cropped inventory tiles as the in-game
// selection bar. Mods can supply their own orb; no art is copied into the APK.
template<class Canvas, class Stamp, class Label, class Plate>
void draw_wheel(Canvas& ui, const Wheel& wheel, float width, Stamp stamp, Label label, Plate plate) {
    using K = Option::Kind;
    using render::UiColor;
    const float h = ui.height(), cx = width * .5f;
    const UiColor ivory{.95f, .89f, .77f, 1}, gold{.86f, .68f, .42f, 1}, muted{.73f, .66f, .62f, 1};
    const bool weapons = wheel.icon == Arsenal;
    const auto box = [h](float x, float y, float w, float height) {
        return render::UiRect{(x - w * .5f) * h, (y - height * .5f) * h, w * h, height * h};
    };
    const auto control = [&](float x, float y, float size, const std::string& text, int hit) {
        plate({x - size * .5f, y - .045f, size, .09f}, wheel.pressed == hit ? ButtonState::Pressed : ButtonState::Normal);
        label(x, y, text, size - .02f, ivory);
    };
    ui.fill({0, 0, ui.width(), h}, {.025f, .009f, .016f, .83f});
    label(cx, .055f, weapons ? "Weapons" : "Disciplines", h < 260.f ? .46f : .30f, ivory, true);
    ui.fill(box(cx, .092f, .29f, std::max(.003f, 1.f / h)), {.57f, .09f, .13f, 1});
    control(cx + .48f, .055f, .24f, "Close", Wheel::close);
    if (wheel.page) control(cx - .40f, .928f, .25f, "Previous", Wheel::previous);
    if (wheel.pages() > 1)
        label(cx, .928f, std::to_string(wheel.page + 1) + " / " + std::to_string(wheel.pages()), .28f, muted);
    if (wheel.page + 1 < wheel.pages()) control(cx + .40f, .928f, .25f, "Next", Wheel::next);

    const auto picture = [&](const Option& o, float x, float y, bool lit, float scale) {
        if (o.kind == K::Discipline && !o.orb.empty() && ui.image_size(o.orb)) {
            // The HUD's 86-pixel orb in the 128-pixel ring at the foot of
            // the blood bar. Sample just the ring from the installed frame.
            const float d = scale * .17f, symbol = d * (86.f / 128);
            const auto frame = box(x, y, d, d);
            ui.image("hud/new_ui/bloodbariconbg", frame);
            if (lit || o.active) ui.image("hud/new_ui/blooduseiconglow", frame);
            ui.image(o.orb, box(x, y, symbol, symbol), lit ? UiColor{} : UiColor{.86f,.82f,.8f,1});
            ui.image("hud/new_ui/bloodbarframe", frame, {}, {0,682.f / 1024,1,128.f / 1024});
            return;
        }
        const float w = scale * .20f, height = w * .64f;
        const auto tile = box(x, y, w, height);
        ui.image(lit || o.active ? "hud/itemframe_active" : "hud/itemframe", tile, {}, {0,0,100.f / 128,1});
        // Some mods ship only one of the two sprite states.
        const auto draw_tile = [&](const std::string& art) {
            if (art.empty()) return false;
            const auto size = ui.image_size(art);
            if (!size || size->first < 1 || size->second < 1) return false;
            const float tw = std::clamp(o.art_width, 1.f, size->first), th = std::clamp(o.art_height, 1.f, size->second);
            ui.image(art, tile, {}, {0, 0, tw / size->first, th / size->second});
            return true;
        };
        if (draw_tile(lit ? o.selected_art : o.art) || draw_tile(lit ? o.art : o.selected_art)) return;
        if (o.kind == K::Weapon) {
            ui.image(o.ranged ? "hud/catagory_icons/rangedweapons" : "hud/catagory_icons/meleeweapons",
                     box(x, y, height, height));
        } else stamp(o.kind == K::Discipline ? Blood : Pack, x, y, height * .48f);
    };
    if (weapons) {
        if (wheel.items.empty()) label(cx, .49f, "No weapons available", .8f, ivory);
        for (int i = 0; i < wheel.visible(); ++i) {
            const int index = wheel.first() + i;
            const auto& o = wheel.items[static_cast<std::size_t>(index)];
            const auto r = wheel.item_rect(width, i);
            const bool down = index == wheel.pressed;
            const float y = r.y + r.h * .5f;
            const float art_width = std::min((r.h - .014f) / .64f, .36f * r.w);
            const float text_width = r.w - art_width - .053f;
            const float text_x = r.x + r.w - .018f - text_width * .5f;
            const UiColor accent = o.current || down ? gold : UiColor{.43f,.26f,.22f,1};
            ui.fill(box(r.x + r.w * .5f, y, r.w, r.h), down ? UiColor{.30f,.046f,.067f,1}
                             : o.current ? UiColor{.18f,.026f,.047f,1} : UiColor{.07f,.043f,.052f,.94f});
            ui.fill(box(r.x + .003f, y, .006f, r.h), accent);
            ui.fill(box(r.x + r.w * .5f, r.y + r.h, r.w, 1.f / h), accent);
            picture(o, r.x + .015f + art_width * .5f, y, o.current || down, art_width / .20f);
            const std::string status = o.current ? "Equipped" : o.ranged ? "Ranged" : "Melee";
            const std::string ammo = o.loaded >= 0 ? std::to_string(o.loaded) + " / " + std::to_string(o.reserve) : "";
            // Small render targets still use the game's nine-pixel font.
            // Give the ammunition its own line before it would be elided.
            const bool stack = !ammo.empty() && text_width * h < 104.f;
            label(text_x, y - (stack ? .052f : .029f), o.label, text_width, o.current ? gold : ivory);
            if (stack) {
                label(text_x, y, status, text_width, muted);
                label(text_x, y + .052f, ammo, text_width, ivory);
            } else {
                label(text_x, y + .03f, ammo.empty() ? status : status + "   " + ammo, text_width, o.current ? ivory : muted);
            }
        }
        if (!wheel.items.empty() && wheel.pages() == 1) label(cx, .928f, "Tap a weapon to equip", .8f, muted);
        return;
    }

    // The discipline orbs sit along the broken gilt rim of the blood wheel.
    const float rx = std::min(.46f, width * .32f);
    for (int i = 0; i < 96; ++i) {
        const float a = static_cast<float>(i) * 6.2831853f / 96.f;
        const float d = i % 4 == 0 ? .007f : .0035f;
        ui.fill(box(cx + rx * std::cos(a), .465f + .273f * std::sin(a), d, d), {.65f, .43f, .26f, .64f});
    }
    const Option* preview = nullptr;
    for (int i = 0; i < wheel.visible(); ++i) {
        const int index = wheel.first() + i;
        const auto& o = wheel.items[static_cast<std::size_t>(index)];
        const auto r = wheel.item_rect(width, i);
        const float x = r.x + r.w * .5f, y = r.y + .092f;
        const bool lit = index == wheel.pressed || (wheel.pressed < 0 && o.current);
        if (lit) preview = &o;
        picture(o, x, y, lit, 1.f);
        if (o.count > 0 || o.rank > 0) {
            const std::string number = o.count > 0 ? "x" + std::to_string(o.count) : std::to_string(o.rank);
            ui.fill(box(x + .085f, y - .052f, .088f, .044f), {.23f,.005f,.019f,.98f});
            label(x + .085f, y - .052f, number, .083f, ivory);
        }
        label(x, y + .095f, o.label, .277f, lit || o.active ? gold : ivory);
    }
    if (preview) {
        picture(*preview, cx, .428f, true, 1.24f);
        label(cx, .551f, preview->label, .46f, gold);
        const char* action = preview->kind == K::BloodPack ? "Cast to drink" :
                             preview->active ? "Cast to end" : "Select, then Cast";
        label(cx, h < 260.f ? .603f : .59f, action, .405f, muted);
    } else {
        stamp(Blood, cx, .428f, .069f);
        label(cx, .527f, wheel.visible() == 0 ? "Nothing available" : "Select, then Cast", .42f, ivory);
    }
}

} // namespace openbl::app::touch
