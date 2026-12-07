// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
// The markers as chapters of an exported file: what players show in their chapter list. Qt-free.
#pragma once

#include "awesomecam/core/Timeline.hpp"

#include <string>
#include <vector>

namespace awesomecam::core {

// A chapter of the exported part, in time from its start.
struct Chapter {
    Micros start = 0;
    Micros end = 0;
    std::string title;
};

// The markers from `from` up to `to` (timeline time) as chapters of a file holding just that part: each from
// its marker to the next, the last to the end. When the first comes a second or more in, an "Intro" chapter
// covers the start (as the YouTube chapters text does). A marker without a label is "Chapter N", N its place
// among all the project's markers. No markers in the part: no chapters.
inline std::vector<Chapter> chaptersFor(const std::vector<Marker>& markers, Micros from, Micros to)
{
    std::vector<Chapter> out;
    if (to <= from) return out;
    int n = 0;
    for (const Marker& m : markers) {
        ++n;
        if (m.at < from || m.at >= to) continue;
        const Micros at = m.at - from;
        if (out.empty() && at >= 1'000'000) out.push_back({0, at, "Intro"});
        if (!out.empty()) out.back().end = at;
        // Two markers at one moment: the later one names it.
        if (!out.empty() && out.back().start == at) out.pop_back();
        out.push_back({out.empty() ? 0 : at, to - from, m.label.empty() ? "Chapter " + std::to_string(n) : m.label});
    }
    return out;
}

} // namespace awesomecam::core
