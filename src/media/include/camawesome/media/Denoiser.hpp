// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <complex>
#include <cstddef>
#include <vector>

namespace camawesome::media {

// Takes steady background noise (fans, hum, hiss, room tone) out of speech. A noise profile is measured
// from the quietest moments of a stretch of the clip; then each short frame of sound is turned down, band
// by band, where it is no louder than that noise, and left alone where it is. Spectral subtraction on a
// 1024-point STFT with 75% overlap, gains smoothed over time and frequency against "musical" noise.
//
// Streams interleaved audio with a fixed delay of kLatency frames: what process() writes is the input from
// kLatency frames earlier. To start output at a given point, prime() with the kLatency frames from that
// point on and keep reading the input that far ahead.
class Denoiser {
public:
    static constexpr int kSize = 1024;
    static constexpr int kHop = kSize / 4;
    static constexpr int kBins = kSize / 2 + 1;
    static constexpr int kLatency = kSize;

    // The noise in `frames` interleaved frames: the average power per band of their quietest tenth.
    // Empty when there is too little sound to measure (under one frame).
    static std::vector<float> profile(const float* samples, std::size_t frames, int channels);

    // `strength` 0 to 1: how far noise is turned down, from 6 dB to 24 dB, and how hard bands near the
    // noise level are pushed.
    Denoiser(int channels, std::vector<float> noise, double strength);

    // Forgets the sound so far (after a jump); the profile stays.
    void reset();
    // Feeds input and throws the output away: the first kLatency frames after a reset().
    void prime(const float* samples, std::size_t frames);
    // Denoises `frames` interleaved frames from `in` to `out`; they may be the same buffer.
    void process(const float* in, float* out, std::size_t frames);

private:
    void runFrame();

    std::size_t channels_;
    std::vector<float> noise_;
    float overSubtract_;
    float floor_;
    std::vector<float> window_;
    std::vector<std::vector<float>> input_;  // per channel, the last kSize samples
    std::vector<std::vector<float>> output_; // per channel, overlap-add accumulator
    std::vector<std::vector<float>> ready_;  // per channel, kHop finished samples
    std::vector<std::vector<float>> gain_;   // per channel, last frame's gains
    std::vector<std::complex<float>> spectrum_;
    std::vector<float> rawGain_;
    std::size_t fill_ = 0;
};

// In-place radix-2 FFT of a power-of-two length; `inverse` without the 1/n scale.
void fft(std::vector<std::complex<float>>& data, bool inverse);

} // namespace camawesome::media
