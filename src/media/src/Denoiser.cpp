// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
#include "awesomecam/media/Denoiser.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>
#include <numeric>
#include <utility>

namespace awesomecam::media {

namespace {

std::vector<float> hann()
{
    std::vector<float> w(Denoiser::kSize);
    for (std::size_t i = 0; i < w.size(); ++i) {
        w[i] = static_cast<float>(0.5 - 0.5 * std::cos(2.0 * std::numbers::pi * static_cast<double>(i) / Denoiser::kSize));
    }
    return w;
}

// Hann analysis and synthesis at 75% overlap add up to 1.5 everywhere.
constexpr float kOverlapGain = 1.5f;

} // namespace

void fft(std::vector<std::complex<float>>& a, bool inverse)
{
    const std::size_t n = a.size();
    for (std::size_t i = 1, j = 0; i < n; ++i) {
        std::size_t bit = n >> 1;
        for (; (j & bit) != 0; bit >>= 1) j ^= bit;
        j ^= bit;
        if (i < j) std::swap(a[i], a[j]);
    }
    for (std::size_t len = 2; len <= n; len <<= 1) {
        const double angle = 2.0 * std::numbers::pi / static_cast<double>(len) * (inverse ? 1.0 : -1.0);
        const std::complex<float> step(static_cast<float>(std::cos(angle)), static_cast<float>(std::sin(angle)));
        for (std::size_t i = 0; i < n; i += len) {
            std::complex<float> w(1.0f, 0.0f);
            for (std::size_t k = 0; k < len / 2; ++k) {
                const std::complex<float> u = a[i + k];
                const std::complex<float> v = a[i + k + len / 2] * w;
                a[i + k] = u + v;
                a[i + k + len / 2] = u - v;
                w *= step;
            }
        }
    }
}

std::vector<float> Denoiser::profile(const float* samples, std::size_t frames, int channels)
{
    const auto ch = static_cast<std::size_t>(std::max(1, channels));
    if (frames < static_cast<std::size_t>(kSize)) return {};
    const std::vector<float> w = hann();
    std::vector<std::complex<float>> x(kSize);
    std::vector<std::vector<float>> spectra;
    std::vector<std::pair<float, std::size_t>> energy;
    for (std::size_t start = 0; start + kSize <= frames; start += kSize / 2) {
        std::vector<float> power(kBins, 0.0f);
        for (std::size_t c = 0; c < ch; ++c) {
            for (std::size_t i = 0; i < static_cast<std::size_t>(kSize); ++i) x[i] = {samples[(start + i) * ch + c] * w[i], 0.0f};
            fft(x, false);
            for (std::size_t k = 0; k < static_cast<std::size_t>(kBins); ++k) power[k] += std::norm(x[k]) / static_cast<float>(ch);
        }
        energy.emplace_back(std::accumulate(power.begin(), power.end(), 0.0f), spectra.size());
        spectra.push_back(std::move(power));
    }
    std::sort(energy.begin(), energy.end());
    const std::size_t quiet = std::max<std::size_t>(1, energy.size() / 10);
    std::vector<float> noise(kBins, 0.0f);
    for (std::size_t q = 0; q < quiet; ++q) {
        const std::vector<float>& s = spectra[energy[q].second];
        for (std::size_t k = 0; k < static_cast<std::size_t>(kBins); ++k) noise[k] += s[k] / static_cast<float>(quiet);
    }
    return noise;
}

Denoiser::Denoiser(int channels, std::vector<float> noise, double strength)
    : channels_(static_cast<std::size_t>(std::max(1, channels)))
    , noise_(std::move(noise))
    , window_(hann())
    , spectrum_(kSize)
    , rawGain_(kBins)
{
    const double s = std::clamp(strength, 0.0, 1.0);
    overSubtract_ = static_cast<float>(1.0 + 1.5 * s);
    floor_ = static_cast<float>(std::pow(10.0, -(6.0 + 18.0 * s) / 20.0));
    if (noise_.size() != static_cast<std::size_t>(kBins)) noise_.assign(kBins, 0.0f);
    reset();
}

void Denoiser::reset()
{
    input_.assign(channels_, std::vector<float>(kSize, 0.0f));
    output_.assign(channels_, std::vector<float>(kSize, 0.0f));
    ready_.assign(channels_, std::vector<float>(kHop, 0.0f));
    gain_.assign(channels_, std::vector<float>(kBins, 1.0f));
    fill_ = 0;
}

void Denoiser::prime(const float* samples, std::size_t frames)
{
    std::vector<float> scratch(frames * channels_);
    process(samples, scratch.data(), frames);
}

void Denoiser::process(const float* in, float* out, std::size_t frames)
{
    for (std::size_t f = 0; f < frames; ++f) {
        for (std::size_t c = 0; c < channels_; ++c) {
            const float x = in[f * channels_ + c];
            out[f * channels_ + c] = ready_[c][fill_];
            input_[c][kSize - kHop + fill_] = x;
        }
        if (++fill_ == static_cast<std::size_t>(kHop)) {
            runFrame();
            fill_ = 0;
        }
    }
}

void Denoiser::runFrame()
{
    constexpr auto n = static_cast<std::size_t>(kSize);
    constexpr auto hop = static_cast<std::size_t>(kHop);
    constexpr auto bins = static_cast<std::size_t>(kBins);
    for (std::size_t c = 0; c < channels_; ++c) {
        std::vector<float>& in = input_[c];
        for (std::size_t i = 0; i < n; ++i) spectrum_[i] = {in[i] * window_[i], 0.0f};
        fft(spectrum_, false);
        // Turn each band down by how much of it is noise; never below the floor.
        for (std::size_t k = 0; k < bins; ++k) {
            const float power = std::norm(spectrum_[k]);
            const float g = power > 0 ? 1.0f - overSubtract_ * noise_[k] / power : 0.0f;
            rawGain_[k] = std::max(g, floor_);
        }
        // Smooth across neighbouring bands, then follow quickly up and slowly down over time, so isolated
        // bands do not flicker on and off ("musical noise").
        std::vector<float>& gain = gain_[c];
        for (std::size_t k = 0; k < bins; ++k) {
            const float a = rawGain_[k > 0 ? k - 1 : k];
            const float b = rawGain_[k];
            const float d = rawGain_[k + 1 < bins ? k + 1 : k];
            const float smooth = 0.25f * a + 0.5f * b + 0.25f * d;
            gain[k] = smooth > gain[k] ? smooth : 0.6f * gain[k] + 0.4f * smooth;
        }
        for (std::size_t k = 0; k < bins; ++k) {
            spectrum_[k] *= gain[k];
            if (k > 0 && k < n / 2) spectrum_[n - k] = std::conj(spectrum_[k]);
        }
        fft(spectrum_, true);
        std::vector<float>& acc = output_[c];
        for (std::size_t i = 0; i < n; ++i) acc[i] += spectrum_[i].real() / static_cast<float>(n) * window_[i] / kOverlapGain;
        std::copy(acc.begin(), acc.begin() + static_cast<std::ptrdiff_t>(hop), ready_[c].begin());
        std::move(acc.begin() + static_cast<std::ptrdiff_t>(hop), acc.end(), acc.begin());
        std::fill(acc.end() - static_cast<std::ptrdiff_t>(hop), acc.end(), 0.0f);
        std::move(in.begin() + static_cast<std::ptrdiff_t>(hop), in.end(), in.begin());
    }
}

} // namespace awesomecam::media
