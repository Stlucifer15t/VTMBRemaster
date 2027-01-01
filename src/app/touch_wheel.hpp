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
    enum class Kind { Discipline, Weapon, BloodPack, Pills, Empty, Clear };
    std::string key, label;
    Kind kind = Kind::Discipline;
    int level = 0, count = 0;
    int slot = -1; // Original hotkey index, never the index on a filtered page.
    bool current = false, bindable = true, active = false;
    int rank = 0; // Displayed dots; instant disciplines use level 0 for binding.
    std::string art{}, selected_art{}, orb{};
    float art_width = 100, art_height = 64;

    bool belongs_to(Icon picker) const {
        if (picker == Arsenal) return kind == Kind::Weapon;
        return picker == Blood && (kind == Kind::Discipline || kind == Kind::BloodPack || kind == Kind::Pills);
    }
};

struct WheelMenu {
    std::vector<Option> items, slots;
};

// The primary wheel contains actual available items. Editing a keyboard
// shortcut is a separate, explicit operation and never activates that item.
struct Wheel {
    enum class Page { Items, Slots, Assign };
    static constexpr int per_page = 6;
    static constexpr int none = -1, close = -2, previous = -3, next = -4, change = -5;
    Icon icon = Count;
    Page screen = Page::Items;
    WheelMenu menu;
    std::vector<Option> assignments;
    int page = 0, slot = -1, pressed = none;

    void open(Icon category, WheelMenu choices) {
        *this = {};
        icon = category;
        std::erase_if(choices.items, [&](const Option& o) { return !o.belongs_to(icon); });
        for (auto& o : choices.items) o.slot = -1;
        std::erase_if(choices.slots, [&](const Option& o) {
            return o.slot < 0 || o.slot >= 10 || (o.kind != Option::Kind::Empty && !o.belongs_to(icon));
        });
        menu = std::move(choices);
    }
    const std::vector<Option>& items() const {
        return screen == Page::Items ? menu.items : screen == Page::Slots ? menu.slots : assignments;
    }
    int pages() const { return std::max(1, (static_cast<int>(items().size()) + per_page - 1) / per_page); }
    int visible() const { return std::min(per_page, static_cast<int>(items().size()) - page * per_page); }
    static std::string key_label(int index) { return std::to_string((index + 1) % 10); }

    // Centres, labels and hit targets are in screen-height units, like the pad.
    std::pair<float, float> point(float width, int index) const {
        const int count = std::max(visible(), 1);
        const float angle = (count == 2 ? 0.f : -1.57079633f) + 6.2831853f * static_cast<float>(index) / static_cast<float>(count);
        return {width * .5f + std::min(.46f, width * .32f) * std::cos(angle), .465f + .273f * std::sin(angle)};
    }
    render::UiRect item_rect(float width, int index) const {
        const auto [x, y] = point(width, index);
        return {x - .145f, y - .092f, .29f, .21f};
    }
    int hit(float width, float x, float y) const {
        const float dx = x - width * .5f;
        if (std::abs(dx) > .65f || (y < .115f && dx > .34f)) return close;
        if (y >= .865f) {
            if (std::abs(dx) <= .185f) return change;
            if (dx < -.215f && page > 0) return previous;
            if (dx > .215f && page + 1 < pages()) return next;
            return none;
        }
        for (int i = 0; i < visible(); ++i) {
            const auto r = item_rect(width, i);
            if (x >= r.x && x <= r.x + r.w && y >= r.y && y <= r.y + r.h) return page * per_page + i;
        }
        return none;
    }
    std::optional<Option> release(int at) {
        const int down = std::exchange(pressed, none);
        if (down != at || at == none) return {};
        if (at == close) {
            *this = {};
        } else if (at == change) {
            screen = screen == Page::Slots ? Page::Items : Page::Slots;
            page = 0;
        } else if (at == next || at == previous) {
            page = std::clamp(page + (at == next ? 1 : -1), 0, pages() - 1);
        } else if (at >= 0 && at < static_cast<int>(items().size())) {
            Option pick = items()[static_cast<std::size_t>(at)];
            if (screen == Page::Slots) {
                slot = pick.slot;
                assignments.clear();
                for (const auto& o : menu.items) if (o.bindable) assignments.push_back(o);
                if (pick.kind != Option::Kind::Empty) assignments.push_back({{}, "Clear slot", Option::Kind::Clear});
                screen = Page::Assign;
                page = 0;
            } else {
                if (screen == Page::Assign) pick.slot = slot;
                return pick;
            }
        }
        return {};
    }
};

