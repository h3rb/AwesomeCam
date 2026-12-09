// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "canawesome/core/Timeline.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace canawesome::core {

// Transitions (decision 0027). A video clip can have one at its start: it plays over the clip's first
// `duration`. When the clip touches the one before it on the same track, that clip keeps playing past its
// end for as long (further into its file, or held on its last frame) and the two blend; otherwise the clip
// comes in over whatever is below it. Kept in the clip's params as "transition": {type, duration (s)}.
// A clip can also go out over its last `duration` ("transitionOut"): it leaves the way it would come in,
// played backwards (and leftwards), to what is below it. That is how the last clip fades to black. A touching
// next clip's transition in takes the place of this one.

// The wipes: the incoming clip shows through a shape that grows over the outgoing one, drawn by layer.frag
// (its wipe uniform, the pattern's number being its place in this list, counted from 1).
inline const std::vector<std::string>& wipePatterns()
{
    static const std::vector<std::string> patterns = {
        "wipe-right", "wipe-left", "wipe-down", "wipe-up", "wipe-diagonal", "iris", "iris-box", "diamond", "clock",
        "barn-vertical", "barn-horizontal", "blinds", "blinds-vertical", "checker", "star", "heart", "mosaic", "panels",
        "cross", "spiral", "fan", "zigzag", "ink", "dither", "peel", "iris-close", "radial-out", "triangle", "split-diagonal"};
    return patterns;
}

// Its wipe pattern's number (1 on), or 0 when `type` is not a wipe.
inline int wipePattern(const std::string& type)
{
    const auto& w = wipePatterns();
    const auto it = std::find(w.begin(), w.end(), type);
    return it == w.end() ? 0 : static_cast<int>(it - w.begin()) + 1;
}

inline const std::vector<std::string>& transitionTypes()
{
    static const std::vector<std::string> types = [] {
        std::vector<std::string> t = {"dissolve", "fade", "slide", "push", "zoom", "cut", "slide-left", "slide-up", "slide-down",
                                      "push-right", "push-up", "push-down", "spin", "stretch", "flip", "cube", "whip", "swing",
                                      // Entrances and exits: best at a clip's start or end with nothing touching it.
                                      "drop-in", "drop-out", "slide-through", "drift", "paper-fall", "paper-pile", "roll", "fold"};
        t.insert(t.end(), wipePatterns().begin(), wipePatterns().end());
        return t;
    }();
    return types;
}

struct Transition {
    std::string type;  // one of transitionTypes(); empty: none
    Micros duration = 0;
};

// The transition at a clip's start ("transition") or its end ("transitionOut").
inline Transition transitionOf(const Clip& c, const char* key = "transition")
{
    Transition t;
    if (!c.params.is_object() || !c.params.contains(key)) return t;
    const Json& j = c.params[key];
    if (!j.is_object()) return t;
    t.type = j.value("type", std::string());
    if (std::find(transitionTypes().begin(), transitionTypes().end(), t.type) == transitionTypes().end()) return {};
    t.duration = std::clamp(static_cast<Micros>(j.value("duration", 0.5) * 1e6), Micros{0}, c.duration);
    if (t.duration <= 0) return {};
    return t;
}

// How a clip is drawn at one moment of a transition: its opacity, an offset in canvas widths and heights,
// and a scale about its centre.
struct TransitionLook {
    double opacity = 1;
    double dx = 0;
    double dy = 0;
    double scale = 1;
    double rotation = 0; // degrees
    double sx = 1;       // squeezed across (1: as it is)
    double sy = 1;       // and down
    std::array<double, 8> warp{}; // corners pulled off their places, as Layer::warp
    int wipe = 0;        // wipePattern(); the clip shows where the pattern has reached `wipeAt`
    double wipeAt = 0;
};

