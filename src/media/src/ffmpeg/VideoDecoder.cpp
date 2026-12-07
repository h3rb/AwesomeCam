// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
// File decoding for the timeline preview: FFmpeg demux and decode, hardware where the platform offers
// it (D3D11VA on Windows, VA-API on Linux), frames handed over in system memory as NV12 or YUV 4:2:0.
#include "awesomecam/media/VideoDecoder.hpp"

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/hwcontext.h>
#include <libavutil/imgutils.h>
#include <libavutil/pixdesc.h>
#include <libswscale/swscale.h>
}

#include <stdexcept>
#include <string>
#include <algorithm>
#include <vector>

namespace awesomecam::media {

namespace {

std::string errorText(int err)
{
    char buf[AV_ERROR_MAX_STRING_SIZE]{};
    av_strerror(err, buf, sizeof(buf));
    return buf;
}

constexpr AVRational kNs{1, 1'000'000'000};

std::shared_ptr<AVFrame> makeFrame()
{
    return {av_frame_alloc(), [](AVFrame* f) { av_frame_free(&f); }};
}

class FfmpegVideoDecoder final : public VideoDecoder {
public:
    FfmpegVideoDecoder(const std::string& path, const DecoderOptions& options)
    {
        if (int r = avformat_open_input(&format_, path.c_str(), nullptr, nullptr); r < 0) {
            throw std::runtime_error("cannot open " + path + ": " + errorText(r));
        }
        if (int r = avformat_find_stream_info(format_, nullptr); r < 0) {
            throw std::runtime_error("cannot read " + path + ": " + errorText(r));
        }
        const AVCodec* codec = nullptr;
        streamIndex_ = av_find_best_stream(format_, AVMEDIA_TYPE_VIDEO, -1, -1, &codec, 0);
        if (streamIndex_ < 0 || codec == nullptr) throw std::runtime_error(path + " has no decodable video");
        stream_ = format_->streams[streamIndex_];

        ctx_ = avcodec_alloc_context3(codec);
        avcodec_parameters_to_context(ctx_, stream_->codecpar);
        ctx_->pkt_timebase = stream_->time_base;

        openHardware(codec, options.hardware);
        if (hwDevice_ == nullptr) {
            ctx_->thread_count = options.threads;
            ctx_->thread_type = FF_THREAD_FRAME | FF_THREAD_SLICE;
        }
        if (int r = avcodec_open2(ctx_, codec, nullptr); r < 0) {
            throw std::runtime_error("cannot open the " + std::string(codec->name) + " decoder: " + errorText(r));
        }

        info_.width = ctx_->width;
        info_.height = ctx_->height;
        AVRational rate = av_guess_frame_rate(format_, stream_, nullptr);
        info_.frameRate = rate.num > 0 && rate.den > 0 ? av_q2d(rate) : 30.0;
        frameDurationNs_ = static_cast<std::int64_t>(1e9 / info_.frameRate);
        startPts_ = stream_->start_time != AV_NOPTS_VALUE ? stream_->start_time : 0;
        if (stream_->duration != AV_NOPTS_VALUE) {
            info_.durationNs = av_rescale_q(stream_->duration, stream_->time_base, kNs);
        } else if (format_->duration != AV_NOPTS_VALUE) {
            info_.durationNs = av_rescale_q(format_->duration, AVRational{1, AV_TIME_BASE}, kNs);
        }
        info_.codec = codec->name;
        description_ = std::string(codec->name) + (hwDevice_ != nullptr
                                                         ? " (" + std::string(av_hwdevice_get_type_name(hwType_)) + ")"
                                                         : " (software, " + std::to_string(ctx_->thread_count) + " threads)");
        packet_ = av_packet_alloc();
        frame_ = av_frame_alloc();
    }

    ~FfmpegVideoDecoder() override
    {
        sws_freeContext(sws_);
        av_frame_free(&frame_);
        av_packet_free(&packet_);
        avcodec_free_context(&ctx_);
        av_buffer_unref(&hwDevice_);
        avformat_close_input(&format_);
    }

    const StreamInfo& info() const override { return info_; }
    std::string describe() const override { return description_; }

    void seek(std::int64_t ptsNs) override
    {
        const std::int64_t ts = av_rescale_q(ptsNs, kNs, stream_->time_base) + startPts_;
        if (int r = av_seek_frame(format_, streamIndex_, ts, AVSEEK_FLAG_BACKWARD); r < 0) {
            av_seek_frame(format_, streamIndex_, startPts_, AVSEEK_FLAG_BACKWARD);
        }
        avcodec_flush_buffers(ctx_);
        inputEnded_ = false;
        lastPts_ = AV_NOPTS_VALUE;
    }

    std::shared_ptr<DecodedFrame> next(std::int64_t keepFromNs) override
    {
        for (;;) {
            int r = avcodec_receive_frame(ctx_, frame_);
            if (r == 0) return wrap(keepFromNs);
            if (r == AVERROR_EOF) return nullptr;
            if (r != AVERROR(EAGAIN)) throw std::runtime_error("decode failed: " + errorText(r));
            if (inputEnded_) return nullptr;
            r = av_read_frame(format_, packet_);
            if (r < 0) {
                avcodec_send_packet(ctx_, nullptr); // drain
                inputEnded_ = true;
                continue;
            }
            if (packet_->stream_index == streamIndex_) {
                // On the way to a seek target, frames nothing refers to and that end before it are never
                // shown: let the decoder skip them. Recordings with a keyframe every few seconds have many.
                bool passed = false;
                if (packet_->pts != AV_NOPTS_VALUE && keepFromNs != INT64_MIN) {
                    const std::int64_t at = av_rescale_q(packet_->pts - startPts_, stream_->time_base, kNs);
                    passed = at + frameDurationNs_ <= keepFromNs;
                }
                ctx_->skip_frame = passed ? AVDISCARD_NONREF : AVDISCARD_DEFAULT;
                avcodec_send_packet(ctx_, packet_);
            }
            av_packet_unref(packet_);
        }
    }

private:
    void openHardware(const AVCodec* codec, const std::string& wanted)
    {
        if (wanted == "none" || wanted == "software") return;
        std::vector<AVHWDeviceType> types;
        if (wanted == "auto") {
#ifdef _WIN32
            types.push_back(AV_HWDEVICE_TYPE_D3D11VA);
#else
            types.push_back(AV_HWDEVICE_TYPE_VAAPI);
#endif
        } else {
            const AVHWDeviceType t = av_hwdevice_find_type_by_name(wanted.c_str());
            if (t == AV_HWDEVICE_TYPE_NONE) throw std::runtime_error("unknown hardware decoder " + wanted);
            types.push_back(t);
        }
        for (AVHWDeviceType type : types) {
            AVPixelFormat pixFmt = AV_PIX_FMT_NONE;
            for (int i = 0;; ++i) {
                const AVCodecHWConfig* config = avcodec_get_hw_config(codec, i);
                if (config == nullptr) break;
                if ((config->methods & AV_CODEC_HW_CONFIG_METHOD_HW_DEVICE_CTX) != 0 && config->device_type == type) {
                    pixFmt = config->pix_fmt;
                    break;
                }
            }
            if (pixFmt == AV_PIX_FMT_NONE) continue;
            if (av_hwdevice_ctx_create(&hwDevice_, type, nullptr, nullptr, 0) < 0) {
                hwDevice_ = nullptr;
                continue;
            }
            hwType_ = type;
            hwPixFmt_ = pixFmt;
            ctx_->hw_device_ctx = av_buffer_ref(hwDevice_);
            ctx_->opaque = this;
            ctx_->get_format = [](AVCodecContext* c, const AVPixelFormat* fmts) {
                auto* self = static_cast<FfmpegVideoDecoder*>(c->opaque);
                for (const AVPixelFormat* p = fmts; *p != AV_PIX_FMT_NONE; ++p) {
                    if (*p == self->hwPixFmt_) return *p;
                }
                return fmts[0]; // this stream cannot use the hardware path; decode in software
            };
            // Decoders hold onto surfaces for reference frames; leave room for the read-ahead queue too.
            ctx_->extra_hw_frames = 12;
            return;
        }
        if (wanted != "auto") throw std::runtime_error(wanted + " decoding is not available for " + codec->name);
    }

    std::shared_ptr<DecodedFrame> wrap(std::int64_t keepFromNs)
    {
        auto out = std::make_shared<DecodedFrame>();
        const std::int64_t pts = frame_->best_effort_timestamp != AV_NOPTS_VALUE ? frame_->best_effort_timestamp : frame_->pts;
        if (pts == AV_NOPTS_VALUE) {
            out->ptsNs = lastPts_ == AV_NOPTS_VALUE ? 0 : lastPts_ + frameDurationNs_;
        } else {
            out->ptsNs = av_rescale_q(pts - startPts_, stream_->time_base, kNs);
        }
        lastPts_ = out->ptsNs;
        out->durationNs = frameDurationNs_;
        out->width = frame_->width;
        out->height = frame_->height;
        if (out->ptsNs + frameDurationNs_ <= keepFromNs) {
            av_frame_unref(frame_); // passed on the way to a seek target: timing only
            return out;
        }

        std::shared_ptr<AVFrame> owned = makeFrame();
        if (frame_->format == hwPixFmt_ && hwPixFmt_ != AV_PIX_FMT_NONE) {
            owned->format = AV_PIX_FMT_NV12;
            if (int r = av_hwframe_transfer_data(owned.get(), frame_, 0); r < 0) {
                av_frame_unref(owned.get());
                owned->format = AV_PIX_FMT_NONE;
                if (int r2 = av_hwframe_transfer_data(owned.get(), frame_, 0); r2 < 0) {
                    av_frame_unref(frame_);
                    throw std::runtime_error("cannot read back a hardware frame: " + errorText(r2));
                }
            }
            av_frame_copy_props(owned.get(), frame_);
            av_frame_unref(frame_);
        } else {
            av_frame_move_ref(owned.get(), frame_);
        }

        auto fmt = static_cast<AVPixelFormat>(owned->format);
        bool jpegFormat = fmt == AV_PIX_FMT_YUVJ420P;
        if (fmt != AV_PIX_FMT_NV12 && fmt != AV_PIX_FMT_YUV420P && fmt != AV_PIX_FMT_YUVJ420P) {
            // 10-bit, 4:2:2, 4:4:4, RGB: 8-bit 4:2:0 (limited range) for the preview, keeping any transparency.
            owned = convert(owned);
            fmt = static_cast<AVPixelFormat>(owned->format);
            jpegFormat = false;
        }

        out->width = owned->width;
        out->height = owned->height;
        out->layout = fmt == AV_PIX_FMT_NV12 ? PlaneLayout::Nv12 : fmt == AV_PIX_FMT_YUVA420P ? PlaneLayout::Yuva420p : PlaneLayout::Yuv420p;
        out->fullRange = jpegFormat || owned->color_range == AVCOL_RANGE_JPEG;
        out->bt601 = owned->colorspace == AVCOL_SPC_BT470BG || owned->colorspace == AVCOL_SPC_SMPTE170M ||
                     (owned->colorspace == AVCOL_SPC_UNSPECIFIED && owned->height < 720);
        for (int i = 0; i < (out->layout == PlaneLayout::Yuva420p ? 4 : 3); ++i) {
            out->planes[i] = owned->data[i];
            out->strides[i] = owned->linesize[i];
        }
        out->holder = owned;
        return out;
    }

    std::shared_ptr<AVFrame> convert(const std::shared_ptr<AVFrame>& in)
    {
        // A picture with an alpha channel (or a palette, which can hold a see-through colour) keeps it.
        const AVPixFmtDescriptor* inDesc = av_pix_fmt_desc_get(static_cast<AVPixelFormat>(in->format));
        const bool alpha = inDesc != nullptr && (inDesc->flags & (AV_PIX_FMT_FLAG_ALPHA | AV_PIX_FMT_FLAG_PAL)) != 0;
        const AVPixelFormat target = alpha ? AV_PIX_FMT_YUVA420P : AV_PIX_FMT_YUV420P;
        sws_ = sws_getCachedContext(sws_, in->width, in->height, static_cast<AVPixelFormat>(in->format), in->width,
                                    in->height, target, SWS_BILINEAR, nullptr, nullptr, nullptr);
        if (sws_ == nullptr) throw std::runtime_error("no conversion for this pixel format");
        // The output is always limited range. From YUV the matrix stays as it was; from RGB (a PNG, say) it is
        // the one the renderer assumes for an unlabelled picture of this height.
        const AVPixFmtDescriptor* desc = av_pix_fmt_desc_get(static_cast<AVPixelFormat>(in->format));
        const bool rgb = desc != nullptr && (desc->flags & AV_PIX_FMT_FLAG_RGB) != 0;
        const bool fullIn = rgb || in->color_range == AVCOL_RANGE_JPEG ||
                            (desc != nullptr && std::string(desc->name).rfind("yuvj", 0) == 0);
        const bool bt709 = rgb ? in->height >= 720 : in->colorspace == AVCOL_SPC_BT709;
        const int* table = sws_getCoefficients(bt709 ? SWS_CS_ITU709 : SWS_CS_DEFAULT);
        sws_setColorspaceDetails(sws_, table, fullIn ? 1 : 0, table, 0, 0, 1 << 16, 1 << 16);
        std::shared_ptr<AVFrame> out = makeFrame();
        out->format = target;
        out->width = in->width;
        out->height = in->height;
        if (av_frame_get_buffer(out.get(), 0) < 0) throw std::runtime_error("out of memory");
        sws_scale(sws_, in->data, in->linesize, 0, in->height, out->data, out->linesize);
        av_frame_copy_props(out.get(), in.get());
        out->color_range = AVCOL_RANGE_MPEG;
        if (rgb) out->colorspace = bt709 ? AVCOL_SPC_BT709 : AVCOL_SPC_SMPTE170M;
        return out;
    }

    AVFormatContext* format_ = nullptr;
    AVStream* stream_ = nullptr;
    int streamIndex_ = -1;
    AVCodecContext* ctx_ = nullptr;
    AVBufferRef* hwDevice_ = nullptr;
    AVHWDeviceType hwType_ = AV_HWDEVICE_TYPE_NONE;
    AVPixelFormat hwPixFmt_ = AV_PIX_FMT_NONE;
    AVPacket* packet_ = nullptr;
    AVFrame* frame_ = nullptr;
    SwsContext* sws_ = nullptr;
    StreamInfo info_;
    std::string description_;
    std::int64_t startPts_ = 0;
    std::int64_t frameDurationNs_ = 0;
    std::int64_t lastPts_ = AV_NOPTS_VALUE;
    bool inputEnded_ = false;
};

// A picture file as a video: decoded once, then the same planes come back as frames at the stream's frame
// rate from wherever it was sought to, for as long as kStillDurationNs.
class StillDecoder final : public VideoDecoder {
public:
    explicit StillDecoder(const std::string& path)
    {
        DecoderOptions software;
        software.hardware = "none";
        software.threads = 1;
        FfmpegVideoDecoder decoder(path, software);
        picture_ = decoder.next(INT64_MIN);
        if (picture_ == nullptr || !picture_->holder) throw std::runtime_error(path + " has no picture");
        info_ = decoder.info();
        info_.frameRate = 30.0;
        info_.durationNs = kStillDurationNs;
        description_ = info_.codec + " (still picture)";
    }

    const StreamInfo& info() const override { return info_; }
    std::string describe() const override { return description_; }

    void seek(std::int64_t ptsNs) override { nextPts_ = frameStart(ptsNs); }

    std::shared_ptr<DecodedFrame> next(std::int64_t keepFromNs) override
    {
        // Frames before keepFromNs would only be skipped: start at the one that holds it.
        if (keepFromNs > nextPts_) nextPts_ = frameStart(keepFromNs);
        if (nextPts_ >= kStillDurationNs) return nullptr;
        auto f = std::make_shared<DecodedFrame>(*picture_);
        f->ptsNs = nextPts_;
        f->durationNs = kFrameNs;
        nextPts_ += kFrameNs;
        return f;
    }

private:
    static constexpr std::int64_t kFrameNs = 1'000'000'000 / 30;
    static std::int64_t frameStart(std::int64_t t) { return t <= 0 ? 0 : t / kFrameNs * kFrameNs; }

    std::shared_ptr<DecodedFrame> picture_;
    StreamInfo info_;
    std::string description_;
    std::int64_t nextPts_ = 0;
};

// An animated picture (GIF): every frame decoded once, then played over and over from wherever it was sought
// to, for as long as kStillDurationNs. Frame n of loop k comes at k × the loop's length + its own time.
class AnimatedDecoder final : public VideoDecoder {
public:
    explicit AnimatedDecoder(const std::string& path)
    {
        DecoderOptions software;
        software.hardware = "none";
        software.threads = 1;
        FfmpegVideoDecoder decoder(path, software);
        std::size_t bytes = 0;
        while (auto f = decoder.next(INT64_MIN)) {
            if (!f->holder) continue;
            bytes += static_cast<std::size_t>(f->strides[0]) * static_cast<std::size_t>(f->height) * 2;
            if (!frames_.empty() && f->ptsNs <= frames_.back()->ptsNs) continue; // a repeated time
            frames_.push_back(std::move(f));
            if (frames_.size() >= kMaxFrames || bytes > kMaxBytes) break; // a very long one stops early, still looping
        }
        if (frames_.empty()) throw std::runtime_error(path + " has no picture");
        const std::int64_t first = frames_.front()->ptsNs;
        for (auto& f : frames_) {
            auto copy = std::make_shared<DecodedFrame>(*f);
            copy->ptsNs -= first;
            f = std::move(copy);
        }
        for (std::size_t i = 0; i + 1 < frames_.size(); ++i) frames_[i]->durationNs = frames_[i + 1]->ptsNs - frames_[i]->ptsNs;
        // The last frame lasts as long as the one before it (a GIF's last delay is not in its timestamps).
        frames_.back()->durationNs = frames_.size() > 1 ? frames_[frames_.size() - 2]->durationNs : 100'000'000;
        if (frames_.back()->durationNs <= 0) frames_.back()->durationNs = 100'000'000;
        loopNs_ = frames_.back()->ptsNs + frames_.back()->durationNs;
        info_ = decoder.info();
        info_.durationNs = kStillDurationNs;
        info_.frameRate = static_cast<double>(frames_.size()) * 1e9 / static_cast<double>(loopNs_);
        description_ = info_.codec + " (animated picture, " + std::to_string(frames_.size()) + " frames)";
    }

    const StreamInfo& info() const override { return info_; }
    std::string describe() const override { return description_; }

    void seek(std::int64_t ptsNs) override { position(ptsNs); }

    std::shared_ptr<DecodedFrame> next(std::int64_t keepFromNs) override
    {
        if (keepFromNs > loop_ * loopNs_ + frames_[index_]->ptsNs + frames_[index_]->durationNs) position(keepFromNs);
        const std::int64_t at = loop_ * loopNs_ + frames_[index_]->ptsNs;
        if (at >= kStillDurationNs) return nullptr;
        auto f = std::make_shared<DecodedFrame>(*frames_[index_]);
        f->ptsNs = at;
        if (++index_ == frames_.size()) {
            index_ = 0;
            ++loop_;
        }
        return f;
    }

private:
    static constexpr std::size_t kMaxFrames = 2000;
    static constexpr std::size_t kMaxBytes = 512u << 20;

    // The frame showing at `t`.
    void position(std::int64_t t)
    {
        t = std::max<std::int64_t>(t, 0);
        loop_ = t / loopNs_;
        const std::int64_t in = t % loopNs_;
        index_ = 0;
        while (index_ + 1 < frames_.size() && frames_[index_ + 1]->ptsNs <= in) ++index_;
    }

    std::vector<std::shared_ptr<DecodedFrame>> frames_;
    StreamInfo info_;
    std::string description_;
    std::int64_t loopNs_ = 1;
    std::int64_t loop_ = 0;
    std::size_t index_ = 0;
};

} // namespace

std::unique_ptr<VideoDecoder> VideoDecoder::open(const std::string& path, const DecoderOptions& options)
{
    if (isStillImage(path)) return std::make_unique<StillDecoder>(path);
    if (isAnimatedPicture(path)) return std::make_unique<AnimatedDecoder>(path);
    return std::make_unique<FfmpegVideoDecoder>(path, options);
}

} // namespace awesomecam::media
