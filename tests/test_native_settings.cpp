#include <doctest/doctest.h>
#include "openbl/ui/main_menu.hpp"
#include "openbl/ui/options_dialog.hpp"
#include "openbl/game/visual_refresh.hpp"
#include "openbl/ui/crosshair.hpp"
#include "../src/app/touch_items.hpp"
#include "character_rules.hpp"
#include <algorithm>
#include <cmath>
#include <limits>
#include <set>

using namespace openbl;

namespace {
// Record the materials requested by the real drawing helpers. Only the
// explicitly supplied names resolve, as with an incomplete mod installation.
struct HudCanvas {
    std::set<std::string> loaded, images;
    int fills = 0;
    render::UiColor last{};
    float width() const { return 1200; }
    float height() const { return 540; }
    std::optional<std::pair<float, float>> image_size(std::string_view name) const {
        if (!loaded.contains(std::string(name))) return std::nullopt;
        return std::pair{128.f, 64.f};
    }
    void image(std::string_view name, render::UiRect r, render::UiColor tint = {}, render::UiRect uv = {0,0,1,1}) {
        CHECK(r.w > 0);
        CHECK(r.h > 0);
        CHECK(uv.x + uv.w <= 1.f);
        CHECK(uv.y + uv.h <= 1.f);
        images.emplace(name);
        last = tint;
    }
    void fill(render::UiRect, render::UiColor tint) { ++fills; last = tint; }
};
} // namespace

TEST_CASE("Mobile UI: missing sights get a dot while intentional HUD suppression wins") {
    ui::Hud::Crosshair sight;
    HudCanvas canvas;
    ui::draw_aim_center(canvas, sight, {}, {});
    CHECK(canvas.fills == 0); // No fallback requested on desktop.
    sight.fallback_dot = true;
    CHECK(sight.visible(false, false));
    for (const char* name : {"", "missing"}) {
        canvas.fills = 0;
        ui::draw_aim_center(canvas, sight, name, {});
        CHECK(canvas.fills > 0);
        CHECK(canvas.images.empty());
    }
    canvas.loaded.insert("ring");
    canvas.fills = 0;
    ui::draw_aim_center(canvas, sight, "ring", {.5f, .5f, .5f, 1});
    CHECK(canvas.fills == 0);
    CHECK(canvas.images.contains("ring"));
    CHECK(canvas.last.g == .5f);
    sight.color = 4;
    ui::draw_aim_center(canvas, sight, "ring", {});
    CHECK(canvas.last.g == .95f);
    canvas.images.clear();
    sight.shape = game::CrosshairShape::Plus;
    ui::draw_aim_center(canvas, sight, "ring", {});
    CHECK(canvas.images.empty());
    CHECK(canvas.fills > 0);
    CHECK(canvas.last.g == .95f);
    CHECK_FALSE(sight.visible(true, false));
    CHECK_FALSE(sight.visible(false, true));
    sight.hidden = true;
    CHECK_FALSE(sight.visible(false, false));
    sight.hidden = false;
    sight.shape = game::CrosshairShape::Off;
    CHECK_FALSE(sight.visible(false, false));
}

