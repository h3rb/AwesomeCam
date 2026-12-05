// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
// A picture file opens as a long video that shows that picture: what lets PNG and JPEG files sit on the
// timeline like any clip. FFmpeg builds only.
#include "camawesome/media/VideoDecoder.hpp"

#include <catch2/catch_test_macros.hpp>

#include <cstdint>
#include <filesystem>
#include <fstream>
#include <vector>

using namespace camawesome::media;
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
    const fs::path path = fs::temp_directory_path() / "camawesome-still-test.bmp";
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
