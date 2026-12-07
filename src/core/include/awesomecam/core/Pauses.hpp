// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "awesomecam/core/Timeline.hpp"

#include <algorithm>
#include <cmath>
#include <vector>

namespace awesomecam::core {

// Finding the pauses in speech, to cut them out ("Cut pauses"). Works on a loudness outline: the loudest
// sample of each short part of the file (the timeline's waveform peaks), 0 to 1.
struct PauseOptions {
    double minPause = 0.7;    // seconds of quiet that count as a pause
    double margin = 0.15;     // seconds of each pause kept before and after the cut, so words aren't clipped
    double thresholdDb = 0;   // quieter than this (dBFS, below 0) is quiet; 0: picked from the sound itself
};

struct Pause {
    Micros from = 0; // in the file
    Micros to = 0;
};

inline double peakDb(float peak)
{
    return 20.0 * std::log10(std::max(static_cast<double>(peak), 1e-5)); // floor at -100 dB
}

// The quiet threshold the sound suggests: a quarter of the way (at least 6 dB) from its quiet level (the
// 10th percentile) up to its speaking level (the 90th). Nothing (0) when the two are within 10 dB: no
// clear pauses to find.
inline double pauseThreshold(std::vector<double> db)
{
    if (db.size() < 10) return 0;
    std::sort(db.begin(), db.end());
    const double quiet = db[db.size() / 10];
    const double loud = db[db.size() * 9 / 10];
    if (loud - quiet < 10) return 0;
    return quiet + std::max(6.0, (loud - quiet) * 0.25);
}

// The pauses in [from, to) of a file whose outline has `perSecond` peaks a second, as the stretches to cut
// (each pause less its margins), in order.
inline std::vector<Pause> findPauses(const std::vector<float>& peaks, int perSecond, Micros from, Micros to, const PauseOptions& o = {})
{
    std::vector<Pause> out;
    if (perSecond <= 0 || to <= from) return out;
    const auto index = [&](Micros t) {
        return std::clamp<std::int64_t>(static_cast<std::int64_t>(std::floor(static_cast<double>(t) * perSecond / 1e6)), 0,
                                        static_cast<std::int64_t>(peaks.size()));
    };
    const std::int64_t a = index(from);
    const std::int64_t b = index(to);
    if (b - a < 2) return out;
    std::vector<double> db;
    db.reserve(static_cast<std::size_t>(b - a));
    for (std::int64_t i = a; i < b; ++i) db.push_back(peakDb(peaks[static_cast<std::size_t>(i)]));
    const double threshold = o.thresholdDb < 0 ? o.thresholdDb : pauseThreshold(db);
    if (threshold >= 0) return out;
    const auto time = [&](std::int64_t i) { return static_cast<Micros>(std::llround(static_cast<double>(i) * 1e6 / perSecond)); };
    const auto margin = static_cast<Micros>(std::llround(o.margin * 1e6));
    const auto minPause = static_cast<Micros>(std::llround(o.minPause * 1e6));
    std::int64_t runStart = -1;
    for (std::int64_t i = a; i <= b; ++i) {
        const bool quiet = i < b && db[static_cast<std::size_t>(i - a)] < threshold;
        if (quiet && runStart < 0) runStart = i;
        if (!quiet && runStart >= 0) {
            const Micros s = std::max(time(runStart), from);
            const Micros e = std::min(time(i), to);
            if (e - s >= minPause && e - s > 2 * margin + kMinClip) out.push_back({s + margin, e - margin});
            runStart = -1;
        }
    }
    return out;
}

// The loudest peak in [from, to) of a file's outline (0 to 1), as findPauses reads it.
inline float loudestPeak(const std::vector<float>& peaks, int perSecond, Micros from, Micros to)
{
    if (perSecond <= 0 || to <= from) return 0;
    const auto index = [&](Micros t) {
        return std::clamp<std::int64_t>(static_cast<std::int64_t>(std::floor(static_cast<double>(t) * perSecond / 1e6)), 0,
                                        static_cast<std::int64_t>(peaks.size()));
    };
    float loudest = 0;
    for (std::int64_t i = index(from), b = index(to); i < b; ++i) loudest = std::max(loudest, peaks[static_cast<std::size_t>(i)]);
    return loudest;
}

// The volume that brings a clip's loudest peak to `targetDb` dBFS (normalize), up to `maxGain`; 0 when the
// part is silent (nothing to bring up).
inline double normalizeGain(float loudest, double targetDb = -1.0, double maxGain = 4.0)
{
    if (loudest < 1e-4f) return 0;
    return std::min(maxGain, std::pow(10.0, targetDb / 20.0) / static_cast<double>(loudest));
}

} // namespace awesomecam::core