// The incoming clip's look (or the outgoing one's) `progress` (0 to 1) of the way through a transition.
inline TransitionLook transitionLook(const std::string& type, double progress, bool outgoing)
{
    const double p = std::clamp(progress, 0.0, 1.0);
    const double e = p * p * (3 - 2 * p); // ease in and out
    TransitionLook l;
    if (type == "dissolve") {
        if (!outgoing) l.opacity = p; // over the outgoing clip, which stays as it is
    } else if (type == "fade") {      // through black: out over the first half, in over the second
        l.opacity = outgoing ? std::max(0.0, 1 - 2 * p) : std::max(0.0, 2 * p - 1);
    } else if (type == "slide") {     // the incoming clip slides in from the right, over the outgoing one
        if (!outgoing) l.dx = 1 - e;
    } else if (type == "push") {      // the incoming clip pushes the outgoing one out to the left
        l.dx = outgoing ? -e : 1 - e;
    } else if (type == "zoom") {      // the outgoing clip grows and fades as the incoming one grows into place
        if (outgoing) {
            l.scale = 1 + 0.5 * e;
            l.opacity = 1 - e;
        } else {
            l.scale = 0.6 + 0.4 * e;
            l.opacity = e;
        }
    } else if (type == "cut") {       // a straight cut halfway: for a transition that is all effect
        if (!outgoing) l.opacity = p >= 0.5 ? 1 : 0;
    } else if (type == "slide-left") {
        if (!outgoing) l.dx = -(1 - e);
    } else if (type == "slide-up") {
        if (!outgoing) l.dy = 1 - e;
    } else if (type == "slide-down") {
        if (!outgoing) l.dy = -(1 - e);
    } else if (type == "push-right") {
        l.dx = outgoing ? e : -(1 - e);
    } else if (type == "push-up") {
        l.dy = outgoing ? -e : 1 - e;
    } else if (type == "push-down") {
        l.dy = outgoing ? e : -(1 - e);
    } else if (type == "whip") {      // a fast push, sharply eased: pair it with a motion blur
        const double w = p < 0.5 ? 4 * p * p * p : 1 - std::pow(-2 * p + 2, 3) / 2;
        l.dx = outgoing ? -w : 1 - w;
    } else if (type == "spin") {      // the incoming clip spins in from small, over the outgoing one
        if (!outgoing) {
            l.rotation = -360 * (1 - e);
            l.scale = 0.05 + 0.95 * e;
            l.opacity = std::min(1.0, 3 * p);
        }
    } else if (type == "stretch") {   // the incoming clip stretches open from a line down the middle
        if (!outgoing) l.sx = std::max(0.001, e);
    } else if (type == "flip") {      // a card turning over: the outgoing clip narrows to an edge, the incoming one opens
        if (outgoing) l.sx = p < 0.5 ? std::max(0.001, std::cos(p * 3.14159265358979)) : 0.001;
        else l.sx = p < 0.5 ? 0.001 : std::max(0.001, -std::cos(p * 3.14159265358979));
        if (!outgoing && p < 0.5) l.opacity = 0;
    } else if (type == "cube") {      // the two clips on the faces of a turning cube
        const double a = e * 3.14159265358979 / 2;
        const double k = 0.12; // how far the far edge shrinks
        if (outgoing) {
            l.sx = std::max(0.001, std::cos(a));
            l.dx = -(1 - std::cos(a)) / 2;
            l.warp = {0, k * std::sin(a), 0, 0, 0, 0, 0, -k * std::sin(a)};
        } else {
            l.sx = std::max(0.001, std::sin(a));
            l.dx = (1 - std::sin(a)) / 2;
            l.warp = {0, 0, 0, k * std::cos(a), 0, -k * std::cos(a), 0, 0};
        }
    } else if (type == "swing") {     // the incoming clip swings in like a door hinged on its left edge
        if (!outgoing) {
            const double c = 1 - e;
            l.sx = std::max(0.001, e);
            l.dx = -(1 - e) / 2;
            l.warp = {0, 0, 0, -0.15 * c, 0, 0.15 * c, 0, 0};
        }
    } else if (type == "drop-in") {   // falls in from above and bounces to rest
        if (!outgoing) {
            double b = 1 - p, k = 7.5625;
            // easeOutBounce
            double x = p, y;
            if (x < 1 / 2.75) y = k * x * x;
            else if (x < 2 / 2.75) { x -= 1.5 / 2.75; y = k * x * x + 0.75; }
            else if (x < 2.5 / 2.75) { x -= 2.25 / 2.75; y = k * x * x + 0.9375; }
            else { x -= 2.625 / 2.75; y = k * x * x + 0.984375; }
            (void)b;
            l.dy = -(1 - y);
        }
    } else if (type == "drop-out") {  // rises in from below; as an exit, it drops away
        if (!outgoing) l.dy = 1 - e;
    } else if (type == "slide-through") { // in from the left; as an exit, on out to the right
        if (!outgoing) l.dx = -(1 - e);
    } else if (type == "drift") {     // drifts a little way in as it fades up
        if (!outgoing) {
            l.dx = 0.12 * (1 - e);
            l.scale = 0.96 + 0.04 * e;
            l.opacity = e;
        }
    } else if (type == "paper-fall") { // a sheet of paper falling into place, swaying as it comes
        if (!outgoing) {
            const double left = 1 - e;
            l.dy = -1.1 * left;
            l.dx = 0.12 * std::sin(p * 3.14159265358979 * 2.5) * left;
            l.rotation = 22 * std::sin(p * 3.14159265358979 * 3) * left;
            const double tilt = 0.12 * std::sin(p * 3.14159265358979 * 3) * left;
            l.warp = {tilt, 0, -tilt, 0, 0, 0, 0, 0};
        }
    } else if (type == "paper-pile") { // tossed onto a pile: comes down from above the camera, turned, and lands flat
        if (!outgoing) {
            const double land = p < 0.8 ? e / (0.8 * 0.8 * (3 - 1.6)) : 1.0;
            const double settle = p < 0.8 ? 0 : std::sin((p - 0.8) / 0.2 * 3.14159265358979) * 0.025;
            l.scale = 1.6 - 0.6 * std::min(1.0, land) + settle;
            l.rotation = -18 * (1 - std::min(1.0, land));
            l.opacity = std::min(1.0, p * 4);
        }
    } else if (type == "roll") {      // a scroll unrolling downward from its top edge; as an exit, it rolls back up
        if (!outgoing) {
            l.sy = std::max(0.001, e);
            l.dy = -(1 - e) / 2;
            const double curl = 0.06 * (1 - e) * (e > 0 ? 1 : 0);
            l.warp = {0, 0, 0, 0, -curl, 0, curl, 0};
        }
    } else if (type == "fold") {      // unfolds toward the viewer from a crease along its top; as an exit, folds away
        if (!outgoing) {
            l.sy = std::max(0.001, e);
            l.dy = -(1 - e) / 2;
            const double far = 0.18 * (1 - e);
            l.warp = {far, 0, -far, 0, 0, 0, 0, 0};
            l.opacity = std::min(1.0, 0.3 + e);
        }
    } else if (const int w = wipePattern(type); w > 0) {
        if (!outgoing) {
            l.wipe = w;
            l.wipeAt = p;
        }
    }
    return l;
}

