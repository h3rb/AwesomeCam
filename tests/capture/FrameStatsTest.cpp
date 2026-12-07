// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
#include "awesomecam/capture/FrameStats.hpp"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

using awesomecam::capture::FrameStats;

namespace {
constexpr std::int64_t kPeriod120 = 8'333'333; // ns
}

TEST_CASE("steady 120 fps has no misses")
{
    FrameStats s(120.0, 120.0);
    for (int i = 0; i < 1200; ++i) {
        REQUIRE(s.accept(i * kPeriod120));
    }
    const auto r = s.summary();
    CHECK(r.kept == 1200);
    CHECK(r.missed == 0);
    CHECK(r.averageFps == Catch::Approx(120.0).epsilon(0.001));
    CHECK(r.intervalP50Ms == Catch::Approx(8.333).epsilon(0.01));
}

TEST_CASE("a double-length gap counts one missed frame")
{
    FrameStats s(120.0, 120.0);
    s.accept(0);
    s.accept(kPeriod120);
    s.accept(3 * kPeriod120); // frame 2 never arrived
    const auto r = s.summary();
    CHECK(r.missed == 1);
    CHECK(r.missedPercent == Catch::Approx(25.0));
}

TEST_CASE("frames faster than the target are skipped, not missed")
{
    FrameStats s(240.0, 60.0);
    const std::int64_t period240 = 4'166'667;
    for (int i = 0; i < 240; ++i) {
        s.accept(i * period240);
    }
    const auto r = s.summary();
    CHECK(r.missed == 0);
    CHECK(r.kept == 60);
    CHECK(r.skipped == 180);
}

TEST_CASE("vsync jitter is not a miss")
{
    FrameStats s(120.0, 120.0);
    std::int64_t t = 0;
    for (int i = 0; i < 100; ++i) {
        s.accept(t);
        t += (i % 2 == 0) ? kPeriod120 + 1'500'000 : kPeriod120 - 1'500'000;
    }
    CHECK(s.summary().missed == 0);
    CHECK(s.summary().skipped == 0);
}

TEST_CASE("144 Hz display recorded at 120 fps keeps about 120 and misses nothing")
{
    FrameStats s(144.0, 120.0);
    const std::int64_t period144 = 6'944'444;
    for (int i = 0; i < 1440; ++i) {
        s.accept(i * period144);
    }
    const auto r = s.summary();
    CHECK(r.missed == 0);
    CHECK(r.averageFps == Catch::Approx(120.0).epsilon(0.05));
}

TEST_CASE("a missed vsync at half rate loses nothing; at full rate it loses a frame")
{
    const std::int64_t p60 = 16'666'667;
    FrameStats half(60.0, 30.0);
    FrameStats full(60.0, 60.0);
    for (int i = 0; i < 600; ++i) {
        if (i == 301) continue; // one vsync with no frame
        half.accept(i * p60);
        full.accept(i * p60);
    }
    CHECK(half.summary().missed == 1);
    CHECK(half.summary().lost == 0);
    CHECK(full.summary().lost == 1);
}