TEST_CASE("Mobile UI: crosshair choices persist independently of aiming and video presets") {
    formats::Localization strings;
    ui::OptionsDialog dialog(strings, {}, {}, {"1200 x 540"});
    game::Settings original;
    dialog.open(original, {});
    const auto fields = dialog.mobile_controls();
    const auto field = [&](int id) -> const ui::OptionsDialog::MobileControl& {
        const auto it = std::find_if(fields.begin(), fields.end(), [=](const auto& c) { return c.id == id; });
        REQUIRE(it != fields.end());
        return *it;
    };
    CHECK(field(502).label == "Aim at the Crosshair in Third Person");
    CHECK(field(503).label == "Crosshair shape");
    CHECK(field(504).label == "Crosshair color");
    CHECK(field(503).choices.size() == game::kCrosshairShapes.size());
    CHECK(field(504).choices.size() == game::kCrosshairColors.size());
    for (int id : {503,504}) {
        CHECK_FALSE(dialog.mobile_set(id, -1));
        CHECK_FALSE(dialog.mobile_set(id, 1.5f));
        CHECK_FALSE(dialog.mobile_set(id, 7));
        CHECK_FALSE(dialog.mobile_set(id, std::numeric_limits<float>::quiet_NaN()));
    }
    for (int i = 0; i < 7; ++i) {
        REQUIRE(dialog.mobile_set(503, static_cast<float>(i)));
        REQUIRE(dialog.mobile_set(504, static_cast<float>(6 - i)));
        game::Settings loaded;
        game::Bindings bindings;
        bindings.run(game::config_text({}, dialog.settings()), &loaded);
        CHECK(loaded.crosshair_shape == i);
        CHECK(loaded.crosshair_color == 6 - i);
        CHECK(loaded.third_person_crosshair_aim == original.third_person_crosshair_aim);
        CHECK(loaded.touch_layout == original.touch_layout);
    }
    for (const auto& preset : dialog.mobile_presets()) {
        for (const auto& [id, value] : preset) CHECK((id != 503 && id != 504));
    }
    dialog.open(original, {});
    CHECK(dialog.settings().crosshair_shape == 0);
    game::Bindings bindings;
    bindings.run("openbl_crosshair_shape nan\nopenbl_crosshair_color 12345\n", &original);
    CHECK(original.crosshair_shape == 0);
    CHECK(original.crosshair_color == 0);
}

TEST_CASE("Mobile UI: custom aim marks are centered and legible with no sprite assets") {
    struct Surface {
        float w,h;
        int colored = 0, borders = 0;
        float x0 = 1e6f, y0 = 1e6f, x1 = 0, y1 = 0;
        float width() const { return w; }
        float height() const { return h; }
        void fill(render::UiRect r, render::UiColor c) {
            if (c.r == 0 && c.g == 0 && c.b == 0) { ++borders; return; }
            CHECK(c.g == 1.f);
            ++colored;
            x0 = std::min(x0,r.x); y0 = std::min(y0,r.y);
            x1 = std::max(x1,r.x+r.w); y1 = std::max(y1,r.y+r.h);
        }
    };
    for (const auto h : {270.f, 540.f, 1080.f}) {
        for (int shape = 1; shape <= 6; ++shape) {
            Surface canvas{h*2.22f,h};
            ui::draw_aim_mark(canvas, static_cast<game::CrosshairShape>(shape), ui::crosshair_color(3, {}));
            if (shape == 6) { CHECK(canvas.colored == 0); CHECK(canvas.borders == 0); continue; }
            CHECK(canvas.colored > 0);
            CHECK(canvas.borders > 0);
            CHECK(std::abs(canvas.x0 + canvas.x1 - canvas.w) < 2.f);
            CHECK(std::abs(canvas.y0 + canvas.y1 - canvas.h) < 2.f);
            if (shape == 3) CHECK(canvas.x1-canvas.x0 > canvas.y1-canvas.y0);
        }
    }
}

