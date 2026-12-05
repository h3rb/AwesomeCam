// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "camawesome/core/CommandBus.hpp"

#include <algorithm>
#include <array>
#include <string>

namespace camawesome::core {

// The project's look: the picture set in from the edges of the frame on a background, with rounded corners
// and a shadow. Saved in the project as "look"; set with project.set-look.
struct Look {
    double padding = 0;      // each side, as a fraction of the canvas (0 to 0.3): 0 leaves the picture full frame
    double radius = 0;       // corner radius, canvas pixels
    bool shadow = false;
    std::string background;  // a preset (backgroundPresets) or #rrggbb; empty: black

    [[nodiscard]] bool active() const { return padding > 0 || radius > 0; }
    // The picture's place on the 1920 x 1080 canvas: x, y, w, h (the same 16:9 shape, smaller).
    [[nodiscard]] std::array<double, 4> inner() const
    {
        const double k = 1 - 2 * std::clamp(padding, 0.0, 0.3);
        return {1920 * (1 - k) / 2, 1080 * (1 - k) / 2, 1920 * k, 1080 * k};
    }
};

inline Look lookOf(const Json& j)
{
    Look l;
    if (!j.is_object()) return l;
    l.padding = std::clamp(j.value("padding", 0.0), 0.0, 0.3);
    l.radius = std::clamp(j.value("radius", 0.0), 0.0, 200.0);
    l.shadow = j.value("shadow", false);
    l.background = j.value("background", std::string());
    return l;
}

// The background presets: name, then the gradient's top and bottom colours.
struct BackgroundPreset {
    const char* name;
    const char* top;
    const char* bottom;
};
inline const std::array<BackgroundPreset, 6>& backgroundPresets()
{
    static constexpr std::array<BackgroundPreset, 6> presets = {{
        {"midnight", "#312e81", "#0f172a"},
        {"ocean", "#0ea5e9", "#4338ca"},
        {"sunset", "#f97316", "#be185d"},
        {"forest", "#34d399", "#065f46"},
        {"graphite", "#52525b", "#18181b"},
        {"paper", "#f4f4f5", "#d4d4d8"},
    }};
    return presets;
}

// The top and bottom colours for `background`: a preset's, a #rrggbb used for both, or black.
inline std::array<std::string, 2> backgroundColors(const std::string& background)
{
    for (const auto& p : backgroundPresets())
        if (background == p.name) return {p.top, p.bottom};
    if (background.size() == 7 && background[0] == '#') return {background, background};
    return {"#000000", "#000000"};
}

} // namespace camawesome::core
