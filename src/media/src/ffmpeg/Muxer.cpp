// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
#include "Muxer.hpp"

extern "C" {
#include <libavutil/dict.h>
#include <libavutil/mem.h>
}

#include <new>
#include <stdexcept>
#include <string>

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

Muxer::Muxer(const std::string& path, const RecordingOptions& options) : path_(path), crashSafe_(options.crashSafe)
{
    check(avformat_alloc_output_context2(&format_, nullptr, nullptr, path.c_str()), "output format");
    // Chapters go in before the header: Matroska writes them there, MP4 as a chapter track in the index.
    for (const Chapter& c : options.chapters) {
        if (c.endNs <= c.startNs) continue;
        auto* chapter = static_cast<AVChapter*>(av_mallocz(sizeof(AVChapter)));
        if (chapter == nullptr) throw std::bad_alloc();
        chapter->id = static_cast<decltype(chapter->id)>(format_->nb_chapters) + 1;
        chapter->time_base = AVRational{1, 1000};
        chapter->start = c.startNs / 1'000'000;
        chapter->end = c.endNs / 1'000'000;
        av_dict_set(&chapter->metadata, "title", c.title.c_str(), 0);
        int count = static_cast<int>(format_->nb_chapters);
        av_dynarray_add(&format_->chapters, &count, chapter);
        if (count != static_cast<int>(format_->nb_chapters) + 1) {
            av_dict_free(&chapter->metadata);
            av_free(chapter);
            throw std::bad_alloc();
        }
        format_->nb_chapters = static_cast<unsigned>(count);
    }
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
    // Crash safety: whatever is on disk when the app dies must play. Matroska closes a cluster every
    // second and each closed cluster goes straight to the file; MP4 is written as one-second fragments
    // (with one-second keyframes) instead of one index at the end. A crash loses about a second.
    AVDictionary* options = nullptr;
    const std::string name = format_->oformat->name;
    if (!crashSafe_) {
        if (name == "mp4" || name == "mov") av_dict_set(&options, "movflags", "faststart", 0);
    } else if (name == "matroska" || name == "webm") {
        av_dict_set(&options, "cluster_time_limit", "1000", 0);
    } else if (name == "mp4" || name == "mov") {
        av_dict_set(&options, "movflags", "frag_keyframe+empty_moov+default_base_moof", 0);
    }
    format_->flags |= AVFMT_FLAG_FLUSH_PACKETS;
    format_->flush_packets = 1;
    const int rc = avformat_write_header(format_, &options);
    av_dict_free(&options);
    check(rc, "write header");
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
