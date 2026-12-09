// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
#include "canawesome/media/GifWriter.hpp"

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/frame.h>
}

#include <cstddef>
#include <cstring>
#include <stdexcept>
#include <string>

namespace canawesome::media {

namespace {

void check(int code, const char* what)
{
    if (code < 0) {
        char buf[AV_ERROR_MAX_STRING_SIZE]{};
        av_strerror(code, buf, sizeof(buf));
        throw std::runtime_error(std::string(what) + ": " + buf);
    }
}

class FfmpegGifWriter final : public GifWriter {
public:
    FfmpegGifWriter(const std::string& path, int width, int height, int fps) : width_(width), height_(height)
    {
        if (width <= 0 || height <= 0 || fps <= 0) throw std::runtime_error("a GIF needs a size and a frame rate");
        const AVCodec* codec = avcodec_find_encoder(AV_CODEC_ID_GIF);
        if (codec == nullptr) throw std::runtime_error("this FFmpeg has no GIF encoder");
        check(avformat_alloc_output_context2(&format_, nullptr, "gif", path.c_str()), "GIF output");
        codec_ = avcodec_alloc_context3(codec);
        if (codec_ == nullptr) throw std::runtime_error("out of memory");
        codec_->width = width;
        codec_->height = height;
        codec_->pix_fmt = AV_PIX_FMT_PAL8;
        codec_->time_base = AVRational{1, fps};
        codec_->framerate = AVRational{fps, 1};
        check(avcodec_open2(codec_, codec, nullptr), "GIF encoder");
        stream_ = avformat_new_stream(format_, nullptr);
        if (stream_ == nullptr) throw std::runtime_error("out of memory");
        check(avcodec_parameters_from_context(stream_->codecpar, codec_), "GIF stream");
        stream_->time_base = codec_->time_base;
        check(avio_open(&format_->pb, path.c_str(), AVIO_FLAG_WRITE), "cannot create the GIF file");
        check(avformat_write_header(format_, nullptr), "GIF header");
        frame_ = av_frame_alloc();
        packet_ = av_packet_alloc();
        if (frame_ == nullptr || packet_ == nullptr) throw std::runtime_error("out of memory");
        frame_->format = AV_PIX_FMT_PAL8;
        frame_->width = width;
        frame_->height = height;
        check(av_frame_get_buffer(frame_, 0), "GIF frame");
    }

    ~FfmpegGifWriter() override
    {
        try {
            finish();
        } catch (...) {
        }
        av_packet_free(&packet_);
        av_frame_free(&frame_);
        avcodec_free_context(&codec_);
        if (format_ != nullptr) {
            if (format_->pb != nullptr) avio_closep(&format_->pb);
            avformat_free_context(format_);
        }
    }

    void write(const std::uint8_t* bgra, int stride) override
    {
        if (finished_) throw std::logic_error("the GIF is finished");
        const Paletted p = quantize(bgra, width_, height_, stride);
        check(av_frame_make_writable(frame_), "GIF frame");
        for (int y = 0; y < height_; ++y)
            std::memcpy(frame_->data[0] + static_cast<std::ptrdiff_t>(y) * frame_->linesize[0],
                        p.indices.data() + static_cast<std::ptrdiff_t>(y) * width_, static_cast<std::size_t>(width_));
        std::memcpy(frame_->data[1], p.palette.data(), sizeof(std::uint32_t) * 256);
        frame_->pts = next_++;
        check(avcodec_send_frame(codec_, frame_), "GIF encode");
        drain();
    }

    void finish() override
    {
        if (finished_) return;
        finished_ = true;
        check(avcodec_send_frame(codec_, nullptr), "GIF encode");
        drain();
        check(av_write_trailer(format_), "GIF trailer");
        avio_closep(&format_->pb);
    }

private:
    void drain()
    {
        for (;;) {
            const int r = avcodec_receive_packet(codec_, packet_);
            if (r == AVERROR(EAGAIN) || r == AVERROR_EOF) return;
            check(r, "GIF encode");
            if (packet_->duration <= 0) packet_->duration = 1;
            packet_->stream_index = stream_->index;
            av_packet_rescale_ts(packet_, codec_->time_base, stream_->time_base);
            check(av_interleaved_write_frame(format_, packet_), "GIF write");
        }
    }

    int width_;
    int height_;
    AVFormatContext* format_ = nullptr;
    AVCodecContext* codec_ = nullptr;
    AVStream* stream_ = nullptr;
    AVFrame* frame_ = nullptr;
    AVPacket* packet_ = nullptr;
    std::int64_t next_ = 0;
    bool finished_ = false;
};

} // namespace

std::unique_ptr<GifWriter> GifWriter::open(const std::string& path, int width, int height, int fps)
{
    return std::make_unique<FfmpegGifWriter>(path, width, height, fps);
}

} // namespace canawesome::media
