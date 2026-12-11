// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
// Regions in virtual-desktop pixels: which displays a region touches, and whether one display holds all of it
// (then it records as an ordinary display crop, with no compositing). Header-only and platform-neutral.
#pragma once

#include "canawesome/capture/Capture.hpp"

#include <algorithm>
#include <climits>
#include <vector>

namespace canawesome::capture {

[[nodiscard]] inline Rect intersect(const Rect& a, const Rect& b)
{
    const int x0 = std::max(a.x, b.x), y0 = std::max(a.y, b.y);
    const int x1 = std::min(a.x + a.width, b.x + b.width), y1 = std::min(a.y + a.height, b.y + b.height);
    if (x1 <= x0 || y1 <= y0) return {};
    return {x0, y0, x1 - x0, y1 - y0};
}

struct DesktopPart {
    DisplayInfo display;
    Rect area; // the part of the region on this display, in virtual-desktop pixels
};

struct DesktopPlan {
    Rect region;                    // the request, clipped to the displays' bounding box, even sizes
    std::vector<DesktopPart> parts; // active displays it touches, in listing order
    // One display holds the whole region: record that display cropped to `local` (display pixels).
    int singleDisplay = -1;         // DisplayInfo::index, or -1
    Rect local;
    double refreshHz = 0;           // the fastest display touched: frames arrive at up to this rate
    [[nodiscard]] bool empty() const { return parts.empty(); }
};

// Inactive displays are left out: a part of the region on them records as black.
[[nodiscard]] inline DesktopPlan planDesktopRegion(const std::vector<DisplayInfo>& displays, const Rect& region)
{
    DesktopPlan plan;
    int x0 = INT_MAX, y0 = INT_MAX, x1 = INT_MIN, y1 = INT_MIN;
    for (const auto& d : displays) {
        if (!d.active || d.bounds.empty()) continue;
        x0 = std::min(x0, d.bounds.x);
        y0 = std::min(y0, d.bounds.y);
        x1 = std::max(x1, d.bounds.x + d.bounds.width);
        y1 = std::max(y1, d.bounds.y + d.bounds.height);
    }
    if (x0 >= x1 || y0 >= y1) return plan;
    Rect r = intersect(region, Rect{x0, y0, x1 - x0, y1 - y0});
    r.width &= ~1; // the encoder's 4:2:0 output wants even sizes
    r.height &= ~1;
    if (r.empty()) return plan;
    plan.region = r;
    for (const auto& d : displays) {
        if (!d.active) continue;
        const Rect part = intersect(r, d.bounds);
        if (part.empty()) continue;
        plan.parts.push_back({d, part});
        plan.refreshHz = std::max(plan.refreshHz, d.refreshHz);
    }
    if (plan.parts.size() == 1) {
        const auto& only = plan.parts.front();
        if (only.area.x == r.x && only.area.y == r.y && only.area.width == r.width && only.area.height == r.height) {
            plan.singleDisplay = only.display.index;
            plan.local = {r.x - only.display.bounds.x, r.y - only.display.bounds.y, r.width, r.height};
        }
    }
    return plan;
}

} // namespace canawesome::capture
