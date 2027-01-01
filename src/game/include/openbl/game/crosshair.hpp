#pragma once

#include <array>
#include <cmath>
#include <cstddef>

namespace openbl::game {

// Stable config/display order. Automatic retains the weapon's own sights.
enum class CrosshairShape { Automatic, Dot, Plus, Dash, Ring, Diagonal, Off };
inline constexpr std::array kCrosshairShapes{"Automatic", "Dot", "Plus (+)", "Dash (-)", "Ring", "Cross (X)", "Off"};
inline constexpr std::array kCrosshairColors{"Automatic", "White", "Red", "Green", "Cyan", "Gold", "Magenta"};

inline int crosshair_choice(float value, std::size_t count) {
    return std::isfinite(value) && value >= 0 && value < static_cast<float>(count) && value == std::floor(value)
               ? static_cast<int>(value) : 0;
}

} // namespace openbl::game
