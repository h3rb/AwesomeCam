// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
#include "camawesome/media/AudioSync.hpp"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <random>

using camawesome::media::AudioSync;
using camawesome::media::AudioSyncAction;
using camawesome::media::ClockDriftEstimator;

namespace {

// Stands in for the resampler: output samples produced, with swresample-style compensation (a new
// compensation replaces the pending one and is spread evenly over its distance).
struct FakeTrack {
    double produced = 0;
    double rate = 0;      // extra output samples per output sample while compensating
    double remaining = 0; // output samples left in the current compensation

    void apply(const AudioSyncAction& a)
    {
        if (a.compensate) {
            rate = a.compensationDistance > 0 ? static_cast<double>(a.compensationDelta) / static_cast<double>(a.compensationDistance) : 0;
            remaining = static_cast<double>(a.compensationDistance);
        }
        produced += static_cast<double>(a.insertSilence);
        produced -= static_cast<double>(a.dropSamples);
    }
    void write(double frames)
    {
        const double stretched = std::min(frames, remaining);
        produced += frames + stretched * rate;
        remaining -= stretched;
    }
};

struct Run {
    double finalErrorMs = 0;
    camawesome::media::AudioSyncStats stats;
};

// A device whose clock runs `ppm` fast, delivering 10 ms packets with `jitterMs` of timestamp noise.
// Packets whose time falls in [gapFrom, gapTo) are never delivered (system audio going quiet).
Run simulate(double ppm, double seconds, double jitterMs, double startS = 0.0, double gapFrom = -1, double gapTo = -1)
{
    constexpr int kRate = 48000;
    constexpr int kFrames = 480;
    AudioSync sync;
    FakeTrack track;
    std::mt19937 rng(42);
    std::uniform_real_distribution<double> jitter(-jitterMs / 1000.0, jitterMs / 1000.0);
    const double packetSeconds = kFrames / (kRate * (1.0 + ppm * 1e-6)); // real time per packet
    double lastTime = 0;
    for (double t = startS; t < seconds; t += packetSeconds) {
        if (t >= gapFrom && t < gapTo) continue;
        const auto action = sync.onPacket(t + jitter(rng), track.produced);
        track.apply(action);
        track.write(kFrames - static_cast<double>(action.dropSamples));
        lastTime = t + packetSeconds;
    }
    Run r;
    r.finalErrorMs = (lastTime * kRate - track.produced) * 1000.0 / kRate;
    r.stats = sync.stats();
    return r;
}

} // namespace

TEST_CASE("AudioSync keeps a fast device in sync for 30 minutes", "[media][audio]")
{
    const auto r = simulate(+120.0, 1800.0, 0.5);
    // Uncorrected, 120 ppm is 216 ms after 30 minutes. One frame at 120 fps is 8.3 ms.
    CHECK(std::abs(r.finalErrorMs) < 1.0);
    CHECK(r.stats.maxWindowErrorMs < 1.0);
    CHECK(r.stats.gapsFilled == 0);
    CHECK(r.stats.overlapsTrimmed == 0);
}

TEST_CASE("AudioSync keeps a slow device in sync for 30 minutes", "[media][audio]")
{
    const auto r = simulate(-300.0, 1800.0, 1.0);
    CHECK(std::abs(r.finalErrorMs) < 1.0);
    CHECK(r.stats.maxWindowErrorMs < 1.0);
    CHECK(r.stats.gapsFilled == 0);
}

TEST_CASE("AudioSync pads the lead-in before the first packet", "[media][audio]")
{
    const auto r = simulate(0.0, 10.0, 0.0, 0.05);
    CHECK(r.stats.silenceInserted == 2400);
    CHECK(std::abs(r.finalErrorMs) < 0.1);
}

TEST_CASE("AudioSync fills a gap with silence", "[media][audio]")
{
    const auto r = simulate(50.0, 60.0, 0.5, 0.0, 20.0, 25.0);
    CHECK(r.stats.gapsFilled == 1);
    CHECK(r.stats.silenceInserted == Catch::Approx(5.0 * 48000).margin(600));
    CHECK(std::abs(r.finalErrorMs) < 1.0);
    CHECK(r.stats.maxWindowErrorMs < 1.0);
}

TEST_CASE("AudioSync caps the stretch it uses", "[media][audio]")
{
    AudioSync sync;
    sync.onPacket(0.0, 0.0);
    // 3 ms behind: under the hard limit, so it is closed by stretching, at most 0.2% per window.
    AudioSyncAction last;
    for (int i = 1; i <= 101; ++i) {
        const auto a = sync.onPacket(i * 0.01, i * 480.0 - 144.0);
        if (a.compensate) last = a;
    }
    CHECK(last.compensate);
    CHECK(last.compensationDelta == 96); // 0.2% of 48000
    CHECK(last.compensationDistance == 48000);
}

TEST_CASE("ClockDriftEstimator measures ppm through jitter", "[media][audio]")
{
    ClockDriftEstimator e;
    std::mt19937 rng(7);
    std::uniform_real_distribution<double> jitter(-0.002, 0.002);
    for (int i = 0; i < 60000; ++i) { // 10 minutes of 10 ms packets
        const double clock = 100.0 + i * 0.01;
        e.add(i * 0.01 * (1.0 + 37e-6), clock + jitter(rng));
    }
    CHECK(e.ppm() == Catch::Approx(37.0).margin(1.0));
    CHECK(e.spanS() == Catch::Approx(600.0).margin(0.1));
}

TEST_CASE("AudioSync closes small steps from data the device lost", "[media][audio]")
{
    // A device that silently loses 2 ms here and there, 2.5% of its data overall (seen on a USB interface).
    AudioSync sync;
    FakeTrack track;
    double t = 0;
    for (int i = 0; i < 60000; ++i) { // 10 minutes
        const auto action = sync.onPacket(t, track.produced);
        track.apply(action);
        track.write(480 - static_cast<double>(action.dropSamples));
        t += 0.01 + (i % 8 == 0 ? 0.002 : 0.0); // the lost 2 ms show as a later timestamp
    }
    const auto& s = sync.stats();
    CHECK(s.maxWindowErrorMs < 4.2);
    CHECK(s.gapsFilled > 0);
    CHECK(std::abs((t * 48000 - track.produced) / 48.0) < 4.2);
}

TEST_CASE("AudioSync ignores a single stray timestamp", "[media][audio]")
{
    AudioSync sync;
    FakeTrack track;
    for (int i = 0; i < 1000; ++i) {
        const double stray = i == 500 ? 0.006 : 0.0; // one packet stamped 6 ms late
        const auto action = sync.onPacket(i * 0.01 + stray, track.produced);
        track.apply(action);
        track.write(480);
    }
    CHECK(sync.stats().gapsFilled == 0);
    CHECK(sync.stats().overlapsTrimmed == 0);
    CHECK(sync.stats().silenceInserted == 0);
}
