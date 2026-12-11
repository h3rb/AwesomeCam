// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
#include "canawesome/capture/Desktop.hpp"

#include <catch2/catch_test_macros.hpp>

using namespace canawesome::capture;

namespace {

DisplayInfo display(int index, Rect bounds, double hz = 60, bool active = true)
{
    DisplayInfo d;
    d.index = index;
    d.bounds = bounds;
    d.refreshHz = hz;
    d.active = active;
    return d;
}

bool same(const Rect& a, const Rect& b)
{
    return a.x == b.x && a.y == b.y && a.width == b.width && a.height == b.height;
}

// The main display on the right at the origin, a second one to its left: negative desktop coordinates.
const std::vector<DisplayInfo> kTwo = {display(0, {-1920, 0, 1920, 1080}, 60), display(1, {0, 0, 2560, 1440}, 144)};

} // namespace

TEST_CASE("a region on one display records as that display, cropped")
{
    const auto plan = planDesktopRegion(kTwo, {-1800, 100, 640, 360});
    REQUIRE(plan.singleDisplay == 0);
    CHECK(same(plan.local, {120, 100, 640, 360}));
    CHECK(plan.parts.size() == 1);
    CHECK(plan.refreshHz == 60);
}

TEST_CASE("a region on the main display keeps display coordinates")
{
    const auto plan = planDesktopRegion(kTwo, {200, 300, 800, 600});
    REQUIRE(plan.singleDisplay == 1);
    CHECK(same(plan.local, {200, 300, 800, 600}));
}

TEST_CASE("a region across two displays splits into a part on each")
{
    const auto plan = planDesktopRegion(kTwo, {-400, 200, 1000, 500});
    CHECK(plan.singleDisplay == -1);
    REQUIRE(plan.parts.size() == 2);
    CHECK(same(plan.parts[0].area, {-400, 200, 400, 500}));
    CHECK(same(plan.parts[1].area, {0, 200, 600, 500}));
    CHECK(same(plan.region, {-400, 200, 1000, 500}));
    CHECK(plan.refreshHz == 144); // the faster display sets the pace
}

TEST_CASE("a region larger than any display is clipped to the desktop, gaps included")
{
    // Displays of different heights: the bottom left of this region is on no display and records black.
    const auto plan = planDesktopRegion(kTwo, {-3000, -50, 9000, 2000});
    CHECK(plan.singleDisplay == -1);
    CHECK(same(plan.region, {-1920, 0, 4480, 1440}));
    REQUIRE(plan.parts.size() == 2);
    CHECK(same(plan.parts[0].area, kTwo[0].bounds));
    CHECK(same(plan.parts[1].area, kTwo[1].bounds));
}

TEST_CASE("a whole display picked by a click is that display uncropped")
{
    const auto plan = planDesktopRegion(kTwo, kTwo[1].bounds);
    REQUIRE(plan.singleDisplay == 1);
    CHECK(same(plan.local, {0, 0, 2560, 1440}));
}

TEST_CASE("odd sizes round down to even for the encoder")
{
    const auto plan = planDesktopRegion(kTwo, {-11, 0, 101, 51});
    CHECK(same(plan.region, {-11, 0, 100, 50}));
}

TEST_CASE("inactive displays are left out")
{
    const std::vector<DisplayInfo> displays = {display(0, {-1920, 0, 1920, 1080}, 60, false), display(1, {0, 0, 2560, 1440})};
    const auto across = planDesktopRegion(displays, {-400, 200, 1000, 500});
    // Only the active display is touched, and the region is clipped to it: nothing is recorded off it.
    REQUIRE(across.singleDisplay == 1);
    CHECK(same(across.local, {0, 200, 600, 500}));
    CHECK(planDesktopRegion(displays, {-1800, 100, 640, 360}).empty());
}

TEST_CASE("no displays, no plan")
{
    CHECK(planDesktopRegion({}, {0, 0, 100, 100}).empty());
}
