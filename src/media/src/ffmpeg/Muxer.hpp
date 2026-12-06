// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
// Internal: one output file shared by every encoder of a recording. Thread-safe writes.
#pragma once

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
}

#include "camawesome/media/Recording.hpp"

#include <atomic>
#include <cstdint>
#include <deque>
#include <memory>
#include <mutex>
#include <string>

namespace camawesome::media {

class VideoEncoder;

class Muxer {
public:
    explicit Muxer(const std::string& path, const RecordingOptions& options = {});
    ~Muxer();
    Muxer(const Muxer&) = delete;
    Muxer& operator=(const Muxer&) = delete;

    // Codec contexts must set AV_CODEC_FLAG_GLOBAL_HEADER before they open when this is true.
    [[nodiscard]] bool needsGlobalHeader() const;
    // Before start(). The stream's time base is the codec's.
    AVStream* addStream(const AVCodecContext* codec, const std::string& title);
    void start();
    // Rescales from the codec time base and interleaves. Unrefs the packet.
    void write(AVPacket* packet, AVRational codecTimeBase, AVStream* stream);
    void finish();
    // Replay muxers only (RecordingOptions::replaySeconds): see Recording::saveReplay.
    double saveReplay(const std::string& path);

private:
    struct Kept {
        AVPacket* packet = nullptr; // in its stream's time base
        std::int64_t ns = 0;        // its pts in nanoseconds
    };
    void prune();

    std::string path_;
    bool crashSafe_ = true;
    double replaySeconds_ = 0;
    std::deque<Kept> kept_;
    std::int64_t newestNs_ = 0;
    AVFormatContext* format_ = nullptr;
    bool started_ = false;
    bool finished_ = false;
    std::mutex mutex_;
};

// Capture-clock time zero of a recording; -1 until the recording starts.
using Origin = std::atomic<std::int64_t>;

// The platform's video encoder (D3D11 on Windows, VA-API/NVENC on Linux) writing into a shared muxer.
// muxer == nullptr: it opens its own file and takes its
// first frame as the origin (createHardwareEncoder()).
std::unique_ptr<VideoEncoder> createPlatformEncoder(std::shared_ptr<Muxer> muxer, const Origin* origin);

} // namespace camawesome::media