TEST_CASE("Mobile UI: the weapon list and discipline wheel exclude medicine and preserve keyboard slots") {
    using namespace app::touch;
    using K = Option::Kind;
    using T = sim::Character::HotkeyType;
    auto rules = test::character_rules();
    rules.item_defs["item_w_fists"].activations.push_back({{"Dmg", "2 Bashing Close_Combat"}});
    auto& gun = rules.item_defs["item_w_test"];
    gun.type = "weapon_firearm";
    gun.magazine = 6;
    gun.sprite = "hud/Weapon_Selected";
    gun.sprite_unselected = "hud/Weapon";
    rules.item_defs["item_g_wallet"].type = "generic";
    rules.item_defs["item_g_wallet"].activations.push_back({{"Dmg", "2 Bashing Close_Combat"}});
    rules.item_defs["item_g_bloodpack"].type = "bloodpack";
    rules.item_defs["item_g_drugs_pill_bottle"].type = "generic";
    rules.item_defs["item_g_drugs_perscription_bottle"].type = "generic";
    rules.item_defs["item_g_drugs_prescription_bottle"].type = "generic";
    rules.item_defs["item_g_werewolf_bloodpack"].type = "powerup";
    rules.stats.back().stats.front().fields.emplace_back("Gfx_Orb", "hud/custom_orb");
    sim::Character c(rules);
    c.set("Auspex",1);
    c.items = {{"item_w_test",1},{"item_g_bloodpack",2},{"item_g_drugs_pill_bottle",3},
               {"item_g_wallet",1},{"item_g_werewolf_bloodpack",1}, {"item_g_drugs_perscription_bottle",1},
               {"item_g_drugs_prescription_bottle",1}};
    c.hotkeys[1] = {T::Ranged,"item_w_test",0};
    c.hotkeys[7] = {T::Discipline,"Auspex",0};
    c.hotkeys[9] = {T::Bloodpack,{},0};
    const std::vector<std::string> candidates{"item_w_fists","item_w_test","item_g_bloodpack","item_g_wallet",
                                               "item_g_drugs_pill_bottle", "item_g_drugs_perscription_bottle"};
    c.ammo["item_w_test"] = 12;
    const auto first = wheel_menu(c, Arsenal, candidates, {}, {});
    REQUIRE(first.size() == 2);
    CHECK(first[1].loaded == 6);
    CHECK(c.magazines.empty());
    c.magazines["item_w_test"] = 0;
    const auto weapons = wheel_menu(c, Arsenal, candidates, "item_w_test", {});
    const auto skills = wheel_menu(c, Blood, candidates, {}, {});
    REQUIRE(weapons.size() == 2);
    for (const auto& o : weapons) CHECK(o.kind == K::Weapon);
    CHECK(weapons[1].art == "hud/weapon");
    CHECK(weapons[1].current);
    CHECK(weapons[1].loaded == 0);
    CHECK(weapons[1].reserve == 12);
    REQUIRE(skills.size() == 2);
    CHECK(skills[0].kind == K::Discipline);
    CHECK(skills[0].orb == "hud/custom_orb");
    CHECK(skills[0].rank == 1);
    CHECK(skills[1].kind == K::BloodPack);
    CHECK(skills[1].count == 2);
    CHECK(c.hotkeys[1].name == "item_w_test");
    CHECK(c.hotkeys[7].name == "Auspex");
    CHECK(c.hotkeys[9].type == T::Bloodpack);
    CHECK(c.items.at("item_g_drugs_pill_bottle") == 3);
    CHECK(c.items.at("item_g_bloodpack") == 2);
    CHECK(owned_pack(c, "item_g_bloodpack"));
    CHECK_FALSE(owned_pack(c, "item_g_werewolf_bloodpack"));
    CHECK_FALSE(owned_pack(c, "item_g_drugs_pill_bottle"));
    c.items.erase("item_g_bloodpack");
    CHECK_FALSE(available(c, Blood, skills[1]));
    for (const auto key : {"item_g_bluebloodpack", "item_g_eldervitaepack"}) {
        rules.item_defs[key].type = "bloodpack";
        c.items[key] = 1;
        CHECK(owned_pack(c, key));
    }
    const auto bags = wheel_menu(c, Blood, {}, {}, "item_g_bluebloodpack");
    REQUIRE(bags.size() == 3);
    CHECK_FALSE(bags[0].current);
    CHECK(bags[1].current);
    CHECK_FALSE(bags[2].current);
    c.items.erase("item_w_test");
    CHECK_FALSE(available(c,Arsenal,weapons[1]));
    CHECK_FALSE(available(c,Arsenal,skills[0]));
    CHECK_FALSE(available(c,Blood,weapons[0]));
    c.set("Auspex",0);
    CHECK_FALSE(available(c,Blood,skills[0]));
}

