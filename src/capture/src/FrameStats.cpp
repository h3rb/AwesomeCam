// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
#include "canawesome/capture/FrameStats.hpp"

#include <algorithm>
#include <cmath>

namespace canawesome::capture {

namespace {
// Timestamps jitter around vsync. A frame up to this fraction of a target period early still meets its
// deadline. Small enough that a source 4x faster than the target does not slip an extra frame in.
constexpr double kPacingTolerance = 0.2;

double periodOf(double fps) { return 1e9 / (fps > 0.0 ? fps : 60.0); }
} // namespace

FrameStats::FrameStats(double sourceFps, double targetFps)
    : sourcePeriodNs_(periodOf(sourceFps)), targetPeriodNs_(periodOf(targetFps)),
      outputPeriodNs_(std::max(sourcePeriodNs_, targetPeriodNs_))
{
}

bool FrameStats::accept(std::int64_t timestampNs)
{
    ++delivered_;
    if (lastNs_ >= 0) {
        const auto periods = std::llround(static_cast<double>(timestampNs - lastNs_) / sourcePeriodNs_);
        if (periods > 1) {
            missed_ += static_cast<std::uint64_t>(periods - 1);
        }
    } else {
        firstNs_ = timestampNs;
        nextDueNs_ = static_cast<double>(timestampNs);
    }
    lastNs_ = timestampNs;

    const auto t = static_cast<double>(timestampNs);
    if (t < nextDueNs_ - kPacingTolerance * targetPeriodNs_) {
        ++skipped_;
        return false;
    }
    // Deadlines advance on a fixed grid so jitter does not accumulate; after a stall, restart from now.
    nextDueNs_ += targetPeriodNs_;
    if (nextDueNs_ < t) {
        nextDueNs_ = t + targetPeriodNs_;
    }
    if (lastKeptNs_ >= 0) {
        intervalsMs_.push_back(static_cast<float>((t - static_cast<double>(lastKeptNs_)) / 1e6));
    }
    lastKeptNs_ = timestampNs;
    ++kept_;
    return true;
}

FrameStats::Summary FrameStats::summary() const
{
    Summary s;
    s.delivered = delivered_;
    s.skipped = skipped_;
    s.kept = kept_;
    s.missed = missed_;
    if (s.delivered + s.missed > 0) {
        s.missedPercent = 100.0 * static_cast<double>(s.missed) / static_cast<double>(s.delivered + s.missed);
    }
    if (firstNs_ >= 0 && lastKeptNs_ > firstNs_) {
        s.durationS = static_cast<double>(lastKeptNs_ - firstNs_) / 1e9;
        s.averageFps = static_cast<double>(s.kept - 1) / s.durationS;
        // A source miss only hurts the recording when no other source frame could fill that output slot,
        // e.g. at 30 fps from a 60 Hz display a missing vsync usually costs nothing.
        const auto expected = std::llround(s.durationS * 1e9 / outputPeriodNs_) + 1;
        s.lost = expected > static_cast<long long>(s.kept) ? static_cast<std::uint64_t>(expected) - s.kept : 0;
        s.lostPercent = 100.0 * static_cast<double>(s.lost) / static_cast<double>(expected);
    }
    if (!intervalsMs_.empty()) {
        auto sorted = intervalsMs_;
        std::sort(sorted.begin(), sorted.end());
        const auto at = [&](double q) {
            const auto i = static_cast<std::size_t>(q * static_cast<double>(sorted.size() - 1));
            return static_cast<double>(sorted[i]);
        };
        s.intervalP50Ms = at(0.50);
        s.intervalP99Ms = at(0.99);
        s.intervalMaxMs = static_cast<double>(sorted.back());
    }
    return s;
}

} // namespace canawesome::capture
