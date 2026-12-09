// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "canawesome/media/VideoDecoder.hpp"

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <memory>
#include <mutex>
#include <thread>

namespace canawesome::media {

// The frame to show at time t: the latest frame whose presentation time is not after t. Frames are
// sorted by time. Returns the index, or -1 when every frame is still in the future.
int pickFrame(const std::deque<std::shared_ptr<DecodedFrame>>& frames, std::int64_t t);

// True when frame f is the one that should be on screen at time t (t falls inside its duration).
bool covers(const DecodedFrame& f, std::int64_t t);

// Feeds one timeline track: a decoder on its own thread that either reads ahead while playing or
// decodes to an exact frame when the playhead jumps. The renderer asks frameAt(playhead) once per
// display refresh; that call never waits for the decoder.
class FrameSource {
public:
    struct Stats {
        std::uint64_t decoded = 0;   // frames out of the decoder
        std::uint64_t seeks = 0;     // jumps that needed a keyframe seek
        std::uint64_t retargets = 0; // jumps served by decoding forward without a seek
        std::uint64_t interimFrames = 0; // keyframes shown while a jump decodes on to its exact frame
        std::uint64_t underruns = 0; // frameAt() calls while playing that found no current frame
        double decodeMsPerFrame = 0; // average wall time per decoded frame on the worker
    };

    explicit FrameSource(std::unique_ptr<VideoDecoder> decoder, int readAhead = 8);
    ~FrameSource();
    FrameSource(const FrameSource&) = delete;
    FrameSource& operator=(const FrameSource&) = delete;

    [[nodiscard]] const StreamInfo& info() const { return info_; }
    [[nodiscard]] std::string describe() const { return description_; }

    // Shows the exact frame at ptsNs and stops reading ahead. A newer call replaces an older one that is
    // still decoding; the worker keeps decoding forward instead of seeking again when it can.
    void seek(std::int64_t ptsNs);
    // Reads ahead from ptsNs for playback.
    void play(std::int64_t fromNs);
    void pause();

    // The frame for time t, or the last one returned if nothing newer is ready (nullptr before the
    // first frame). Drops queued frames older than it.
    std::shared_ptr<const DecodedFrame> frameAt(std::int64_t t);
    // True once the frame covering t has been decoded (and so frameAt(t) returns it).
    bool ready(std::int64_t t);

    Stats stats() const;

private:
    void run();

    std::unique_ptr<VideoDecoder> decoder_;
    StreamInfo info_;
    std::string description_;
    const int readAhead_;

    mutable std::mutex mutex_;
    std::condition_variable wake_;
    std::deque<std::shared_ptr<DecodedFrame>> queue_;
    std::shared_ptr<const DecodedFrame> shown_;
    std::int64_t target_ = 0;
    std::uint64_t generation_ = 1; // bumped by every seek/play
    bool playing_ = false;
    bool stop_ = false;
    bool ended_ = false;
    Stats stats_;
    double decodeMsTotal_ = 0;
    std::thread worker_;
};

} // namespace canawesome::media