// Resolve the same HUD materials and cropped inventory tiles as the in-game
// selection bar. Mods can supply their own orb; no art is copied into the APK.
template<class Canvas, class Stamp, class Label, class Plate>
void draw_wheel(Canvas& ui, const Wheel& wheel, float width, Stamp stamp, Label label, Plate plate) {
    using K = Option::Kind;
    using P = Wheel::Page;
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
    // Broken gilt rim, behind the pictures. All marks share the solid UI batch.
    const float rx = std::min(.46f, width * .32f);
    for (int i = 0; i < 96; ++i) {
        const float a = static_cast<float>(i) * 6.2831853f / 96.f;
        const float d = i % 4 == 0 ? .007f : .0035f;
        ui.fill(box(cx + rx * std::cos(a), .465f + .273f * std::sin(a), d, d), {.65f, .43f, .26f, .64f});
    }
    if (h >= 260.f) {
        for (float side : {-1.f, 1.f}) {
            ui.fill(box(cx + side * .22f, .055f, .13f, .0035f), {.57f, .09f, .13f, 1});
        }
    }
    const std::string title = wheel.screen == P::Assign ? "Bind key " + Wheel::key_label(wheel.slot)
                              : wheel.screen == P::Slots ? "Shortcuts" : weapons ? "Weapons" : "Disciplines";
    label(cx, .055f, title, h < 260.f ? .46f : .30f, ivory, true);
    label(cx - .47f, .055f, std::to_string(wheel.page + 1) + " / " + std::to_string(wheel.pages()), .20f, muted);
    control(cx + .48f, .055f, .24f, "Close", Wheel::close);

    const auto picture = [&](const Option& o, float x, float y, bool lit, bool preview) {
        const float scale = preview ? 1.24f : 1.f;
        if (!o.orb.empty() && ui.image_size(o.orb)) {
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
        if (o.key.empty()) {
            label(x, y, o.kind == K::Clear ? "-" : Wheel::key_label(o.slot), w, gold);
        } else {
            stamp(o.kind == K::Weapon ? Arsenal : o.kind == K::Discipline ? Blood : Pack, x, y, height * .48f);
        }
    };
    const Option* preview = nullptr;
    for (int i = 0; i < wheel.visible(); ++i) {
        const int index = wheel.page * Wheel::per_page + i;
        const auto& o = wheel.items()[static_cast<std::size_t>(index)];
        const auto [x,y] = wheel.point(width, i);
        const bool lit = index == wheel.pressed || (wheel.pressed < 0 && o.current);
        if (lit) preview = &o;
        picture(o, x, y, lit, false);
        if (o.slot >= 0 || o.count > 0 || o.rank > 0) {
            const std::string number = o.slot >= 0 ? Wheel::key_label(o.slot)
                                       : o.count > 0 ? "x" + std::to_string(o.count) : std::to_string(o.rank);
            ui.fill(box(x + .085f, y - .052f, .088f, .044f), {.23f,.005f,.019f,.98f});
            label(x + .085f, y - .052f, number, .083f, ivory);
        }
        label(x, y + .095f, o.label, .277f, lit || o.active ? gold : ivory);
    }
    if (preview) {
        picture(*preview, cx, .428f, true, true);
        label(cx, .551f, preview->label, .46f, gold);
        const char* action = wheel.screen == P::Slots ? "Change shortcut" : wheel.screen == P::Assign ? "Set shortcut" :
                             preview->kind == K::Pills ? "Tap to inspect" : preview->kind == K::BloodPack ? "Cast to drink" :
                             weapons ? (preview->current ? "Equipped" : "Tap to equip") :
                             preview->active ? "Cast to end" : "Select, then Cast";
        label(cx, h < 260.f ? .603f : .59f, action, .405f, muted);
    } else {
        stamp(weapons ? Arsenal : Blood, cx, .428f, .069f);
        label(cx, .527f, wheel.visible() == 0 ? "Nothing available" : wheel.screen == P::Slots ? "Choose a key" :
                         wheel.screen == P::Assign ? "Choose a binding" : weapons ? "Tap to equip" : "Select, then Cast", .42f, ivory);
    }
    if (wheel.page) control(cx - .40f, .928f, .25f, "Previous", Wheel::previous);
    control(cx, .928f, .335f, wheel.screen == P::Items ? "Shortcuts" : "Back", Wheel::change);
    if (wheel.page + 1 < wheel.pages()) control(cx + .40f, .928f, .25f, "Next", Wheel::next);
}

} // namespace openbl::app::touch
