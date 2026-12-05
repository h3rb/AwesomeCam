// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "camawesome/core/Timeline.hpp"

#include <algorithm>
#include <cmath>
#include <vector>

namespace camawesome::core {

// Keyframes move a video clip's picture over time (decision 0030): an offset of its centre in canvas
// pixels, a scale about its centre, an opacity and a rotation, each eased from one keyframe to the next and
// held before the first and after the last. A keyframe is timed in the clip's file (source time), so
// trimming, splitting or cutting the clip keeps every keyframe on the frame it was set on. Kept in the
// clip's params as "keyframes": [{at (s in the file), x, y, scale, opacity, rotation}], in time order.

struct Motion {
    double x = 0;        // canvas pixels the centre moves right
    double y = 0;        // and down
    double scale = 1;    // about the centre
    double opacity = 1;  // times the layer's own
    double rotation = 0; // degrees, clockwise
    bool operator==(const Motion&) const = default;
};

struct Keyframe {
    Micros at = 0; // in the clip's file
    Motion motion;
};

// Two keyframes closer than this are the same one (half a frame at 120 fps).
inline constexpr Micros kKeyframeSnap = 4'000;

inline std::vector<Keyframe> keyframesOf(const Clip& c)
{
    std::vector<Keyframe> out;
    if (!c.params.is_object() || !c.params.contains("keyframes") || !c.params["keyframes"].is_array()) return out;
    for (const Json& k : c.params["keyframes"]) {
        if (!k.is_object() || !k.contains("at") || !k["at"].is_number()) continue;
        Keyframe f;
        f.at = static_cast<Micros>(std::llround(k["at"].get<double>() * 1e6));
        f.motion.x = k.value("x", 0.0);
        f.motion.y = k.value("y", 0.0);
        f.motion.scale = k.value("scale", 1.0);
        f.motion.opacity = k.value("opacity", 1.0);
        f.motion.rotation = k.value("rotation", 0.0);
        out.push_back(f);
    }
    std::sort(out.begin(), out.end(), [](const Keyframe& a, const Keyframe& b) { return a.at < b.at; });
    return out;
}

inline void setKeyframes(Clip& c, std::vector<Keyframe> keyframes)
{
    if (!c.params.is_object()) c.params = Json::object();
    if (keyframes.empty()) {
        c.params.erase("keyframes");
        return;
    }
    std::sort(keyframes.begin(), keyframes.end(), [](const Keyframe& a, const Keyframe& b) { return a.at < b.at; });
    Json list = Json::array();
    for (const Keyframe& k : keyframes) {
        list.push_back({{"at", static_cast<double>(k.at) / 1e6}, {"x", k.motion.x}, {"y", k.motion.y}, {"scale", k.motion.scale},
                        {"opacity", k.motion.opacity}, {"rotation", k.motion.rotation}});
    }
    c.params["keyframes"] = std::move(list);
}

// The motion at `at` (in the clip's file): eased in and out between keyframes (smoothstep), held outside.
inline Motion motionAt(const std::vector<Keyframe>& keyframes, Micros at)
{
    if (keyframes.empty()) return {};
    if (at <= keyframes.front().at) return keyframes.front().motion;
    if (at >= keyframes.back().at) return keyframes.back().motion;
    const auto next = std::upper_bound(keyframes.begin(), keyframes.end(), at, [](Micros t, const Keyframe& k) { return t < k.at; });
    const Keyframe& b = *next;
    const Keyframe& a = *(next - 1);
    const double u = static_cast<double>(at - a.at) / static_cast<double>(std::max<Micros>(b.at - a.at, 1));
    const double e = u * u * (3 - 2 * u);
    const auto mix = [e](double p, double q) { return p + (q - p) * e; };
    return {mix(a.motion.x, b.motion.x), mix(a.motion.y, b.motion.y), mix(a.motion.scale, b.motion.scale),
            mix(a.motion.opacity, b.motion.opacity), mix(a.motion.rotation, b.motion.rotation)};
}

} // namespace camawesome::core
