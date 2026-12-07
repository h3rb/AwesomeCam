// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
#include "awesomecam/media/AudioSync.hpp"

#include <algorithm>
#include <cmath>

namespace awesomecam::media {

AudioSync::AudioSync(const AudioSyncOptions& options) : options_(options) {}

AudioSyncAction AudioSync::onPacket(double packetTimeS, double position)
{
    const double rate = options_.sampleRate;
    const double error = packetTimeS * rate - position; // positive: the audio is behind, it needs samples
    const double errorMs = error * 1000.0 / rate;
    AudioSyncAction action;
    ++stats_.packets;

    // A step must show on two packets in a row, in the same direction, so a single bad timestamp is ignored.
    const bool beyond = std::abs(error) > options_.hardLimitS * rate;
    const int direction = error > 0 ? 1 : -1;
    beyondLimit_ = beyond ? (beyondLimit_ * direction > 0 ? beyondLimit_ + direction : direction) : 0;
    const bool hard = beyondLimit_ >= 2 || beyondLimit_ <= -2 || std::abs(error) > options_.certainStepS * rate;
    if (beyond && !hard && started_) {
        return action; // wait for the next packet; keep this one out of the average
    }
    if (!started_ || hard) {
        beyondLimit_ = 0;
        // Line the packet up exactly: the first packet after the origin, a gap, or data the device lost.
        const auto samples = static_cast<std::int64_t>(std::llround(error));
        if (samples > 0) {
            action.insertSilence = samples;
            stats_.silenceInserted += samples;
            if (started_) ++stats_.gapsFilled;
        } else if (samples < 0) {
            action.dropSamples = -samples;
            stats_.samplesDropped += -samples;
            if (started_) ++stats_.overlapsTrimmed;
        }
        if (stats_.packets > 1) {
            // The pending correction was measured against the old alignment.
            action.compensate = true;
            action.compensationDistance = static_cast<std::int64_t>(options_.windowS * rate);
        }
        started_ = true;
        windowStartS_ = packetTimeS;
        windowSum_ = 0;
        windowCount_ = 0;
        return action;
    }

    if (packetTimeS >= options_.settleS) {
        stats_.maxErrorMs = std::max(stats_.maxErrorMs, std::abs(errorMs));
    }
    windowSum_ += error;
    ++windowCount_;
    if (packetTimeS - windowStartS_ >= options_.windowS) {
        const double average = windowSum_ / windowCount_;
        const double averageMs = average * 1000.0 / rate;
        if (packetTimeS >= options_.settleS) {
            stats_.maxWindowErrorMs = std::max(stats_.maxWindowErrorMs, std::abs(averageMs));
        }
        stats_.lastWindowErrorMs = averageMs;
        // Close the averaged error over the next window. The stretch is capped so it stays inaudible;
        // a larger error is closed over several windows (or, past hardLimitS, at once).
        const double distance = options_.windowS * rate;
        const double limit = options_.maxStretch * distance;
        action.compensate = true;
        action.compensationDelta = static_cast<std::int64_t>(std::llround(std::clamp(average, -limit, limit)));
        action.compensationDistance = static_cast<std::int64_t>(distance);
        windowStartS_ = packetTimeS;
        windowSum_ = 0;
        windowCount_ = 0;
    }
    return action;
}

void ClockDriftEstimator::add(double deviceSeconds, double clockSeconds)
{
    if (n_ == 0) {
        x0_ = clockSeconds;
        y0_ = deviceSeconds;
        firstX_ = clockSeconds;
    }
    // Centre on the first sample so the sums keep their precision over hours.
    const double x = clockSeconds - x0_;
    const double y = deviceSeconds - y0_;
    n_ += 1;
    sx_ += x;
    sy_ += y;
    sxx_ += x * x;
    sxy_ += x * y;
    lastX_ = clockSeconds;
}

double ClockDriftEstimator::ppm() const
{
    if (n_ < 2 || spanS() < 2.0) return 0;
    const double denominator = n_ * sxx_ - sx_ * sx_;
    if (denominator <= 0) return 0;
    const double slope = (n_ * sxy_ - sx_ * sy_) / denominator;
    return (slope - 1.0) * 1e6;
}

} // namespace awesomecam::media
