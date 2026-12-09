// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
// Crash safety of recordings: what is on disk while a recording is still being written (which is what a
// killed app leaves) must play, and repairRecording() must turn it into a closed file. FFmpeg builds only.
#include "../../src/media/src/ffmpeg/Muxer.hpp"
#include "canawesome/media/Repair.hpp"
#include "canawesome/recorder/Session.hpp"

#include <catch2/catch_test_macros.hpp>

extern "C" {
#include <libavcodec/avcodec.h>
}

#include <filesystem>
#include <fstream>
#include <string>

using namespace canawesome::media;
namespace fs = std::filesystem;

namespace {

// Writes `seconds` of tiny 30 fps MPEG-4 video (a keyframe each second) through the recorder's muxer,
// copies the file as it stands before the muxer closes it, then closes it.
void writeAndSnapshot(const fs::path& path, const fs::path& snapshot, int seconds)
{
    const AVCodec* codec = avcodec_find_encoder(AV_CODEC_ID_MPEG4);
    REQUIRE(codec != nullptr);
    AVCodecContext* ctx = avcodec_alloc_context3(codec);
    ctx->width = 64;
    ctx->height = 64;
    ctx->pix_fmt = AV_PIX_FMT_YUV420P;
    ctx->time_base = {1, 30};
    ctx->framerate = {30, 1};
    ctx->gop_size = 30;
    ctx->max_b_frames = 0;

    auto muxer = std::make_unique<Muxer>(path.string());
    if (muxer->needsGlobalHeader()) ctx->flags |= AV_CODEC_FLAG_GLOBAL_HEADER;
    REQUIRE(avcodec_open2(ctx, codec, nullptr) == 0);
    AVStream* stream = muxer->addStream(ctx, "Screen");
    muxer->start();

    AVFrame* frame = av_frame_alloc();
    frame->format = ctx->pix_fmt;
    frame->width = ctx->width;
    frame->height = ctx->height;
    REQUIRE(av_frame_get_buffer(frame, 0) == 0);
    AVPacket* pkt = av_packet_alloc();
    for (int i = 0; i < seconds * 30; ++i) {
        REQUIRE(av_frame_make_writable(frame) == 0);
        for (int y = 0; y < 64; ++y) {
            for (int x = 0; x < 64; ++x) frame->data[0][y * frame->linesize[0] + x] = static_cast<std::uint8_t>(x + y + i * 3);
        }
        for (int p = 1; p < 3; ++p) {
            for (int y = 0; y < 32; ++y) {
                for (int x = 0; x < 32; ++x) frame->data[p][y * frame->linesize[p] + x] = 128;
            }
        }
        frame->pts = i;
        REQUIRE(avcodec_send_frame(ctx, frame) == 0);
        while (avcodec_receive_packet(ctx, pkt) == 0) muxer->write(pkt, ctx->time_base, stream);
    }
    // What a crash would leave: everything written so far, without the trailer.
    fs::copy_file(path, snapshot, fs::copy_options::overwrite_existing);
    avcodec_send_frame(ctx, nullptr);
    while (avcodec_receive_packet(ctx, pkt) == 0) muxer->write(pkt, ctx->time_base, stream);
    muxer->finish();
    av_packet_free(&pkt);
    av_frame_free(&frame);
    avcodec_free_context(&ctx);
}

} // namespace

TEST_CASE("a recording cut off mid-write keeps all but its last second")
{
    const fs::path dir = fs::temp_directory_path() / "canawesome-repair-test";
    fs::create_directories(dir);
    for (const char* ext : {".mkv", ".mp4"}) {
        DYNAMIC_SECTION("container " << ext)
        {
            const fs::path file = dir / (std::string("rec") + ext);
            const fs::path cut = dir / (std::string("cut") + ext);
            const fs::path fixed = dir / (std::string("fixed") + ext);
            writeAndSnapshot(file, cut, 6);

            const RepairReport r = repairRecording(cut.string(), fixed.string());
            REQUIRE(r.tracks.size() == 1);
            CHECK(r.tracks[0].kind == "video");
            // MP4 does not carry track names through FFmpeg's fragmented writer; Matroska does.
            if (std::string(ext) == ".mkv") CHECK(r.tracks[0].title == "Screen");
            // At most about a second (one cluster or fragment) is lost.
            CHECK(r.tracks[0].seconds >= 4.9);
            if (std::string(ext) == ".mkv") CHECK_FALSE(r.wasFinished);

            // The repaired file is closed: it has its length.
            const RepairReport again = repairRecording(fixed.string(), (dir / (std::string("again") + ext)).string());
            CHECK(again.wasFinished);
            CHECK(again.tracks[0].seconds == r.tracks[0].seconds);

            // The complete file holds all six seconds.
            const RepairReport whole = repairRecording(file.string(), (dir / (std::string("whole") + ext)).string());
            CHECK(whole.wasFinished);
            CHECK(whole.tracks[0].seconds >= 5.99);
        }
    }
}

TEST_CASE("repair refuses a file that is not a recording")
{
    const fs::path dir = fs::temp_directory_path() / "canawesome-repair-test";
    fs::create_directories(dir);
    const fs::path junk = dir / "junk.mkv";
    std::ofstream(junk, std::ios::binary) << "not a video";
    CHECK_THROWS(repairRecording(junk.string(), (dir / "junk-out.mkv").string()));
}

TEST_CASE("the recorder finds a recording a crash left open and repairs it in place")
{
    const fs::path dir = fs::temp_directory_path() / "canawesome-recover-test";
    fs::remove_all(dir);
    fs::create_directories(dir);
    const fs::path whole = dir / "whole.mkv";
    const fs::path rec = dir / "Recording.mkv";
    writeAndSnapshot(whole, rec, 4);
    std::ofstream(fs::path(rec.string() + ".recording")) << "recording started";
    std::ofstream(fs::path((dir / "gone.mkv").string() + ".recording")) << "recording started"; // no file

    const auto found = canawesome::recorder::findUnfinished(dir);
    REQUIRE(found.size() == 1);
    CHECK(found[0] == rec);
    CHECK_FALSE(fs::exists(dir / "gone.mkv.recording")); // a marker without a file is cleared

    canawesome::recorder::recoverUnfinished(rec);
    CHECK(canawesome::recorder::findUnfinished(dir).empty());
    CHECK(fs::exists(dir / "Recording.cut-off.mkv"));
    const RepairReport r = repairRecording(rec.string(), (dir / "check.mkv").string());
    CHECK(r.wasFinished);
    CHECK(r.tracks[0].seconds >= 2.9);
}
