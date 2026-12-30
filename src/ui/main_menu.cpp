#include "openbl/ui/main_menu.hpp"

#include <algorithm>
#include <cmath>

namespace openbl::ui {

namespace {

// client.dll's names for the buttons, in Button's order (the label is
// "VMainMenu_<name>" in the localization).
constexpr const char* kNames[] = {"BTN_NEWGAME", "BTN_LOADGAME", "BTN_RELOAD",   "BTN_SAVEGAME",
                                  "BTN_OPTIONS", "BTN_MULTIPLAYER", "BTN_MANUAL", "BTN_TUTORIAL",
                                  "BTN_VIEWINTRO", "BTN_MAINMENU", "BTN_QUIT",   "BTN_CONTINUE", "BTN_MODS",
                                  "BTN_QUICKSAVE", "BTN_QUICKLOAD"};
// The English fallbacks client.dll keeps beside them.
constexpr const char* kFallbacks[] = {"New Game",   "Load Game",   "Reload",       "Save Game",
                                      "Options",    "Multiplayer", "Online Manual", "Play Tutorial",
                                      "View Intro", "Main Menu",   "Quit",         "Continue",
                                      "Mods", "Quick Save", "Quick Load"};

// The buttons' text: dark red, three quarters opaque (CVMainMenu's 168 0 0 192).
const render::UiColor kText = render::UiColor::rgba8(168, 0, 0, 192);

} // namespace

std::vector<MainMenu::Button> MainMenu::buttons(Mode mode, bool mods) {
    using B = Button;
    switch (mode) {
    case Mode::Start:
        return mods ? std::vector<B>{B::NewGame, B::LoadGame, B::Mods, B::Options, B::Quit}
                    : std::vector<B>{B::NewGame, B::LoadGame, B::Options, B::Quit};
    case Mode::InGame:
        return {B::Continue, B::QuickSave, B::QuickLoad, B::Reload, B::LoadGame, B::SaveGame, B::Options, B::MainMenu};
    case Mode::NoSave:
        return {B::Continue, B::QuickLoad, B::Reload, B::LoadGame, B::Options, B::MainMenu};
    case Mode::Dead:
        return {B::QuickLoad, B::Reload, B::LoadGame, B::MainMenu};
    }
    return {};
}

std::string MainMenu::label(Button button) const {
    const auto i = static_cast<std::size_t>(button);
    std::string text = kFallbacks[i];
    if (const auto it = strings_.tokens.find(std::string("VMainMenu_") + kNames[i]); it != strings_.tokens.end()) {
        text = it->second;
    }
    // "&New Game": the ampersand marks a shortcut letter, not drawn.
    std::erase(text, '&');
    return text;
}

std::vector<MainMenu::Placed> MainMenu::layout() const {
#ifdef __ANDROID__
    // Landscape phones cannot fit eight finger-sized rows under the old logo.
    // Pair actions in a quiet two-column panel instead of shrinking the labels.
    const auto* font = ui_.font("Dlg_Base");
    const float h = ui_.height(), gap = h * .025f;
    const float width = std::min(ui_.width() - h * .12f, h * 1.55f);
    const float cell = (width - gap) * .5f;
    const float left = (ui_.width() - width) * .5f;
    std::vector<Placed> out;
    for (const auto b : buttons(mode_, mods_)) {
        const auto i = out.size();
        Placed p{b, label(b), {left + float(i % 2) * (cell + gap), h * .32f + float(i / 2) * h * .155f, cell, h * .135f}, {}};
        const float tw = font ? ui_.text_width(*font, p.label) : 0;
        const float tall = font ? font->ascent() + font->descent() : 0;
        p.label_rect = {p.rect.x + (cell - tw) * .5f, p.rect.y + (p.rect.h - tall) * .5f, tw, tall};
        out.push_back(std::move(p));
    }
    return out;
#else
    // CVMainMenu works in 1024x768 units scaled to the screen's height (a 4:3
    // screen as tall as this one): the title 636x256 at y 35, centred; under
    // it the buttons, each as wide as the widest label plus 20 and as tall as
    // the tallest plus 4, 2 apart, the labels centred 10 left of the middle.
    const float s = ui_.height() / 768.0f;
    const render::UiFont* font = ui_.font("MainMenu");
    std::vector<Placed> out;
    float widest = 0, tallest = font ? font->ascent() + font->descent() : 0;
    for (const Button b : buttons(mode_, mods_)) {
        Placed p{b, label(b), {}, {}};
        widest = std::max(widest, font ? ui_.text_width(*font, p.label) : 0.0f);
        out.push_back(std::move(p));
    }
    const float title_y = std::floor(35 * s), title_h = std::floor(256 * s);
    const float w = std::floor(widest + 20 * s), h = std::floor(tallest + 4 * s), pitch = std::floor(h + 2 * s);
    const float x = std::floor(ui_.width() / 2 - w / 2);
    float y = title_y + title_h + 2;
    for (Placed& p : out) {
        p.rect = {x, y, w, h};
        const float tw = font ? ui_.text_width(*font, p.label) : 0.0f;
        p.label_rect = {x + std::floor((widest - tw) / 2), y + std::floor((h - tallest) / 2), tw, tallest};
        y += pitch;
    }
    return out;
#endif
}

std::optional<MainMenu::Button> MainMenu::at(float x, float y) const {
    for (const Placed& p : layout()) {
        if (x >= p.rect.x && x < p.rect.x + p.rect.w && y >= p.rect.y && y < p.rect.y + p.rect.h) {
            return p.button;
        }
    }
    return std::nullopt;
}

std::optional<MainMenu::Button> MainMenu::point(float x, float y) {
    hovered_ = at(x, y);
    return hovered_;
}

std::optional<render::UiRect> MainMenu::hovered_label() const {
    if (hovered_) {
        for (const Placed& p : layout()) {
            if (p.button == *hovered_) {
                return p.label_rect;
            }
        }
    }
    return std::nullopt;
}

void MainMenu::draw(bool buttons) {
#ifdef __ANDROID__
    const float h = ui_.height(), tw = h * .60f;
    ui_.fill({0, 0, ui_.width(), h}, {.035f, .035f, .045f, .84f});
    ui_.image("interface/mainmenu/vtm_title", {(ui_.width() - tw) * .5f, h * .035f, tw, tw * 256 / 636});
    const auto* font = ui_.font("Dlg_Base");
    if (!font || !buttons) return;
    for (const auto& p : layout()) {
        const bool selected = hovered_ == p.button;
        ui_.fill(p.rect, selected ? render::UiColor{.28f, .10f, .15f, .98f} : render::UiColor{.10f, .105f, .12f, .97f});
        if (p.button == Button::QuickSave || p.button == Button::QuickLoad)
            ui_.fill({p.rect.x, p.rect.y, std::max(2.f, h * .003f), p.rect.h}, {.56f, .22f, .30f, 1});
        ui_.text(*font, p.label_rect.x, p.label_rect.y + font->ascent(), p.label, {.90f, .88f, .86f, 1});
    }
#else
    const float s = ui_.height() / 768.0f;
    const float tw = std::floor(636 * s), th = std::floor(256 * s);
    ui_.image("interface/mainmenu/vtm_title", {std::floor(ui_.width() / 2 - tw / 2), std::floor(35 * s), tw, th});
    const render::UiFont* font = ui_.font("MainMenu");
    if (!font || !buttons) {
        return;
    }
    // Each label in a black outline one pixel wide (footage of the original;
    // the font's pages are white, so it is drawn around the text).
    const float o = std::max(1.0f, std::round(s));
    for (const Placed& p : layout()) {
        const float x = p.label_rect.x, y = p.label_rect.y + font->ascent();
        for (const auto [dx, dy] : {std::pair{-o, -o}, {0.0f, -o}, {o, -o}, {-o, 0.0f}, {o, 0.0f}, {-o, o}, {0.0f, o}, {o, o}}) {
            ui_.text(*font, x + dx, y + dy, p.label, render::UiColor{0, 0, 0, 1});
        }
        ui_.text(*font, x, y, p.label, kText);
    }
#endif
}

} // namespace openbl::ui
