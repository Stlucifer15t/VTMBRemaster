#include <doctest/doctest.h>
#include "openbl/ui/main_menu.hpp"
#include "openbl/ui/options_dialog.hpp"
#include "openbl/game/visual_refresh.hpp"
#include <algorithm>
#include <cmath>
#include <limits>
#include <set>

using namespace openbl;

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
