// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
#include "awesomecam/core/Zoom.hpp"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <vector>

using namespace awesomecam::core;
using Catch::Approx;

TEST_CASE("a zoom eases in, holds and eases out, and never shows past the canvas edge", "[core][zoom]")
{
    const std::vector<ZoomRegion> zooms = {{1'000'000'000, 4'000'000'000, 2.0, 600, 400, 0.5}};

    const ZoomView before = zoomViewAt(zooms, 500'000'000);
    CHECK(before.whole());

    // Halfway through the ease in: smoothstep(0.5) = 0.5, so scale 1.5 and the centre halfway there.
    const ZoomView easing = zoomViewAt(zooms, 1'250'000'000);
    CHECK(easing.w == Approx(1920 / 1.5));
    CHECK(easing.x + easing.w / 2 == Approx((960 + 600) / 2.0));

    const ZoomView held = zoomViewAt(zooms, 2'000'000'000);
    CHECK(held.w == Approx(960));
    CHECK(held.h == Approx(540));
    CHECK(held.x == Approx(600 - 480));
    CHECK(held.y == Approx(400 - 270));

    CHECK(zoomViewAt(zooms, 3'999'999'999).w > 1919);
    CHECK(zoomViewAt(zooms, 4'000'000'000).whole());

    // Zooming on a corner keeps the view inside the canvas.
    const std::vector<ZoomRegion> corner = {{0, 1'000'000'000, 4.0, 0, 1080, 0}};
    const ZoomView c = zoomViewAt(corner, 500'000'000);
    CHECK(c.x == 0);
    CHECK(c.y == Approx(1080 - 270));
}

TEST_CASE("the zoom map makes the view fill the canvas", "[core][zoom]")
{
    ZoomMap m;
    m.left = 100;
    m.top = 50;
    m.unit = 0.5; // a 960x540 canvas at (100, 50)
    m.view = {480, 270, 960, 540};
    CHECK(m.mapX(100 + 480 * 0.5) == Approx(100));
    CHECK(m.mapY(50 + 270 * 0.5) == Approx(50));
    CHECK(m.mapX(100 + 1440 * 0.5) == Approx(100 + 960));
}

TEST_CASE("touching zooms pan from one to the next without zooming out", "[core][zoom]")
{
    const std::vector<ZoomRegion> zooms = {{0, 2'000'000'000, 2.0, 600, 400, 0.5}, {2'000'000'000, 4'000'000'000, 2.0, 1300, 700, 0.5}};
    // The end of the first: still fully in, on its point.
    const ZoomView end1 = zoomViewAt(zooms, 1'999'000'000);
    CHECK(end1.w == Approx(960));
    CHECK(end1.x + end1.w / 2 == Approx(600));
    // Halfway through the second's ease in: still at 2x, halfway across.
    const ZoomView mid = zoomViewAt(zooms, 2'250'000'000);
    CHECK(mid.w == Approx(960));
    CHECK(mid.x + mid.w / 2 == Approx(950));
    CHECK(mid.y + mid.h / 2 == Approx(550));
    // The second still eases out at its own end.
    CHECK(zoomViewAt(zooms, 3'999'999'999).w > 1919);
}