// What the timeline needs to draw one clip's transitions: the one at its start, and how long it keeps
// showing past its end for the next clip's (with that clip's type).
struct ClipTransitions {
    Transition in;
    Transition exit; // its own way out, when no touching next clip has a transition in
    Micros extend = 0;
    std::string outType;
};

// For every clip on a video track that has a transition or gives way to one, by clip id.
inline std::map<std::string, ClipTransitions> clipTransitions(const Project& p)
{
    std::map<std::string, ClipTransitions> out;
    for (const Track& track : p.tracks) {
        if (track.kind != "video") continue;
        for (std::size_t i = 0; i < track.clips.size(); ++i) {
            const Clip& c = track.clips[i];
            const Transition exit = transitionOf(c, "transitionOut");
            const bool replaced = i + 1 < track.clips.size() && track.clips[i + 1].start == c.end() &&
                                  !transitionOf(track.clips[i + 1]).type.empty();
            // With nothing on the other side, a fade through black is a plain fade over its whole length.
            const auto alone = [](Transition x) {
                if (x.type == "fade") x.type = "dissolve";
                return x;
            };
            if (!exit.type.empty() && !replaced) out[c.id].exit = alone(exit);
            const Transition t = transitionOf(c);
            if (t.type.empty()) continue;
            const bool touching = i > 0 && track.clips[i - 1].end() == c.start;
            out[c.id].in = touching ? t : alone(t);
            if (touching) {
                ClipTransitions& before = out[track.clips[i - 1].id];
                before.extend = t.duration;
                before.outType = t.type;
            }
        }
    }
    return out;
}

// How clip [start, start + duration) looks at time t (any one unit), given its transitions; nothing when it
// is not shown then.
inline std::optional<TransitionLook> clipLookAt(std::int64_t start, std::int64_t duration, const std::string& inType,
                                                std::int64_t inDuration, std::int64_t extend, const std::string& outType,
                                                std::int64_t t, const std::string& exitType = {}, std::int64_t exitDuration = 0)
{
    const std::int64_t end = start + duration;
    if (t < start || t >= end + extend) return std::nullopt;
    if (t >= end) return transitionLook(outType, static_cast<double>(t - end) / static_cast<double>(extend), true);
    if (extend == 0 && !exitType.empty() && exitDuration > 0 && t >= end - exitDuration) {
        // Its way in, backwards, and leaving to the left where the way in came from the right.
        TransitionLook l = transitionLook(exitType, static_cast<double>(end - t) / static_cast<double>(exitDuration), false);
        l.dx = -l.dx;
        l.dy = -l.dy;
        return l;
    }
    if (!inType.empty() && inDuration > 0 && t < start + inDuration) {
        return transitionLook(inType, static_cast<double>(t - start) / static_cast<double>(inDuration), false);
    }
    return TransitionLook{};
}

} // namespace canawesome::core
