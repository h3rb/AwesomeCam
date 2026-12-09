// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <vector>

namespace canawesome::media {

// Makes a voice easier to follow: rumble under 90 Hz taken out, the boomy "mud" around 250 Hz turned down
// and the presence around 3 kHz (where consonants are) brought up. `amount` 0 leaves the sound alone; 1 is
// a -3 dB cut and a +5 dB lift. Three biquad filters (the Audio EQ Cookbook's) per channel.
class VoiceClarity {
public:
    VoiceClarity(int sampleRate, int channels, double amount)
        : channels_(static_cast<std::size_t>(std::max(1, channels)))
    {
        const double a = std::clamp(amount, 0.0, 1.0);
        const double rate = std::max(1, sampleRate);
        stages_[0] = highPass(rate, 90.0, 0.707);
        stages_[1] = peak(rate, 250.0, 1.0, -3.0 * a);
        stages_[2] = peak(rate, 3000.0, 0.9, 5.0 * a);
        reset();
    }

    // Filters `frames` interleaved frames in place.
    void process(float* samples, std::size_t frames)
    {
        for (std::size_t f = 0; f < frames; ++f) {
            for (std::size_t c = 0; c < channels_; ++c) {
                double x = samples[f * channels_ + c];
                for (std::size_t s = 0; s < stages_.size(); ++s) {
                    const Coeffs& k = stages_[s];
                    State& z = state_[s * channels_ + c];
                    const double y = k.b0 * x + z.z1;
                    z.z1 = k.b1 * x - k.a1 * y + z.z2;
                    z.z2 = k.b2 * x - k.a2 * y;
                    x = y;
                }
                samples[f * channels_ + c] = static_cast<float>(x);
            }
        }
    }

    // Forgets the sound so far: call on a jump, so the old sound does not ring into the new.
    void reset() { state_.assign(stages_.size() * channels_, State{}); }

private:
    struct Coeffs {
        double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
    };
    struct State {
        double z1 = 0, z2 = 0;
    };

    static Coeffs normalised(double b0, double b1, double b2, double a0, double a1, double a2)
    {
        return {b0 / a0, b1 / a0, b2 / a0, a1 / a0, a2 / a0};
    }
    static Coeffs highPass(double rate, double hz, double q)
    {
        const double w = 2 * kPi * hz / rate;
        const double alpha = std::sin(w) / (2 * q);
        const double cw = std::cos(w);
        return normalised((1 + cw) / 2, -(1 + cw), (1 + cw) / 2, 1 + alpha, -2 * cw, 1 - alpha);
    }
    static Coeffs peak(double rate, double hz, double q, double db)
    {
        const double A = std::pow(10.0, db / 40);
        const double w = 2 * kPi * hz / rate;
        const double alpha = std::sin(w) / (2 * q);
        const double cw = std::cos(w);
        return normalised(1 + alpha * A, -2 * cw, 1 - alpha * A, 1 + alpha / A, -2 * cw, 1 - alpha / A);
    }

    static constexpr double kPi = 3.14159265358979323846;
    std::size_t channels_;
    std::array<Coeffs, 3> stages_{};
    std::vector<State> state_;
};

} // namespace canawesome::media
