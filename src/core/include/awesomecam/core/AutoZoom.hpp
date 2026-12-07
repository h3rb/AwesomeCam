// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "awesomecam/core/Formats.hpp"

#include "awesomecam/core/Zoom.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

namespace awesomecam::core {

// Auto-zoom: zooms placed from the clicks a recording saved next to its video (`<video>.input.jsonl`,
// format awesomecam-input/0: a header with the captured area, then one event per line, `t` in
// microseconds from the start of the recording, `x`, `y` in desktop pixels).

struct Click {
    Micros t = 0;  // in the recording
    double x = 0;  // canvas units (1920 x 1080 over the captured area)
    double y = 0;
};

// The left-button presses of an input log, in canvas units. Throws std::invalid_argument for a file that is
// not an input log.
inline std::vector<Click> parseClicks(const std::string& text)
{
    std::istringstream in(text);
    std::string line;
    if (!std::getline(in, line)) throw std::invalid_argument("empty input log");
    const Json header = Json::parse(line, nullptr, false);
    if (header.is_discarded() || !awesomecam::core::isInputLogFormat(header.value("format", std::string()))) {
        throw std::invalid_argument("not an awesomecam-input/0 log");
    }
    const double ox = header.value("originX", 0.0);
    const double oy = header.value("originY", 0.0);
    const double w = header.value("width", 0.0);
    const double h = header.value("height", 0.0);
    if (w <= 0 || h <= 0) throw std::invalid_argument("the input log has no captured area");
    std::vector<Click> out;
    while (std::getline(in, line)) {
        const Json e = Json::parse(line, nullptr, false);
        if (e.is_discarded() || e.value("e", std::string()) != "down" || e.value("b", 1) != 1) continue;
        Click c;
        c.t = e.value("t", Micros{0});
        c.x = std::clamp((e.value("x", 0.0) - ox) / w * kCanvasWidth, 0.0, kCanvasWidth);
        c.y = std::clamp((e.value("y", 0.0) - oy) / h * kCanvasHeight, 0.0, kCanvasHeight);
        out.push_back(c);
    }
    return out;
}

struct AutoZoomOptions {
    double scale = 2;      // how far in
    Micros lead = 700'000; // zoomed in this long before the first click of a group
    Micros hold = 1'500'000; // and stays this long after its last one
    Micros gap = 2'500'000;  // clicks closer in time than this, and inside one view, share a zoom
    double ease = 0.4;
};

struct PlannedZoom {
    Micros start = 0; // in the recording
    Micros end = 0;
    double x = 0;
    double y = 0;
};

// Groups clicks into zooms: a click joins the group before it when it comes within `gap` and the group's
// clicks would all still fit in one zoomed view; otherwise it starts a new zoom. Each zoom aims at the
// middle of its clicks. Zooms never overlap: a zoom that would start before the last one ends starts
// when it ends, and one left shorter than its two eases is dropped.
inline std::vector<PlannedZoom> planZooms(const std::vector<Click>& clicks, const AutoZoomOptions& o = {})
{
    std::vector<PlannedZoom> out;
    const double viewW = kCanvasWidth / o.scale * 0.8; // a margin, so clicks are not on the very edge
    const double viewH = kCanvasHeight / o.scale * 0.8;
    std::size_t i = 0;
    while (i < clicks.size()) {
        double minX = clicks[i].x, maxX = clicks[i].x, minY = clicks[i].y, maxY = clicks[i].y;
        std::size_t j = i + 1;
        while (j < clicks.size() && clicks[j].t - clicks[j - 1].t <= o.gap) {
            const double nx0 = std::min(minX, clicks[j].x), nx1 = std::max(maxX, clicks[j].x);
            const double ny0 = std::min(minY, clicks[j].y), ny1 = std::max(maxY, clicks[j].y);
            if (nx1 - nx0 > viewW || ny1 - ny0 > viewH) break;
            minX = nx0, maxX = nx1, minY = ny0, maxY = ny1;
            ++j;
        }
        PlannedZoom z;
        z.start = std::max<Micros>(0, clicks[i].t - o.lead);
        z.end = clicks[j - 1].t + o.hold;
        z.x = (minX + maxX) / 2;
        z.y = (minY + maxY) / 2;
        if (!out.empty() && z.start < out.back().end) z.start = out.back().end;
        if (z.end - z.start >= static_cast<Micros>(2 * o.ease * 1e6) + 100'000) out.push_back(z);
        i = j;
    }
    return out;
}

} // namespace awesomecam::core
