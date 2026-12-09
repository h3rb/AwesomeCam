// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
// Integrated loudness (ITU-R BS.1770-4, EBU R128) of interleaved float sound, in LUFS. Qt-free.
#pragma once

#include <array>
#include <cmath>
#include <cstddef>
#include <limits>
#include <vector>

namespace canawesome::media {

class LoudnessMeter {
public:
    LoudnessMeter(int sampleRate, int channels) : rate_(sampleRate), channels_(channels < 1 ? 1 : channels)
    {
        // The K-weighting: a high shelf (the head) then a high-pass (RLB), as BS.1770 gives them, for any rate.
        constexpr double kPi = 3.14159265358979323846;
        double f0 = 1681.974450955533, q = 0.7071752369554196;
        const double g = 3.999843853973347;
        double k = std::tan(kPi * f0 / rate_);
        const double vh = std::pow(10.0, g / 20), vb = std::pow(vh, 0.4996667741545416);
        double a0 = 1 + k / q + k * k;
        shelf_ = {(vh + vb * k / q + k * k) / a0, 2 * (k * k - vh) / a0, (vh - vb * k / q + k * k) / a0, 2 * (k * k - 1) / a0,
                  (1 - k / q + k * k) / a0};
        f0 = 38.13547087602444;
        q = 0.5003270373238773;
        k = std::tan(kPi * f0 / rate_);
        a0 = 1 + k / q + k * k;
        highPass_ = {1, -2, 1, 2 * (k * k - 1) / a0, (1 - k / q + k * k) / a0};
        state_.assign(static_cast<std::size_t>(channels_), {});
        step_ = rate_ / 10; // 100 ms
    }

    // Adds `frames` frames (interleaved).
    void add(const float* samples, std::size_t frames)
    {
        const auto ch = static_cast<std::size_t>(channels_);
        for (std::size_t f = 0; f < frames; ++f) {
            for (std::size_t c = 0; c < ch; ++c) {
                const double y = filter(highPass_, state_[c].hp, filter(shelf_, state_[c].shelf, samples[f * ch + c]));
                sum_ += y * y; // every channel weighs 1 (no surround channels here)
            }
            if (++count_ == step_) {
                steps_.push_back(sum_ / step_);
                sum_ = 0;
                count_ = 0;
            }
        }
    }

    // The integrated loudness of everything added: 400 ms blocks every 100 ms, gated at -70 LUFS and then
    // at 10 LU under the loudness of the blocks left. -infinity for silence (or under 400 ms).
    [[nodiscard]] double integrated() const
    {
        std::vector<double> blocks;
        for (std::size_t i = 3; i < steps_.size(); ++i) blocks.push_back((steps_[i - 3] + steps_[i - 2] + steps_[i - 1] + steps_[i]) / 4);
        const auto lufs = [](double power) { return -0.691 + 10 * std::log10(power); };
        const auto mean = [&](double gate) {
            double sum = 0;
            std::size_t n = 0;
            for (const double b : blocks) {
                if (b > 0 && lufs(b) > gate) {
                    sum += b;
                    ++n;
                }
            }
            return n > 0 ? sum / static_cast<double>(n) : 0.0;
        };
        const double absolute = mean(-70);
        if (absolute <= 0) return -std::numeric_limits<double>::infinity();
        const double relative = mean(lufs(absolute) - 10);
        return relative > 0 ? lufs(relative) : -std::numeric_limits<double>::infinity();
    }

private:
    using Biquad = std::array<double, 5>; // b0, b1, b2, a1, a2
    struct History {
        std::array<double, 4> shelf{}; // x1, x2, y1, y2
        std::array<double, 4> hp{};
    };
    static double filter(const Biquad& q, std::array<double, 4>& h, double x)
    {
        const double y = q[0] * x + q[1] * h[0] + q[2] * h[1] - q[3] * h[2] - q[4] * h[3];
        h = {x, h[0], y, h[2]};
        return y;
    }

    int rate_;
    int channels_;
    Biquad shelf_{};
    Biquad highPass_{};
    std::vector<History> state_;
    int step_ = 4800;
    int count_ = 0;
    double sum_ = 0;
    std::vector<double> steps_; // mean square power of each 100 ms, summed over channels
};

} // namespace canawesome::media
