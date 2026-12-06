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

// A clip's crop from its params; anything malformed or out of range reads as no crop.
inline Crop cropOf(const Json& params)
{
    Crop c;
    if (!params.is_object() || !params.contains("crop")) return c;
    const Json& a = params["crop"];
    if (!a.is_array() || a.size() != 4) return c;
    for (const Json& v : a)
        if (!v.is_number()) return c;
    const Crop read{a[0].get<double>(), a[1].get<double>(), a[2].get<double>(), a[3].get<double>()};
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

// A line drawn just inside the edge of a video clip's picture, following its shape (a ring round a webcam
// bubble). Its width is a fraction of the picture's shorter side. Saved in the clip's params as
// "border": {"width", "color": "#rrggbb"}, only when there is one; set with clip.set-border.
struct Border {
    double width = 0; // 0: none
    std::array<float, 3> rgb{1, 1, 1};
    [[nodiscard]] bool none() const { return width <= 0; }
};
constexpr double kMaxBorder = 0.1;

// "#rrggbb" as 0..1 channels, or nothing when it is not one.
inline bool parseHexColor(const std::string& s, std::array<float, 3>& out)
{
    if (s.size() != 7 || s[0] != '#') return false;
    std::array<float, 3> c{};
    for (int i = 0; i < 3; ++i) {
        int v = 0;
        for (int k = 1; k <= 2; ++k) {
            const char ch = s[static_cast<std::size_t>(2 * i + k)];
            const int d = ch >= '0' && ch <= '9' ? ch - '0' : ch >= 'a' && ch <= 'f' ? ch - 'a' + 10 : ch >= 'A' && ch <= 'F' ? ch - 'A' + 10 : -1;
            if (d < 0) return false;
            v = v * 16 + d;
        }
        c[static_cast<std::size_t>(i)] = static_cast<float>(v) / 255.0f;
    }
    out = c;
    return true;
}

inline Border borderOf(const Json& params)
{
    Border b;
    if (!params.is_object() || !params.contains("border") || !params["border"].is_object()) return b;
    const Json& j = params["border"];
    if (!j.contains("width") || !j["width"].is_number()) return b;
    std::array<float, 3> rgb{1, 1, 1};
    if (j.contains("color") && (!j["color"].is_string() || !parseHexColor(j["color"].get<std::string>(), rgb))) return b;
    b.width = std::clamp(j["width"].get<double>(), 0.0, kMaxBorder);
    b.rgb = rgb;
    return b;
}

} // namespace camawesome::core
