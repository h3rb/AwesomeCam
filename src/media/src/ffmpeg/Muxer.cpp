// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
#include "Muxer.hpp"

extern "C" {
#include <libavutil/dict.h>
}

#include <stdexcept>

namespace camawesome::media {

namespace {

void check(int code, const char* what)
{
    if (code < 0) {
        char buf[AV_ERROR_MAX_STRING_SIZE]{};
        av_strerror(code, buf, sizeof(buf));
        throw std::runtime_error(std::string(what) + ": " + buf);
    }
}

} // namespace

Muxer::Muxer(const std::string& path) : path_(path)
{
    check(avformat_alloc_output_context2(&format_, nullptr, nullptr, path.c_str()), "output format");
}

Muxer::~Muxer()
{
    try {
        finish();
    } catch (...) {
    }
    if (format_ != nullptr) {
        avformat_free_context(format_);
    }
}

bool Muxer::needsGlobalHeader() const
{
    return (format_->oformat->flags & AVFMT_GLOBALHEADER) != 0;
}

AVStream* Muxer::addStream(const AVCodecContext* codec, const std::string& title)
{
    std::lock_guard lock(mutex_);
    if (started_) throw std::logic_error("add every track before the recording starts");
    AVStream* s = avformat_new_stream(format_, nullptr);
    check(avcodec_parameters_from_context(s->codecpar, codec), "stream parameters");
    s->time_base = codec->time_base;
    if (!title.empty()) av_dict_set(&s->metadata, "title", title.c_str(), 0);
    return s;
}

void Muxer::start()
{
    std::lock_guard lock(mutex_);
    if (started_) return;
    check(avio_open(&format_->pb, path_.c_str(), AVIO_FLAG_WRITE), "open output");
    check(avformat_write_header(format_, nullptr), "write header");
    started_ = true;
}

void Muxer::write(AVPacket* packet, AVRational codecTimeBase, AVStream* stream)
{
    av_packet_rescale_ts(packet, codecTimeBase, stream->time_base);
    packet->stream_index = stream->index;
    std::lock_guard lock(mutex_);
    if (!started_ || finished_) {
        av_packet_unref(packet);
        return;
    }
    av_interleaved_write_frame(format_, packet);
}

void Muxer::finish()
{
    std::lock_guard lock(mutex_);
    if (!started_ || finished_) return;
    finished_ = true;
    av_write_trailer(format_);
    avio_closep(&format_->pb);
}

} // namespace camawesome::media
