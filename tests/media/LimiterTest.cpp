// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
#include "canawesome/media/Limiter.hpp"
#include "canawesome/media/Loudness.hpp"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <numbers>
#include <vector>

using canawesome::media::Limiter;

namespace {

std::vector<float> tone(double amplitude, double seconds, int rate = 48000)
{
    const auto frames = static_cast<std::size_t>(seconds * rate);
    std::vector<float> out(frames * 2);
    for (std::size_t i = 0; i < frames; ++i) {
        const auto v = static_cast<float>(amplitude * std::sin(2 * std::numbers::pi * 440.0 * static_cast<double>(i) / rate));
        out[i * 2] = v;
        out[i * 2 + 1] = v;
    }
    return out;
}

float peak(const std::vector<float>& s, std::size_t from = 0, std::size_t to = static_cast<std::size_t>(-1))
{
    float p = 0;
    for (std::size_t i = from; i < std::min(to, s.size()); ++i) p = std::max(p, std::fabs(s[i]));
    return p;
}

} // namespace

TEST_CASE("the limiter leaves quiet sound alone and keeps loud sound under the ceiling", "[media][limiter]")
{
    Limiter limiter(48000, 2);
    std::vector<float> quiet = tone(0.5, 0.1);
    const std::vector<float> original = quiet;
    limiter.process(quiet.data(), quiet.size() / 2);
    CHECK(quiet == original);

    // Two clips summed to 1.6: limited, never over the ceiling.
    std::vector<float> loud = tone(1.6, 0.5);
    limiter.process(loud.data(), loud.size() / 2);
    CHECK(peak(loud) <= 0.977f + 1e-6f);
    CHECK(peak(loud, loud.size() / 2) > 0.95f); // and still loud, not ducked far under the ceiling

    // Quiet again: the gain comes back to 1 within a few release times.
    std::vector<float> after = tone(0.5, 1.0);
    limiter.process(after.data(), after.size() / 2);
    CHECK(limiter.gain() == 1.0);
    CHECK(peak(after, after.size() / 2) > 0.499f);
}

TEST_CASE("loudness is measured as BS.1770 says, with its gates", "[media][loudness]")
{
    using canawesome::media::LoudnessMeter;
    constexpr int kR = 48000;
    const auto tone = [](double amplitude, int seconds) {
        std::vector<float> out(static_cast<std::size_t>(kR) * static_cast<std::size_t>(seconds) * 2);
        for (std::size_t i = 0; i < out.size() / 2; ++i) {
            const auto v = static_cast<float>(amplitude * std::sin(2 * 3.14159265358979 * 1000.0 * static_cast<double>(i) / kR));
            out[2 * i] = v;
            out[2 * i + 1] = v;
        }
        return out;
    };
    // A 1 kHz tone at -20 dBFS in both channels measures -20 LUFS; twice as loud, 6 LU more.
    LoudnessMeter a(kR, 2);
    const auto quiet = tone(0.1, 3);
    a.add(quiet.data(), quiet.size() / 2);
    CHECK(a.integrated() == Catch::Approx(-20.0).margin(0.1));
    LoudnessMeter b(kR, 2);
    const auto loud = tone(0.2, 3);
    b.add(loud.data(), loud.size() / 2);
    CHECK(b.integrated() == Catch::Approx(-20.0 + 20 * std::log10(2.0)).margin(0.1));
    // Silence around it is gated out; the blocks part in the tone and part in the silence count, as the
    // standard has it (6 of 33 blocks at 3/4, 1/2 and 1/4 of the power: 0.41 LU less).
    LoudnessMeter c(kR, 2);
    const std::vector<float> silence(static_cast<std::size_t>(kR) * 4, 0.0f);
    c.add(silence.data(), silence.size() / 2);
    c.add(quiet.data(), quiet.size() / 2);
    c.add(silence.data(), silence.size() / 2);
    CHECK(c.integrated() == Catch::Approx(-20.0 + 10 * std::log10(30.0 / 33.0)).margin(0.05));
    LoudnessMeter d(kR, 2);
    d.add(silence.data(), silence.size() / 2);
    CHECK(std::isinf(d.integrated()));
}
