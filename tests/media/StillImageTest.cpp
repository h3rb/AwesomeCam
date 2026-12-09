// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
// A picture file opens as a long video that shows that picture: what lets PNG and JPEG files sit on the
// timeline like any clip. FFmpeg builds only.
#include "canawesome/media/VideoDecoder.hpp"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <vector>

using namespace canawesome::media;
namespace fs = std::filesystem;

namespace {

void put32(std::vector<std::uint8_t>& b, std::uint32_t v)
{
    for (int i = 0; i < 4; ++i) b.push_back(static_cast<std::uint8_t>(v >> (8 * i)));
}

// A 24-bit BMP, w×h, left half white and right half black.
void writeBmp(const fs::path& path, int w, int h)
{
    const int row = (w * 3 + 3) / 4 * 4;
    std::vector<std::uint8_t> b = {'B', 'M'};
    put32(b, static_cast<std::uint32_t>(54 + row * h));
    put32(b, 0);
    put32(b, 54);
    put32(b, 40);
    put32(b, static_cast<std::uint32_t>(w));
    put32(b, static_cast<std::uint32_t>(h));
    b.push_back(1), b.push_back(0), b.push_back(24), b.push_back(0);
    for (int i = 0; i < 6; ++i) put32(b, 0);
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            const std::uint8_t v = x < w / 2 ? 255 : 0;
            b.insert(b.end(), {v, v, v});
        }
        b.resize(b.size() + static_cast<std::size_t>(row - w * 3), 0);
    }
    std::ofstream(path, std::ios::binary).write(reinterpret_cast<const char*>(b.data()), static_cast<std::streamsize>(b.size()));
}

// A two-frame animated GIF, w by h, 0.1 s a frame, looping: frame 1 red on the left half and see-through on the
// right; frame 2 all blue. LZW is written without compression: a clear code before every two pixels keeps
// the codes 3 bits wide.
void writeGif(const fs::path& path, int w, int h)
{
    std::vector<std::uint8_t> b = {'G', 'I', 'F', '8', '9', 'a'};
    const auto put16 = [&b](int v) { b.push_back(static_cast<std::uint8_t>(v & 0xff)), b.push_back(static_cast<std::uint8_t>(v >> 8)); };
    put16(w);
    put16(h);
    b.insert(b.end(), {0x81, 0, 0});                                   // a 4-colour global table
    b.insert(b.end(), {0, 0, 0, 255, 0, 0, 0, 0, 255, 0, 255, 0});     // black, red, blue, green
    b.insert(b.end(), {0x21, 0xFF, 11, 'N', 'E', 'T', 'S', 'C', 'A', 'P', 'E', '2', '.', '0', 3, 1, 0, 0, 0});
    for (int frame = 0; frame < 2; ++frame) {
        b.insert(b.end(), {0x21, 0xF9, 4, 0x09, 10, 0, 0, 0});           // restore to background, 10 cs, index 0 see-through
        b.push_back(0x2C);
        put16(0);
        put16(0);
        put16(w);
        put16(h);
        b.push_back(0);
        b.push_back(2); // minimum code size
        std::vector<std::uint8_t> data;
        std::uint32_t acc = 0;
        int bits = 0;
        const auto code = [&](int c) {
            acc |= static_cast<std::uint32_t>(c) << bits;
            bits += 3;
            while (bits >= 8) {
                data.push_back(static_cast<std::uint8_t>(acc & 0xff));
                acc >>= 8;
                bits -= 8;
            }
        };
        int n = 0;
        for (int y = 0; y < h; ++y) {
            for (int x = 0; x < w; ++x) {
                if (n++ % 2 == 0) code(4); // clear
                code(frame == 0 ? (x < w / 2 ? 1 : 0) : 2);
            }
        }
        code(5); // end
        if (bits > 0) data.push_back(static_cast<std::uint8_t>(acc & 0xff));
        for (std::size_t i = 0; i < data.size(); i += 255) {
            const std::size_t len = std::min<std::size_t>(255, data.size() - i);
            b.push_back(static_cast<std::uint8_t>(len));
            b.insert(b.end(), data.begin() + static_cast<std::ptrdiff_t>(i), data.begin() + static_cast<std::ptrdiff_t>(i + len));
        }
        b.push_back(0);
    }
    b.push_back(0x3B);
    std::ofstream(path, std::ios::binary).write(reinterpret_cast<const char*>(b.data()), static_cast<std::streamsize>(b.size()));
}

} // namespace