TEST_CASE("Mobile UI: three weapons have illustrated rows with names, ammunition and an equipped marker") {
    using namespace app::touch;
    Wheel wheel;
    using K = Option::Kind;
    Option fists{"fists", "Fists", K::Weapon}, knife{"knife", "Knife", K::Weapon}, gun{"gun", "Colt", K::Weapon};
    fists.art = "hands";
    knife.selected_art = "blade"; // Only one sprite state available.
    gun.ranged = gun.current = true;
    gun.selected_art = "pistol";
    gun.loaded = 4;
    gun.reserve = 23;
    wheel.open(Arsenal, {fists, knife, gun});
    HudCanvas canvas;
    canvas.loaded = {"hands", "blade", "pistol"};
    std::set<std::string> labels;
    draw_wheel(canvas, wheel, canvas.width() / canvas.height(),
               [](Icon, float, float, float) { FAIL("A weapon row must not be a generic action button"); },
               [&](float, float, std::string_view name, float, render::UiColor, bool = false) { labels.emplace(name); },
               [](render::UiRect, ButtonState) {});
    for (auto name : {"Fists", "Knife", "Colt", "Equipped   4 / 23"}) CHECK(labels.contains(name));
    for (auto name : {"hands", "blade", "pistol", "hud/itemframe_active"}) CHECK(canvas.images.contains(name));
    CHECK_FALSE(labels.contains("Shortcuts"));
    CHECK_FALSE(labels.contains("Edit"));
}

TEST_CASE("Mobile UI: a targeted power can only be picked at a learned level") {
    using namespace app::touch;
    auto rules = test::character_rules();
    auto& stat = rules.stats.back().stats.back();
    stat.fields.emplace_back("Is_Instant", "0");
    for (int i = 1; i <= 3; ++i) {
        formats::DisciplineTarget power;
        power.discipline = stat.internal_name;
        power.level = i;
        power.name = "Power " + std::to_string(i);
        power.blood_cost = 1;
        rules.discipline_targets.push_back(power);
    }
    sim::Character c(rules);
    c.set(stat.internal_name, 2);
    const auto menu = wheel_menu(c, Blood, {}, {}, {});
    REQUIRE(menu.size() == 2);
    auto pick = menu.back();
    CHECK(pick.level == 2);
    CHECK(pick.label == "Power 2");
    CHECK(available(c, Blood, pick));
    pick.level = 0;
    CHECK_FALSE(available(c, Blood, pick));
    pick.level = 3;
    CHECK_FALSE(available(c, Blood, pick));
    c.set(stat.internal_name, 1);
    CHECK_FALSE(available(c, Blood, menu.back()));
    CHECK(available(c, Blood, menu.front()));
}

TEST_CASE("Mobile UI: the wheel uses the game's orb, then the available tile, then the action icon") {
    using namespace app::touch;
    Wheel wheel;
    Option power{"Auspex", "Auspex", Option::Kind::Discipline};
    power.orb = "custom";
    power.art = "tile";
    power.selected_art = "tile_sel";
    power.current = true;
    wheel.open(Blood, {power});
    for (const std::string art : {"custom", "tile", "tile_sel", ""}) {
        HudCanvas canvas;
        if (!art.empty()) canvas.loaded.insert(art);
        int stamps = 0;
        bool named = false;
        draw_wheel(canvas, wheel, canvas.width() / canvas.height(),
                   [&](Icon icon, float, float, float) { ++stamps; CHECK(icon == Blood); },
                   [&](float, float, std::string_view name, float, render::UiColor, bool = false) { named |= name == "Auspex"; },
                   [](render::UiRect, ButtonState) {});
        CHECK(named);
        if (art.empty()) CHECK(stamps > 0);
        else {
            CHECK(stamps == 0);
            CHECK(canvas.images.contains(art));
        }
    }
}

