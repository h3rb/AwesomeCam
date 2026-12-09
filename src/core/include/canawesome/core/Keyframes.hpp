// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "canawesome/core/Timeline.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <string>
#include <vector>

namespace canawesome::core {

// Keyframes move a video clip's picture over time (decision 0030): an offset of its centre in canvas
// pixels, a scale about its centre, an opacity and a rotation, each eased from one keyframe to the next and
// held before the first and after the last. A keyframe is timed in the clip's file (source time), so
// trimming, splitting or cutting the clip keeps every keyframe on the frame it was set on. Kept in the
// clip's params as "keyframes": [{at (s in the file), x, y, scale, opacity, rotation, sx?, sy?, corners?, ease?}],
// in time order. One keyframe holds the picture still for the whole clip.

struct Motion {
    double x = 0;        // canvas pixels the centre moves right
    double y = 0;        // and down
    double scale = 1;    // about the centre
    double opacity = 1;  // times the layer's own
    double rotation = 0; // degrees, clockwise
    double sx = 1;       // stretched across, on top of scale (1: the picture's own shape)
    double sy = 1;       // and down
    // Each corner moved off its place (top-left, top-right, bottom-right, bottom-left; x then y), as fractions
    // of the picture's width and height before rotation: a picture that is not a rectangle any more.
    std::array<double, 8> corners{};
    bool operator==(const Motion&) const = default;
    [[nodiscard]] bool warped() const
    {
        return std::any_of(corners.begin(), corners.end(), [](double v) { return v != 0; });
    }
};

// How far a corner may be pulled, as a fraction of the picture's size: further folds the picture over.
inline constexpr double kMaxCornerPull = 0.45;
inline constexpr double kMinStretch = 0.05;
inline constexpr double kMaxStretch = 20.0;

// How the picture goes from a keyframe to the next one: eased in and out (the default), at an even speed,
// or held until the next keyframe and then jumping to it.
enum class Ease { Smooth, Linear, Hold };

inline const char* easeName(Ease e)
{
    return e == Ease::Linear ? "linear" : e == Ease::Hold ? "hold" : "smooth";
}

inline Ease easeFrom(const std::string& name)
{
    return name == "linear" ? Ease::Linear : name == "hold" ? Ease::Hold : Ease::Smooth;
}

struct Keyframe {
    Micros at = 0; // in the clip's file
    Motion motion;
    Ease ease = Ease::Smooth; // towards the next keyframe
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
        f.motion.sx = std::clamp(k.value("sx", 1.0), kMinStretch, kMaxStretch);
        f.motion.sy = std::clamp(k.value("sy", 1.0), kMinStretch, kMaxStretch);
        if (k.contains("corners") && k["corners"].is_array() && k["corners"].size() == 8) {
            for (std::size_t i = 0; i < 8; ++i)
                if (k["corners"][i].is_number()) f.motion.corners[i] = std::clamp(k["corners"][i].get<double>(), -kMaxCornerPull, kMaxCornerPull);
        }
        f.ease = easeFrom(k.value("ease", std::string("smooth")));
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
        Json j = {{"at", static_cast<double>(k.at) / 1e6}, {"x", k.motion.x}, {"y", k.motion.y}, {"scale", k.motion.scale},
                  {"opacity", k.motion.opacity}, {"rotation", k.motion.rotation}};
        if (k.motion.sx != 1) j["sx"] = k.motion.sx;
        if (k.motion.sy != 1) j["sy"] = k.motion.sy;
        if (k.motion.warped()) j["corners"] = k.motion.corners;
        if (k.ease != Ease::Smooth) j["ease"] = easeName(k.ease);
        list.push_back(std::move(j));
    }
    c.params["keyframes"] = std::move(list);
}

// The motion at `at` (in the clip's file): between two keyframes as the first one's ease says (smoothstep,
// straight, or held), held before the first and after the last.
inline Motion motionAt(const std::vector<Keyframe>& keyframes, Micros at)
{
    if (keyframes.empty()) return {};
    if (at <= keyframes.front().at) return keyframes.front().motion;
    if (at >= keyframes.back().at) return keyframes.back().motion;
    const auto next = std::upper_bound(keyframes.begin(), keyframes.end(), at, [](Micros t, const Keyframe& k) { return t < k.at; });
    const Keyframe& b = *next;
    const Keyframe& a = *(next - 1);
    const double u = static_cast<double>(at - a.at) / static_cast<double>(std::max<Micros>(b.at - a.at, 1));
    const double e = a.ease == Ease::Hold ? 0.0 : a.ease == Ease::Linear ? u : u * u * (3 - 2 * u);
    const auto mix = [e](double p, double q) { return p + (q - p) * e; };
    Motion m{mix(a.motion.x, b.motion.x), mix(a.motion.y, b.motion.y), mix(a.motion.scale, b.motion.scale),
             mix(a.motion.opacity, b.motion.opacity), mix(a.motion.rotation, b.motion.rotation),
             mix(a.motion.sx, b.motion.sx), mix(a.motion.sy, b.motion.sy)};
    for (std::size_t i = 0; i < 8; ++i) m.corners[i] = mix(a.motion.corners[i], b.motion.corners[i]);
    return m;
}

// `m` changed the way `from` became `to`, for moving a whole clip's animation at once: offsets and turns
// add, sizes multiply, opacity and corner pulls add (and stay in range).
inline Motion shiftMotion(const Motion& m, const Motion& from, const Motion& to)
{
    Motion out = m;
    out.x = m.x + (to.x - from.x);
    out.y = m.y + (to.y - from.y);
    out.rotation = m.rotation + (to.rotation - from.rotation);
    const auto ratio = [](double a, double b) { return a > 1e-9 ? b / a : 1.0; };
    out.scale = std::clamp(m.scale * ratio(from.scale, to.scale), 0.05, 10.0);
    out.sx = std::clamp(m.sx * ratio(from.sx, to.sx), kMinStretch, kMaxStretch);
    out.sy = std::clamp(m.sy * ratio(from.sy, to.sy), kMinStretch, kMaxStretch);
    out.opacity = std::clamp(m.opacity + (to.opacity - from.opacity), 0.0, 1.0);
    for (std::size_t i = 0; i < 8; ++i) out.corners[i] = std::clamp(m.corners[i] + (to.corners[i] - from.corners[i]), -kMaxCornerPull, kMaxCornerPull);
    return out;
}

} // namespace canawesome::core
