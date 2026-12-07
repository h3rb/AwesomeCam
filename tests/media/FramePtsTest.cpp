// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
#include "awesomecam/media/VideoEncoder.hpp"

#include <catch2/catch_test_macros.hpp>

#include <cstdint>
#include <set>
#include <vector>

using awesomecam::media::framePts;

namespace {

// Feeds arrival times (ns since the start) through framePts like an encoder does; returns the kept pts.
std::vector<std::int64_t> keep(const std::vector<std::int64_t>& arrivalsNs)
{
    std::vector<std::int64_t> kept;
    std::int64_t last = -1;
    for (const auto t : arrivalsNs) {
        const auto pts = framePts(t, last);
        if (pts >= 0) kept.push_back(last = pts);
    }
    return kept;
}

} // namespace

TEST_CASE("frames less than a millisecond apart are skipped so no two share a container timestamp", "[media][encoder]")
{
    // A cursor burst: three frames within 0.6 ms, then a normal 60 Hz frame.
    CHECK(keep({0, 16'666'667, 16'900'000, 17'100'000, 17'266'667, 33'333'333}) ==
          std::vector<std::int64_t>{0, 16'666, 33'333});
    // Times that round to the same millisecond count as one, even when they are almost 1 ms apart.
    CHECK(keep({1'501'000, 2'499'000, 2'501'000}) == std::vector<std::int64_t>{1'501, 2'501});
    // A clock that steps back is skipped rather than written out of order.
    CHECK(keep({10'000'000, 9'000'000, 11'000'000}) == std::vector<std::int64_t>{10'000, 11'000});
}

TEST_CASE("frames at 120 fps and above keep every frame", "[media][encoder]")
{
    for (const int fps : {60, 120, 144, 240, 500}) {
        std::vector<std::int64_t> arrivals;
        for (int i = 0; i < 1000; ++i) arrivals.push_back(static_cast<std::int64_t>(i) * 1'000'000'000 / fps);
        const auto kept = keep(arrivals);
        CHECK(kept.size() == arrivals.size());
        std::set<std::int64_t> ms;
        for (const auto us : kept) ms.insert((us + 500) / 1000);
        CHECK(ms.size() == kept.size());
    }
}