TEST_CASE("Mobile UI: auxiliary pictures refresh without throttling game ticks") {
    double last = -1;
    CHECK(game::refresh_picture(0, false, 1.0/15, last)); // Initialize even offscreen.
    CHECK_FALSE(game::refresh_picture(.1, false, 1.0/15, last));
    CHECK(game::refresh_picture(.1, true, 1.0/15, last));
    CHECK_FALSE(game::refresh_picture(.12, true, 1.0/15, last));
    CHECK(game::refresh_picture(.2, true, 1.0/15, last));
    CHECK(game::refresh_picture(0, true, 1.0/15, last)); // Restore/rewind.
}

TEST_CASE("Mobile UI: pause quick actions respect save eligibility") {
    using M = ui::MainMenu;
    using B = M::Button;
    auto has = [](M::Mode mode, B button) {
        const auto list = M::buttons(mode);
        return std::find(list.begin(), list.end(), button) != list.end();
    };
    CHECK(has(M::Mode::InGame, B::QuickSave));
    CHECK(has(M::Mode::InGame, B::QuickLoad));
    for (const auto mode : {M::Mode::Start, M::Mode::NoSave, M::Mode::Dead}) CHECK_FALSE(has(mode, B::QuickSave));
    CHECK_FALSE(has(M::Mode::Start, B::QuickLoad));
    CHECK(has(M::Mode::Dead, B::QuickLoad));
    CHECK(has(M::Mode::NoSave, B::QuickLoad));
}

TEST_CASE("Mobile UI: native schema edits only the draft and validates values") {
    formats::Localization strings;
    ui::OptionsDialog dialog(strings, {}, {}, {"1200 x 540", "2400 x 1080"});
    game::Settings original;
    original.fps_max = 47;
    dialog.open(original, {});
    auto fields = dialog.mobile_controls();
    std::set<int> ids;
    for (const auto& field : fields) {
        CHECK(ids.insert(field.id).second);
        CHECK(field.tab != ui::OptionsDialog::Tab::Keyboard);
    }
    auto find = [&](const char* label) {
        auto it = std::find_if(fields.begin(), fields.end(), [&](const auto& f) { return f.label == label; });
        REQUIRE(it != fields.end());
        return it->id;
    };
    CHECK(dialog.mobile_set(find("Volume"), 0.25f));
    CHECK(dialog.settings().volume == doctest::Approx(.25f));
    CHECK(original.volume != doctest::Approx(.25f));
    CHECK(dialog.mobile_set(find("Volume"), 10));
    CHECK(dialog.settings().volume == 1);
    CHECK_FALSE(dialog.mobile_set(find("Volume"), std::numeric_limits<float>::quiet_NaN()));
    CHECK_FALSE(dialog.mobile_set(find("Renderer"), -1));
    CHECK_FALSE(dialog.mobile_set(find("Renderer"), 0.5f));
    CHECK_FALSE(dialog.mobile_set(find("Renderer"), 2));
    CHECK_FALSE(dialog.mobile_set(find("Show FPS"), 2));
    CHECK_FALSE(dialog.mobile_set(99999, 0));
    CHECK(dialog.mobile_set(find("Fullscreen"), 0));
    CHECK(dialog.settings().windowed);
    const auto fps = std::find_if(fields.begin(), fields.end(), [](const auto& f) { return f.label == "Frame rate limit"; });
    REQUIRE(fps != fields.end());
    const auto custom = std::find(fps->choices.begin(), fps->choices.end(), "47");
    REQUIRE(custom != fps->choices.end());
    CHECK(dialog.mobile_set(fps->id, static_cast<float>(custom - fps->choices.begin())));
    CHECK(dialog.settings().fps_max == 47);
    dialog.open(original, {}); // Cancel/reopen drops the entire draft.
    CHECK(dialog.settings().volume == original.volume);
    CHECK(dialog.settings().windowed == original.windowed);
}

