// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
#include "canawesome/media/GifWriter.hpp"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cstdint>
#include <cstdlib>
#include <vector>

using canawesome::media::quantize;

namespace {

// BGRA, 4 bytes a pixel.
std::vector<std::uint8_t> picture(int w, int h, auto colourAt)
{
    std::vector<std::uint8_t> out(static_cast<std::size_t>(w) * static_cast<std::size_t>(h) * 4);
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) {
            const std::uint32_t c = colourAt(x, y);
            std::uint8_t* p = out.data() + (static_cast<std::size_t>(y) * static_cast<std::size_t>(w) + static_cast<std::size_t>(x)) * 4;
            p[0] = static_cast<std::uint8_t>(c);
            p[1] = static_cast<std::uint8_t>(c >> 8);
            p[2] = static_cast<std::uint8_t>(c >> 16);
            p[3] = 255;
        }
    return out;
}

} // namespace

TEST_CASE("a picture of few colours keeps every one exactly", "[media][gif]")
{
    const std::uint32_t colours[] = {0x123456, 0xFEDCBA, 0x000000, 0xFFFFFF};
    const auto bgra = picture(40, 30, [&](int x, int y) { return colours[(x / 10 + y / 10) % 4]; });
    const auto p = quantize(bgra.data(), 40, 30, 40 * 4);
    REQUIRE(p.colours == 4);
    for (int y = 0; y < 30; ++y)
        for (int x = 0; x < 40; ++x)
            REQUIRE((p.palette[p.indices[static_cast<std::size_t>(y * 40 + x)]] & 0xFFFFFF) == colours[(x / 10 + y / 10) % 4]);
}

TEST_CASE("a picture of many colours keeps 256, each pixel close to its own", "[media][gif]")
{
    // A smooth gradient: 64 x 64 x 4 shades, far more than 256 colours.
    const auto bgra = picture(256, 64, [](int x, int y) { return static_cast<std::uint32_t>((x << 16) | ((y * 4) << 8) | (x ^ y)); });
    const auto p = quantize(bgra.data(), 256, 64, 256 * 4);
    REQUIRE(p.colours == 256);
    int worst = 0;
    for (int y = 0; y < 64; ++y)
        for (int x = 0; x < 256; ++x) {
            const std::uint32_t got = p.palette[p.indices[static_cast<std::size_t>(y * 256 + x)]];
            const std::uint8_t* want = bgra.data() + (static_cast<std::size_t>(y) * 256 + static_cast<std::size_t>(x)) * 4;
            worst = std::max(worst, std::abs(static_cast<int>((got >> 16) & 0xFF) - want[2]));
            worst = std::max(worst, std::abs(static_cast<int>((got >> 8) & 0xFF) - want[1]));
        }
    CHECK(worst <= 24); // red and green land near their own value
}
