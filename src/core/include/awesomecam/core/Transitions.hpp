// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "awesomecam/core/Timeline.hpp"

#include <algorithm>
#include <cstdint>
#include <map>
#include <optional>
#include <string>
#include <vector>

namespace awesomecam::core {

// Transitions (decision 0027). A video clip can have one at its start: it plays over the clip's first
// `duration`. When the clip touches the one before it on the same track, that clip keeps playing past its
// end for as long (further into its file, or held on its last frame) and the two blend; otherwise the clip
// comes in over whatever is below it. Kept in the clip's params as "transition": {type, duration (s)}.
// A clip can also go out over its last `duration` ("transitionOut"): it leaves the way it would come in,
// played backwards (and leftwards), to what is below it. That is how the last clip fades to black. A touching
// next clip's transition in takes the place of this one.

inline const std::vector<std::string>& transitionTypes()
{
    static const std::vector<std::string> types = {"dissolve", "fade", "slide", "push", "zoom"};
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

} // namespace awesomecam::core
