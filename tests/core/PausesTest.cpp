// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
#include "awesomecam/core/Pauses.hpp"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cmath>

using namespace awesomecam::core;

namespace {

// A loudness outline at 100 peaks a second: speech (0.3) with hiss (0.003) in the pauses given, in seconds.
std::vector<float> outline(double seconds, std::vector<std::pair<double, double>> pauses)
{
    std::vector<float> p(static_cast<std::size_t>(seconds * 100), 0.3f);
    for (const auto& [a, b] : pauses)
        for (auto i = static_cast<std::size_t>(a * 100); i < static_cast<std::size_t>(b * 100); ++i) p[i] = 0.003f;
    return p;
}

} // namespace

TEST_CASE("pauses are the quiet stretches long enough, less a margin each side", "[core][pauses]")
{
    const auto p = outline(20, {{3, 5}, {8, 8.4}, {12, 15}});
    const auto pauses = findPauses(p, 100, 0, 20'000'000);
    REQUIRE(pauses.size() == 2); // 0.4 s is too short to count
    CHECK(pauses[0].from == 3'150'000);
    CHECK(pauses[0].to == 4'850'000);
    CHECK(pauses[1].from == 12'150'000);
    CHECK(pauses[1].to == 14'850'000);

    // Only within the part asked for, cut at its edges.
    const auto part = findPauses(p, 100, 4'000'000, 13'500'000);
    REQUIRE(part.size() == 2);
    CHECK(part[0].from == 4'150'000);
    CHECK(part[1].to == 13'350'000);

    // A longer minimum, and a fixed threshold that finds nothing.
    PauseOptions longer;
    longer.minPause = 2.5;
    CHECK(findPauses(p, 100, 0, 20'000'000, longer).size() == 1);
    PauseOptions strict;
    strict.thresholdDb = -60;
    CHECK(findPauses(p, 100, 0, 20'000'000, strict).empty());
}

TEST_CASE("steady sound has no pauses to find", "[core][pauses]")
{
    const std::vector<float> flat(1000, 0.2f);
    CHECK(findPauses(flat, 100, 0, 10'000'000).empty());
    CHECK(pauseThreshold({}) == 0);
}

TEST_CASE("normalizing finds the loudest peak of a clip's part and the gain that brings it to the target", "[core][pauses]")
{
    std::vector<float> peaks(1000, 0.1f);
    peaks[250] = 0.5f; // at 2.5 s
    CHECK(loudestPeak(peaks, 100, 0, 10'000'000) == 0.5f);
    CHECK(loudestPeak(peaks, 100, 3'000'000, 10'000'000) == 0.1f); // the part after it
    CHECK(normalizeGain(0.5f) == Catch::Approx(std::pow(10.0, -1.0 / 20) / 0.5));
    CHECK(normalizeGain(0.5f, 0.0) == Catch::Approx(2.0));
    CHECK(normalizeGain(0.01f) == Catch::Approx(4.0)); // capped at the loudest volume a clip takes
    CHECK(normalizeGain(0.0f) == 0);
    CHECK(loudestPeak(peaks, 100, 5'000'000, 5'000'000) == 0);
}
