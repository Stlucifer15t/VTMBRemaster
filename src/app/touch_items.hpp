#pragma once

#include "touch_wheel.hpp"
#include "openbl/formats/keyvalues.hpp"
#include "openbl/sim/character.hpp"
#include "openbl/sim/damage.hpp"
#include "openbl/sim/disciplines.hpp"
#include "openbl/ui/hud.hpp"
#include "openbl/ui/inventory.hpp"

namespace openbl::app::touch {

using HotkeyType = sim::Character::HotkeyType;

inline bool pill_bottle(std::string_view name) {
    // The game's prescription item has the first spelling in its class name.
    return formats::iequals(name, "item_g_drugs_pill_bottle") || formats::iequals(name, "item_g_drugs_perscription_bottle") ||
           formats::iequals(name, "item_g_drugs_prescription_bottle");
}

inline HotkeyType pack_hotkey(std::string_view key) {
    if (formats::iequals(key, "item_g_bloodpack")) return HotkeyType::Bloodpack;
    if (formats::iequals(key, "item_g_bluebloodpack")) return HotkeyType::BlueBloodpack;
    if (formats::iequals(key, "item_g_eldervitaepack")) return HotkeyType::ElderVitae;
    return HotkeyType::None;
}

inline bool slot_allowed(Icon picker, HotkeyType type) {
    using T = HotkeyType;
    if (picker == Arsenal) return type == T::None || type == T::Melee || type == T::Ranged;
    return picker == Blood && (type == T::None || type == T::Discipline || type == T::Bloodpack ||
                               type == T::BlueBloodpack || type == T::ElderVitae);
}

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
    if (o.kind == Option::Kind::Weapon) {
        const bool fists = formats::iequals(o.key, "item_w_fists");
        return (fists || (held && d.visible_in_hud)) && c.can_wield(o.key) && (sim::melee_item(d) || sim::ranged_item(d));
    }
    if (!held) return false;
    return o.kind == Option::Kind::Pills && pill_bottle(o.key) && d.type.starts_with("generic");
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
        o.bindable = kind == K::Weapon || (kind == K::BloodPack && pack_hotkey(key) != HotkeyType::None);
        menu.items.push_back(std::move(o));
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
                menu.items.push_back(std::move(o));
            }
        }
        for (const auto& [key, count] : c.items) {
            const auto it = rules.item_defs.find(key);
            if (count <= 0 || it == rules.item_defs.end()) continue;
            if (it->second.type.starts_with("bloodpack")) item(key, K::BloodPack, count);
            else if (pill_bottle(key)) item(key, K::Pills, count);
        }
    }
    // The ten physical shortcuts remain shared with the keyboard editor.
    // Show only this category's bindings and vacant slots, with real numbers.
    for (std::size_t i = 0; i < c.hotkeys.size(); ++i) {
        const auto& key = c.hotkeys[i];
        if (!slot_allowed(picker, key.type)) continue;
        Option slot{{}, key.type == HotkeyType::None ? "Empty" : "Unavailable", K::Empty};
        if (key.type != HotkeyType::None) {
            const auto found = std::find_if(menu.items.begin(), menu.items.end(), [&](const Option& o) {
                if (o.kind == K::BloodPack) return pack_hotkey(o.key) == key.type;
                if (!formats::iequals(o.key, key.name)) return false;
                if (o.kind == K::Weapon) return key.type == HotkeyType::Melee || key.type == HotkeyType::Ranged;
                return o.kind == K::Discipline && key.type == HotkeyType::Discipline && (!o.level || o.level == key.level);
            });
            if (found != menu.items.end()) slot = *found;
            else slot.kind = picker == Arsenal ? K::Weapon : K::Discipline;
        }
        slot.slot = static_cast<int>(i);
        menu.slots.push_back(std::move(slot));
    }
    return menu;
}

inline bool bind_shortcut(sim::Character& c, Icon picker, const Option& pick) {
    using K = Option::Kind;
    if (pick.slot < 0 || static_cast<std::size_t>(pick.slot) >= c.hotkeys.size()) return false;
    auto& slot = c.hotkeys[static_cast<std::size_t>(pick.slot)];
    if (!slot_allowed(picker, slot.type)) return false;
    if (pick.kind == K::Clear) {
        slot = {};
        return true;
    }
    if (!pick.bindable || !available(c, picker, pick)) return false;
    HotkeyType type = HotkeyType::None;
    if (pick.kind == K::Discipline) type = HotkeyType::Discipline;
    else if (pick.kind == K::BloodPack) type = pack_hotkey(pick.key);
    else if (pick.kind == K::Weapon)
        type = sim::ranged_item(c.rules().item_defs.at(pick.key)) ? HotkeyType::Ranged : HotkeyType::Melee;
    if (type == HotkeyType::None) return false;
    slot = {type, pick.key, pick.level};
    return true;
}

} // namespace openbl::app::touch
