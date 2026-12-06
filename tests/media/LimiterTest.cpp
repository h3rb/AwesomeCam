// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
#include "camawesome/media/Limiter.hpp"
#include "camawesome/media/VoiceClarity.hpp"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <numbers>
#include <vector>

using camawesome::media::Limiter;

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

TEST_CASE("voice clarity takes out rumble and lifts the presence range", "[media][clarity]")
{
    const auto gainAt = [](double hz, double amount) {
        constexpr int rate = 48000;
        std::vector<float> s(static_cast<std::size_t>(rate) * 2); // 1 s, stereo
        for (std::size_t i = 0; i < s.size() / 2; ++i) {
            const auto v = static_cast<float>(0.25 * std::sin(2 * 3.14159265358979 * hz * static_cast<double>(i) / rate));
            s[2 * i] = s[2 * i + 1] = v;
        }
        camawesome::media::VoiceClarity eq(rate, 2, amount);
        eq.process(s.data(), s.size() / 2);
        return peak(s, s.size() / 2) / 0.25f; // the second half, once the filters settle
    };
    CHECK(gainAt(40, 1) < 0.25f);                                // rumble: down more than 12 dB
    CHECK(gainAt(3000, 1) == Catch::Approx(1.778).margin(0.03)); // presence: +5 dB
    CHECK(gainAt(250, 1) == Catch::Approx(0.75).margin(0.05));   // mud: about -3 dB (the high-pass adds a little)
    CHECK(gainAt(1000, 0) == Catch::Approx(1.0).margin(0.01));   // amount 0: only the rumble filter
    CHECK(gainAt(3000, 0) == Catch::Approx(1.0).margin(0.01));
}
