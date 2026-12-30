#include <doctest/doctest.h>
#include "openbl/ui/main_menu.hpp"
#include "openbl/ui/options_dialog.hpp"
#include <algorithm>
#include <cmath>
#include <limits>
#include <set>

using namespace openbl;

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
