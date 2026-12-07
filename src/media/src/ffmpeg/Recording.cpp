// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
#include "awesomecam/media/Recording.hpp"

#include "AudioTrack.hpp"
#include "Muxer.hpp"

#include <stdexcept>
#include <vector>

namespace awesomecam::media {

namespace {

class FfmpegRecording final : public Recording {
public:
    FfmpegRecording(const std::string& path, const RecordingOptions& options) : muxer_(std::make_shared<Muxer>(path, options)) {}

    ~FfmpegRecording() override
    {
        try {
            finish(capture::monotonicNowNs());
        } catch (...) {
        }
    }

    VideoEncoder& addVideo(const EncoderOptions& options, void* device) override
    {
        auto encoder = createPlatformEncoder(muxer_, &origin_);
        encoder->open(options, device);
        video_.push_back(std::move(encoder));
        return *video_.back();
    }

    AudioTrackEncoder& addAudio(const AudioTrackOptions& options, const capture::AudioFormat& format,
                                bool system) override
    {
        audio_.push_back(createAudioTrack(muxer_, &origin_, options, format, system));
        return *audio_.back();
    }

    void start(std::int64_t originNs) override
    {
        muxer_->start();
        origin_ = originNs;
    }

    void finish(std::int64_t endNs) override
    {
        if (finished_) return;
        finished_ = true;
        for (auto& v : video_) v->finish();
        for (auto& a : audio_) finishAudioTrack(*a, endNs);
        muxer_->finish();
    }

    double saveReplay(const std::string& path) override { return muxer_->saveReplay(path); }

private:
    std::shared_ptr<Muxer> muxer_;
    Origin origin_{-1};
    std::vector<std::unique_ptr<VideoEncoder>> video_;
    std::vector<std::unique_ptr<AudioTrackEncoder>> audio_;
    bool finished_ = false;
};

} // namespace

std::unique_ptr<Recording> createRecording(const std::string& path, const RecordingOptions& options)
{
    return std::make_unique<FfmpegRecording>(path, options);
}

} // namespace awesomecam::media
