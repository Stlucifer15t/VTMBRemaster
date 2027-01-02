#pragma once

#include "touch_wheel.hpp"
#include "openbl/formats/keyvalues.hpp"
#include "openbl/sim/character.hpp"
#include "openbl/sim/damage.hpp"
#include "openbl/sim/disciplines.hpp"
#include "openbl/ui/hud.hpp"
#include "openbl/ui/inventory.hpp"

namespace openbl::app::touch {

inline std::string item_label(const std::string& key, const formats::ItemDef& d) {
    if (!d.print_name.empty() && d.print_name.front() != '#') return d.print_name;
    auto s = key.starts_with("item_w_") || key.starts_with("item_g_") ? key.substr(7) : key;
    std::replace(s.begin(), s.end(), '_', ' ');
    return s;
}

inline bool owned_pack(const sim::Character& c, const std::string& key) {
    const auto it = c.items.find(key);
    const auto def = c.rules().item_defs.find(key);
    return it != c.items.end() && it->second > 0 && def != c.rules().item_defs.end() &&
           def->second.type.starts_with("bloodpack");
}

// Recheck ownership and type when a touch is released. The simulation can
// change the player's inventory while the wheel is visible.
inline bool available(const sim::Character& c, Icon picker, const Option& o) {
    if (!o.belongs_to(picker) || o.key.empty()) return false;
    if (o.kind == Option::Kind::Discipline) {
        const auto powers = sim::usable_disciplines(c);
        if (std::find(powers.begin(), powers.end(), o.key) == powers.end()) return false;
        const int count = c.power_count(o.key);
        return c.has_powers(o.key) ? o.level > 0 && o.level <= count : o.level == 0;
    }
    if (o.kind == Option::Kind::BloodPack) return owned_pack(c, o.key);
    const auto& defs = c.rules().item_defs;
    const auto def = defs.find(o.key);
    if (def == defs.end()) return false;
    const auto& d = def->second;
    const auto it = c.items.find(o.key);
    const bool held = it != c.items.end() && it->second > 0;
    const bool fists = formats::iequals(o.key, "item_w_fists");
    // Some NPC powers and generic items have a Close_Combat activation too.
    const bool melee = (fists || d.type.starts_with("weapon_melee")) && sim::melee_item(d);
    return o.kind == Option::Kind::Weapon && (fists || (held && d.visible_in_hud)) && c.can_wield(o.key) &&
           (melee || sim::ranged_item(d));
}

inline WheelMenu wheel_menu(const sim::Character& c, Icon picker, const std::vector<std::string>& weapons,
                            std::string_view held, std::string_view pack) {
    using K = Option::Kind;
    WheelMenu menu;
    const auto& rules = c.rules();
    auto item = [&](const std::string& key, K kind, int count) {
        Option o{key, {}, kind};
        if (!available(c, picker, o)) return;
        const auto& d = rules.item_defs.at(key);
        o.label = item_label(key, d);
        o.count = count;
        o.current = formats::iequals(key, kind == K::Weapon ? held : pack);
        o.art = ui::Inventory::sprite(c, d, false);
        o.selected_art = ui::Inventory::sprite(c, d, true);
        o.art_width = d.sprite_width;
        o.art_height = d.sprite_height;
        if (kind == K::Weapon && sim::ranged_item(d)) {
            o.ranged = true;
            // A gun has a full magazine until its first draw, as in the HUD.
            // Reading the selector never initializes a magazine or spends ammo.
            if (d.magazine > 0) {
                const auto magazine = c.magazines.find(key), spare = c.ammo.find(key);
                o.loaded = magazine == c.magazines.end() ? d.magazine : magazine->second;
                o.reserve = spare == c.ammo.end() ? 0 : spare->second;
            }
        }
        menu.push_back(std::move(o));
    };
    if (picker == Arsenal) {
        for (const auto& key : weapons) item(key, K::Weapon, 0);
    } else if (picker == Blood) {
        const auto shown = c.shown_discipline();
        for (const auto& key : sim::usable_disciplines(c)) {
            const int levels = c.power_count(key);
            for (int level = c.has_powers(key) ? 1 : 0; level <= levels; ++level) {
                Option o{key, c.power_name(key, level ? level : c.current(key)), K::Discipline};
                if (o.label.empty() || o.label.front() == '#') o.label = key;
                o.level = level;
                o.rank = level ? level : c.current(key);
                o.active = !level && c.own("Active_" + key) > 0;
                o.current = pack.empty() && shown && shown->discipline == key && (!level || shown->level == level);
                o.art = ui::Hud::discipline_tile(key, false);
                o.selected_art = ui::Hud::discipline_tile(key, true);
                o.orb = ui::Hud::discipline_orb(rules, key);
                menu.push_back(std::move(o));
            }
        }
        for (const auto& [key, count] : c.items) {
            if (count > 0) item(key, K::BloodPack, count);
        }
    }
    return menu;
}

} // namespace openbl::app::touch