TEST_CASE("Mobile UI: exported presets match engine presets without changing unrelated options") {
    formats::Localization strings;
    ui::OptionsDialog dialog(strings, {}, {}, {"1200 x 540"});
    game::Settings settings;
    settings.fps_max = 47;
    settings.resolution = 0;
    settings.graphics_backend = 1;
    dialog.open(settings, {});
    const auto before = dialog.mobile_controls();
    const auto presets = dialog.mobile_presets();
    const auto after = dialog.mobile_controls();
    REQUIRE(before.size() == after.size());
    for (std::size_t i = 0; i < before.size(); ++i) CHECK(before[i].value == after[i].value);
    const auto preset = std::find_if(before.begin(), before.end(), [](const auto& c) { return c.preset; });
    REQUIRE(preset != before.end());
    REQUIRE(presets.size() == 4);
    for (int p = 0; p < 4; ++p) {
        dialog.open(settings, {});
        CHECK(dialog.mobile_set(preset->id, static_cast<float>(p)));
        const auto applied = dialog.mobile_controls();
        for (const auto [id, value] : presets[static_cast<std::size_t>(p)]) {
            const auto field = std::find_if(applied.begin(), applied.end(), [&](const auto& c) { return c.id == id; });
            REQUIRE(field != applied.end());
            CHECK(field->value == value);
        }
        CHECK(dialog.settings().fps_max == 47);
        CHECK(dialog.settings().graphics_backend == 1);
        CHECK(dialog.settings().resolution == 0);
    }
    // A visual tweak made after the preset must survive the handoff.
    auto fields = dialog.mobile_controls();
    const auto bloom = std::find_if(fields.begin(), fields.end(), [](const auto& c) { return c.label == "Bloom"; });
    REQUIRE(bloom != fields.end());
    CHECK(dialog.mobile_set(bloom->id, 0));
    dialog.edit_keyboard();
    CHECK(dialog.tab() == ui::OptionsDialog::Tab::Keyboard);
    CHECK_FALSE(dialog.settings().bloom);
}

TEST_CASE("Mobile UI: touch customization validates, persists and cancels") {
    formats::Localization strings;
    ui::OptionsDialog dialog(strings, {}, {}, {"1200 x 540"});
    game::Settings original;
    dialog.open(original, {});
    const auto fields = dialog.mobile_controls();
    const auto swipe = std::find_if(fields.begin(), fields.end(), [](const auto& f) { return f.label == "Swipe sensitivity"; });
    REQUIRE(swipe != fields.end());
    CHECK(dialog.mobile_set(swipe->id, 2));
    CHECK(dialog.settings().swipe_sensitivity == 2);
    CHECK(dialog.settings().sensitivity == original.sensitivity);
    CHECK(dialog.mobile_set(1000, .5f));
    CHECK(dialog.mobile_set(1001, .75f));
    CHECK(dialog.mobile_set(1002, 5));
    CHECK(dialog.mobile_set(1003, 0));
    const auto draft = dialog.settings();
    CHECK(draft.touch_layout[0].size == doctest::Approx(1.8f));
    CHECK(draft.touch_layout[0].opacity == doctest::Approx(.15f));
    game::Settings read;
    game::Bindings bindings;
    bindings.run(game::config_text({}, draft), &read);
    CHECK(read == draft);
    dialog.open(original, {});
    CHECK(dialog.settings().touch_layout == original.touch_layout);
    CHECK(dialog.settings().swipe_sensitivity == 1);
    bindings.run("mobile_swipe_sensitivity nan\nmobile_button_attack_x nan\nmobile_button_attack_size inf\n", &read);
    CHECK(read.swipe_sensitivity == 1);
    CHECK(read.touch_layout[0].x == -1);
    CHECK(read.touch_layout[0].size == 1);
    for (const float aspect : {1.33f, 1.78f, 2.22f, 2.6f}) {
        const auto b = game::place_touch_button(0, {0, 1, 1.8f, .15f}, aspect);
        CHECK(b.x >= b.radius);
        CHECK(b.x + b.radius <= aspect + .00001f);
        CHECK(b.y >= b.radius);
        CHECK(b.y + b.radius <= 1.00001f);
    }
    CHECK(game::swipe_input_gain(2, 3) * 3 == doctest::Approx(game::swipe_input_gain(2, 12) * 12));
}
