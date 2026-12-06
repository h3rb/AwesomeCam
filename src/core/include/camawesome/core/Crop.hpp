// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "camawesome/core/CommandBus.hpp"

#include <algorithm>
#include <array>
#include <string>

namespace camawesome::core {

// How much of a video clip's picture is cut away at each edge, as fractions of its width and height. What
// is left stays where it was: cropping a recording to a window does not move the window. Saved in the
// clip's params as "crop": [left, top, right, bottom]; set with clip.set-crop.
struct Crop {
    double left = 0, top = 0, right = 0, bottom = 0;
    // Mirrored left to right, upside down: what is kept is turned over where it stands. Saved in the clip's
    // params as "flip" ("h", "v" or "hv"), apart from the edges; set with clip.set-flip.
    bool flipH = false, flipV = false;

    static constexpr double kMaxEach = 0.9;  // one edge
    static constexpr double kMinKept = 0.05; // what has to stay across or down

    [[nodiscard]] bool none() const { return left <= 0 && top <= 0 && right <= 0 && bottom <= 0; }
    // The part kept, in the picture's own 0..1 coordinates: x, y, w, h.
    [[nodiscard]] std::array<double, 4> kept() const { return {left, top, 1 - left - right, 1 - top - bottom}; }
    [[nodiscard]] bool valid() const
    {
        const auto in = [](double v) { return v >= 0 && v <= kMaxEach; };
        return in(left) && in(top) && in(right) && in(bottom) && 1 - left - right >= kMinKept - 1e-9 &&
               1 - top - bottom >= kMinKept - 1e-9;
    }
};

// A clip's crop from its params, with its flip; anything malformed or out of range reads as no crop.
inline Crop cropOf(const Json& params)
{
    Crop c;
    if (!params.is_object()) return c;
    if (params.contains("flip") && params["flip"].is_string()) {
        const std::string f = params["flip"].get<std::string>();
        c.flipH = f.find('h') != std::string::npos;
        c.flipV = f.find('v') != std::string::npos;
    }
    if (!params.contains("crop")) return c;
    const Json& a = params["crop"];
    if (!a.is_array() || a.size() != 4) return c;
    for (const Json& v : a)
        if (!v.is_number()) return c;
    const Crop read{a[0].get<double>(), a[1].get<double>(), a[2].get<double>(), a[3].get<double>(), c.flipH, c.flipV};
    return read.valid() ? read : c;
}

// The outline a video clip's picture is drawn in: "rect" (as it is), "rounded" (rounded corners) or
// "circle" (the middle square of what is left after the crop, as a circle: a webcam bubble). Saved in the
// clip's params as "shape", only when not "rect"; set with clip.set-shape.
inline std::string shapeOf(const Json& params)
{
    if (!params.is_object()) return "rect";
    const std::string s = params.value("shape", std::string("rect"));
    return s == "rounded" || s == "circle" ? s : "rect";
}

} // namespace camawesome::core