TEST_CASE("picture files are known by their extension", "[media][still]")
{
    CHECK(isStillImage("C:/shots/Logo.PNG"));
    CHECK(isStillImage("title.jpeg"));
    CHECK(isStillImage("a.b/c.webp"));
    CHECK_FALSE(isStillImage("talk.mp4"));
    CHECK_FALSE(isStillImage("png"));
    CHECK_FALSE(isStillImage("movie.gif")); // may be animated: decoded as video
}

TEST_CASE("a picture decodes as a day-long video of itself, from wherever it is sought", "[media][still]")
{
    const fs::path path = fs::temp_directory_path() / "canawesome-still-test.bmp";
    writeBmp(path, 64, 48);
    {
        auto decoder = VideoDecoder::open(path.string());
        CHECK(decoder->info().width == 64);
        CHECK(decoder->info().height == 48);
        CHECK(decoder->info().durationNs == kStillDurationNs);

        decoder->seek(10'000'000'000);
        auto f = decoder->next();
        REQUIRE(f != nullptr);
        REQUIRE(f->holder);
        CHECK(f->ptsNs <= 10'000'000'000);
        CHECK(f->ptsNs + f->durationNs > 10'000'000'000);
        auto g = decoder->next();
        REQUIRE(g != nullptr);
        CHECK(g->ptsNs == f->ptsNs + f->durationNs);

        // Skipping ahead lands on the frame that holds the time asked for.
        auto h = decoder->next(60'000'000'000);
        REQUIRE(h != nullptr);
        CHECK(h->ptsNs <= 60'000'000'000);
        CHECK(h->ptsNs + h->durationNs > 60'000'000'000);

        // RGB comes out as limited-range YUV: white near 235, black near 16.
        REQUIRE(h->layout == PlaneLayout::Yuv420p);
        CHECK_FALSE(h->fullRange);
        const std::uint8_t* y = h->planes[0] + 20 * h->strides[0];
        CHECK(y[4] >= 230);
        CHECK(y[4] <= 240);
        CHECK(y[60] >= 12);
        CHECK(y[60] <= 20);

        decoder->seek(kStillDurationNs + 1'000'000'000);
        CHECK(decoder->next() == nullptr);
    }
    fs::remove(path);
}

TEST_CASE("an animated GIF plays its frames over and over, see-through where it is", "[media][still]")
{
    CHECK(isAnimatedPicture("C:/clips/Spinner.GIF"));
    CHECK_FALSE(isAnimatedPicture("logo.png"));
    const fs::path path = fs::temp_directory_path() / "canawesome-animated-test.gif";
    writeGif(path, 16, 8);
    {
        auto decoder = VideoDecoder::open(path.string());
        CHECK(decoder->info().width == 16);
        CHECK(decoder->info().durationNs == kStillDurationNs);
        const auto alphaAt = [](const DecodedFrame& f, int x, int y) { return f.planes[3][static_cast<std::ptrdiff_t>(y) * f.strides[3] + x]; };

        // Frame 1: the left half solid, the right half see-through.
        decoder->seek(50'000'000);
        auto first = decoder->next();
        REQUIRE(first != nullptr);
        REQUIRE(first->layout == PlaneLayout::Yuva420p);
        CHECK(first->ptsNs == 0);
        CHECK(alphaAt(*first, 2, 4) > 200);
        CHECK(alphaAt(*first, 13, 4) < 50);
        // Frame 2, all solid, then frame 1 again a loop (0.2 s) later.
        auto second = decoder->next();
        REQUIRE(second != nullptr);
        CHECK(second->ptsNs == 100'000'000);
        CHECK(alphaAt(*second, 13, 4) > 200);
        auto again = decoder->next();
        REQUIRE(again != nullptr);
        CHECK(again->ptsNs == 200'000'000);
        CHECK(alphaAt(*again, 13, 4) < 50);

        // Far on, the frame there: 10.15 s is in the second frame of loop 50.
        decoder->seek(10'150'000'000);
        auto later = decoder->next();
        REQUIRE(later != nullptr);
        CHECK(later->ptsNs == 10'100'000'000);
    }
    fs::remove(path);
}
