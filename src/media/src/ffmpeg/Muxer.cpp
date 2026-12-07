// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
#include "Muxer.hpp"

extern "C" {
#include <libavutil/dict.h>
#include <libavutil/mem.h>
}

#include <algorithm>
#include <map>
#include <new>
#include <stdexcept>
#include <string>

namespace awesomecam::media {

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

Muxer::Muxer(const std::string& path, const RecordingOptions& options)
    : path_(path), crashSafe_(options.crashSafe), replaySeconds_(options.replaySeconds)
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
    for (Kept& k : kept_) av_packet_free(&k.packet);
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
    if (replaySeconds_ > 0) { // nothing goes to the file; packets are kept in memory
        started_ = true;
        return;
    }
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
    if (replaySeconds_ > 0) {
        if (packet->pts == AV_NOPTS_VALUE) {
            av_packet_unref(packet);
            return;
        }
        Kept k;
        k.packet = av_packet_alloc();
        if (k.packet == nullptr) throw std::bad_alloc();
        av_packet_move_ref(k.packet, packet);
        k.ns = av_rescale_q(k.packet->pts, stream->time_base, AVRational{1, 1'000'000'000});
        newestNs_ = std::max(newestNs_, k.ns);
        kept_.push_back(k);
        prune();
        return;
    }
    av_interleaved_write_frame(format_, packet);
}

void Muxer::prune()
{
    // Two seconds more than asked: the screen has a keyframe every second, so the span always starts on one.
    const auto keepNs = static_cast<std::int64_t>((replaySeconds_ + 2.0) * 1e9);
    while (!kept_.empty() && kept_.front().ns < newestNs_ - keepNs) {
        av_packet_free(&kept_.front().packet);
        kept_.pop_front();
    }
}

double Muxer::saveReplay(const std::string& path)
{
    if (replaySeconds_ <= 0) throw std::logic_error("not a replay recording");
    // Copy the packets out (references, not data) and write the file without holding up the encoders.
    std::vector<Kept> packets;
    std::int64_t newest = 0;
    {
        std::lock_guard lock(mutex_);
        if (!started_) throw std::runtime_error("the replay has not started");
        packets.reserve(kept_.size());
        for (const Kept& k : kept_) {
            Kept c{av_packet_clone(k.packet), k.ns};
            if (c.packet == nullptr) {
                for (Kept& p : packets) av_packet_free(&p.packet);
                throw std::bad_alloc();
            }
            packets.push_back(c);
        }
        newest = newestNs_;
    }
    struct Free {
        std::vector<Kept>& p;
        ~Free()
        {
            for (Kept& k : p) av_packet_free(&k.packet);
        }
    } freeAll{packets};

    // The span starts at the first video stream's (the screen's) last keyframe at or before the cut, so it is
    // never shorter than asked once that much is kept, or at its earliest keyframe until then. A still
    // screen sends few frames, and its keyframes can be further apart than a second.
    const auto cut = newest - static_cast<std::int64_t>(replaySeconds_ * 1e9);
    int screen = -1;
    for (unsigned i = 0; i < format_->nb_streams; ++i) {
        if (format_->streams[i]->codecpar->codec_type == AVMEDIA_TYPE_VIDEO) {
            screen = static_cast<int>(i);
            break;
        }
    }
    std::int64_t startNs = -1;
    std::int64_t firstKey = -1;
    for (const Kept& k : packets) {
        if (screen >= 0 && k.packet->stream_index != screen) continue;
        if (screen >= 0 && (k.packet->flags & AV_PKT_FLAG_KEY) == 0) continue;
        if (firstKey < 0 || k.ns < firstKey) firstKey = k.ns;
        if (k.ns <= cut && k.ns > startNs) startNs = k.ns;
    }
    if (startNs < 0) startNs = firstKey;
    if (startNs < 0) throw std::runtime_error("nothing recorded yet");

    AVFormatContext* out = nullptr;
    check(avformat_alloc_output_context2(&out, nullptr, nullptr, path.c_str()), "output format");
    struct Close {
        AVFormatContext* f;
        ~Close()
        {
            if (f->pb != nullptr) avio_closep(&f->pb);
            avformat_free_context(f);
        }
    } close{out};
    for (unsigned i = 0; i < format_->nb_streams; ++i) {
        const AVStream* from = format_->streams[i];
        AVStream* to = avformat_new_stream(out, nullptr);
        if (to == nullptr) throw std::bad_alloc();
        check(avcodec_parameters_copy(to->codecpar, from->codecpar), "stream parameters");
        to->codecpar->codec_tag = 0;
        to->time_base = from->time_base;
        av_dict_copy(&to->metadata, from->metadata, 0);
    }
    check(avio_open(&out->pb, path.c_str(), AVIO_FLAG_WRITE), "open output");
    check(avformat_write_header(out, nullptr), "write header");
    // Every video stream starts at its own keyframe (the webcam's need not line up with the screen's).
    std::map<int, bool> keyed;
    std::int64_t lastNs = startNs;
    for (Kept& k : packets) {
        if (k.ns < startNs) continue;
        const int index = k.packet->stream_index;
        const AVStream* from = format_->streams[index];
        if (from->codecpar->codec_type == AVMEDIA_TYPE_VIDEO && !keyed[index]) {
            if ((k.packet->flags & AV_PKT_FLAG_KEY) == 0) continue;
            keyed[index] = true;
        }
        lastNs = std::max(lastNs, k.ns);
        const std::int64_t shift = av_rescale_q(startNs, AVRational{1, 1'000'000'000}, from->time_base);
        k.packet->pts -= shift;
        if (k.packet->dts != AV_NOPTS_VALUE) k.packet->dts -= shift;
        av_packet_rescale_ts(k.packet, from->time_base, out->streams[index]->time_base);
        check(av_interleaved_write_frame(out, k.packet), "write packet");
    }
    check(av_write_trailer(out), "write trailer");
    return static_cast<double>(lastNs - startNs) / 1e9;
}

void Muxer::finish()
{
    std::lock_guard lock(mutex_);
    if (!started_ || finished_) return;
    finished_ = true;
    if (replaySeconds_ > 0) return; // no file
    av_write_trailer(format_);
    avio_closep(&format_->pb);
}

} // namespace awesomecam::media
