// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
// Keeps an audio track on the recording's clock. Every sound card runs its own sample clock, a little fast
// or slow against the clock that stamps video frames (tens of ppm is common: 0.1 s an hour). Counting
// samples alone would let a track slide out of sync, so each packet's capture time is compared with where
// its samples will land in the file, and the difference is closed by stretching the audio slightly.
// Pure logic with no FFmpeg or OS calls, so it is unit-tested.
#pragma once

#include <cstdint>

namespace awesomecam::media {

struct AudioSyncOptions {
    int sampleRate = 48000;   // output rate; positions and actions are in output samples
    // Errors beyond this on two packets in a row are a step, not drift: the device lost data, or system audio
    // resumed. They are closed at once with silence or a trim. Half a frame at 120 fps; device timestamps
    // jitter well under a millisecond, and one stray timestamp alone never triggers it.
    double hardLimitS = 0.004;
    double certainStepS = 0.05; // steps this large are never jitter: closed on the first packet
    double windowS = 1.0;     // the error is averaged over this window, then corrected over the next one
    double maxStretch = 0.002; // most the playback speed may change while correcting (0.2%, inaudible)
    double settleS = 2.0;     // errors in the first seconds are left out of the statistics
};

// What the caller does before writing the packet. At most one of insert and drop is non-zero.
struct AudioSyncAction {
    std::int64_t insertSilence = 0; // output samples of silence to add before the packet
    std::int64_t dropSamples = 0;   // output samples to cut from the start of the packet
    bool compensate = false;        // when true, stretch by delta samples spread over distance samples
    std::int64_t compensationDelta = 0;
    std::int64_t compensationDistance = 0;
};

struct AudioSyncStats {
    std::uint64_t packets = 0;
    std::uint64_t gapsFilled = 0;      // hard corrections that inserted silence (system audio goes quiet, data lost)
    std::uint64_t overlapsTrimmed = 0;
    std::int64_t silenceInserted = 0;  // samples, the first packet's lead-in included
    std::int64_t samplesDropped = 0;
    double maxErrorMs = 0;             // largest single-packet error after settling (includes timestamp jitter)
    double maxWindowErrorMs = 0;       // largest window-averaged error after settling: the sync that is heard
    double lastWindowErrorMs = 0;
};

class AudioSync {
public:
    explicit AudioSync(const AudioSyncOptions& options = {});

    // packetTimeS: capture time of the packet's first sample, in seconds from the recording's origin.
    // position: the output sample that packet's first sample would land on if nothing were done.
    AudioSyncAction onPacket(double packetTimeS, double position);

    // The caller wrote samples on its own (silence while the device sent nothing): line the next packet up
    // exactly instead of stretching towards it.
    void resync() { started_ = false; }

    [[nodiscard]] const AudioSyncStats& stats() const { return stats_; }

private:
    AudioSyncOptions options_;
    AudioSyncStats stats_;
    bool started_ = false;
    double windowStartS_ = 0;
    double windowSum_ = 0;
    int beyondLimit_ = 0; // consecutive packets past hardLimitS, signed by direction
    int windowCount_ = 0;
};

// Measures how fast a device's sample clock runs against the recording clock, from (frames produced, time)
// pairs. Least squares over the whole run, so timestamp jitter averages out.
class ClockDriftEstimator {
public:
    void add(double deviceSeconds, double clockSeconds);
    // Parts per million the device runs fast (positive) or slow. 0 until two seconds of data exist.
    [[nodiscard]] double ppm() const;
    [[nodiscard]] double spanS() const { return n_ > 0 ? lastX_ - firstX_ : 0; }

private:
    double n_ = 0, sx_ = 0, sy_ = 0, sxx_ = 0, sxy_ = 0;
    double firstX_ = 0, lastX_ = 0, x0_ = 0, y0_ = 0;
};

} // namespace awesomecam::media
