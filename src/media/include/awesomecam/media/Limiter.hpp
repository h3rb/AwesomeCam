// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <algorithm>
#include <cmath>
#include <cstddef>

namespace awesomecam::media {

// Keeps a mix of several clips under a ceiling instead of clipping it. A peak over the ceiling lowers the
// gain at once (all channels together, so the stereo image stays put); the gain then comes back up
// smoothly over the release time. Sound under the ceiling passes untouched once the gain is back at 1.
class Limiter {
public:
    explicit Limiter(int sampleRate, int channels, float ceiling = 0.977f /* -0.2 dBFS */, double releaseS = 0.08)
        : channels_(static_cast<std::size_t>(std::max(1, channels)))
        , ceiling_(ceiling)
        , release_(std::exp(-1.0 / (releaseS * static_cast<double>(sampleRate))))
    {
    }

    // Limits `frames` interleaved frames in place.
    void process(float* samples, std::size_t frames)
    {
        for (std::size_t f = 0; f < frames; ++f) {
            float* frame = samples + f * channels_;
            float peak = 0;
            for (std::size_t c = 0; c < channels_; ++c) peak = (std::max)(peak, std::fabs(frame[c]));
            const double needed = peak > ceiling_ ? static_cast<double>(ceiling_) / static_cast<double>(peak) : 1.0;
            // Release toward 1, but never above what this frame needs.
            gain_ = (std::min)(needed, 1.0 - (1.0 - gain_) * release_);
            if (needed >= 1.0 && gain_ >= 1.0 - 1e-3) { // back within 0.01 dB: done
                gain_ = 1.0;
                continue;
            }
            for (std::size_t c = 0; c < channels_; ++c) frame[c] = static_cast<float>(frame[c] * gain_);
        }
    }

    [[nodiscard]] double gain() const { return gain_; }

private:
    std::size_t channels_;
    float ceiling_;
    double release_;
    double gain_ = 1.0;
};

} // namespace awesomecam::media
