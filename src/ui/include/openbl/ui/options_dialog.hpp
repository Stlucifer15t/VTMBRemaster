#pragma once

// The options menu (docs/UI.md#options): gameui.dll's COptionsDialog over
// the main menu, a tab per page (Keyboard, Mouse, Audio, Video, Visual,
// Gameplay) laid out by resource/OptionsSub*.res, then OK and Cancel. The
// pages' check boxes, sliders and drop-down lists edit a copy of the
// settings, and the Keyboard page a copy of the key bindings (Set New Key,
// Clear Key, Use Defaults), which OK keeps and Cancel drops.

#include "openbl/formats/localization.hpp"
#include "openbl/game/options.hpp"
#include "openbl/render/ui_renderer.hpp"

#include <optional>
#include <string>
#include <vector>

namespace openbl::ui {

class OptionsDialog {
public:
    // `resolutions`: the Video page's screen sizes ("1280 x 720");
    // `defaults`: cfg/default.cfg's bindings (Use Defaults).
    OptionsDialog(render::UiRenderer& ui, const formats::Localization& strings, game::KeyTable keys,
                  game::Bindings defaults, std::vector<std::string> resolutions);
    // Headless state/schema access for native platform UIs and regression tests.
    OptionsDialog(const formats::Localization& strings, game::KeyTable keys,
                  game::Bindings defaults, std::vector<std::string> resolutions);

    enum class Tab { Keyboard, Mouse, Audio, Video, Visual, Gameplay, Touch };
    void open(const game::Settings& settings, const game::Bindings& bindings, Tab tab = Tab::Keyboard);
    const game::Settings& settings() const { return edited_; }
    const game::Bindings& bindings() const { return bindings_; }
    Tab tab() const { return tab_; }
    // Set New Key was clicked: the next key or button pressed (by its name,
    // platform::Input's) is bound to the selected action; Escape gives up.
    bool capturing() const { return capturing_; }
    void key(std::string_view name);

    enum class Action { None, Ok, Cancel };
    // The mouse at (x, y), the left button `held` (a slider follows it).
    void point(float x, float y, bool held);
    Action click(float x, float y);
    void scroll(int rows);

    void draw();

    struct MobileControl {
        enum class Kind { Check, Slider, Combo, Note } kind;
        int id; // tab * 100 + control index; layout properties start at 1000.
        Tab tab;
        std::string label;
        float value = 0, lo = 0, hi = 1;
        std::vector<std::string> choices;
        bool preset = false;
        bool layout = false; // Edited on the native visual layout canvas, not a normal row.
    };
    std::vector<MobileControl> mobile_controls();
    // Same authoritative ranges, inversion, FPS choices and preset behavior as click().
    bool mobile_set(int id, float value);
    void edit_keyboard() { tab_ = Tab::Keyboard; }
    // Only fields controlled by graphics presets. Does not change the edited state.
    std::vector<std::vector<std::pair<int, float>>> mobile_presets();

private:
    // A control of a page, at its .res place (units from the page's corner).
    struct Control {
        using Kind = MobileControl::Kind;
        Kind kind;
        float x, y, w, h;
        std::string label;
        bool* check = nullptr;
        bool inverted = false; // Ticked when *check is false.
        float* value = nullptr;
        float lo = 0, hi = 1;
        std::string lo_label, hi_label;
        int* choice = nullptr;
        std::vector<std::string> choices;
    };
    std::vector<Control> controls();
    void apply_preset(int preset);
    std::string text(const char* token, const char* fallback) const;
    // 1280x720 coordinates (measured on footage) and page units to the screen.
    render::UiRect px(float x, float y, float w, float h) const;
    render::UiRect page(float x, float y, float w, float h) const;
    render::UiRect slider_track(const Control& c) const;
    render::UiRect combo_box(const Control& c) const;
    void draw_keyboard();

    render::UiRenderer& ui() const { return *renderer_; }
    render::UiRenderer* renderer_ = nullptr; // Not needed for native schema/state access.
    const formats::Localization& strings_;
    game::KeyTable table_;
    game::Bindings defaults_, bindings_;
    std::vector<game::KeyBinding> keys_; // The rows, from bindings_.
    std::vector<std::string> resolutions_;
    game::Settings edited_;
    // The Frame rate limit's choices (game::kFrameRateLimits, with the
    // settings' own fps_max if it is not one of them) and the one chosen.
    std::vector<float> fps_values_;
    int fps_choice_ = 0;
    int applied_preset_ = -1; // The preset the Visual page's fields last came from.
    bool capturing_ = false;
    Tab tab_ = Tab::Keyboard;
    std::optional<std::size_t> dragging_; // A slider, by its index in controls().
    std::optional<std::size_t> dropped_;  // An open drop-down list.
    std::optional<std::size_t> key_selected_;
    std::size_t key_first_ = 0;
};

} // namespace openbl::ui
