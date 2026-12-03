// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
// Frame pacing and drop accounting for a capture stream. Pure logic, unit-tested.
//
// A "miss" is a frame inferred missing from a gap between delivered frames: an interval of about N source
// periods means N-1 frames never arrived. This only holds while the captured content changes every refresh (the bench's
// test pattern guarantees that), because compositors send nothing for a static screen.
#pragma once

#include <cstdint>
#include <vector>

namespace camawesome::capture {

class FrameStats {
public:
    // sourceFps: the rate the backend delivers at (display refresh). targetFps: the rate to record at.
    FrameStats(double sourceFps, double targetFps);

    // Records a delivered frame. Returns false when the frame should be skipped because the source is faster
    // than the target rate. Skips are not misses.
    bool accept(std::int64_t timestampNs);

    struct Summary {
        std::uint64_t delivered = 0;  // every frame the backend handed over
        std::uint64_t kept = 0;       // frames passed on to the encoder
        std::uint64_t skipped = 0;    // dropped on purpose by pacing
        std::uint64_t missed = 0;     // source frames inferred missing from gaps (vsyncs with no frame)
        std::uint64_t lost = 0;       // holes in the recording: expected output frames minus kept frames
        double durationS = 0.0;       // first to last kept frame
        double averageFps = 0.0;      // kept frames per second
        double missedPercent = 0.0;   // missed / (delivered + missed)
        double lostPercent = 0.0;     // lost / expected output frames
        double intervalP50Ms = 0.0;
        double intervalP99Ms = 0.0;
        double intervalMaxMs = 0.0;
    };
    [[nodiscard]] Summary summary() const;

private:
    double sourcePeriodNs_;
    double targetPeriodNs_;
    double outputPeriodNs_;         // the slower of source and target: what the recording should hold
    std::int64_t firstNs_ = -1;
    std::int64_t lastNs_ = -1;      // last delivered
    std::int64_t lastKeptNs_ = -1;
    double nextDueNs_ = 0.0;        // pacing deadline for the next kept frame
    std::uint64_t delivered_ = 0;
    std::uint64_t skipped_ = 0;
    std::uint64_t missed_ = 0;
    std::uint64_t kept_ = 0;
    std::vector<float> intervalsMs_; // between kept frames
};

} // namespace camawesome::capture
