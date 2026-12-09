// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
// The Linux webcam's pixel conversion and mode choice, without a camera.
#include "CameraConvert.hpp"

#include <catch2/catch_test_macros.hpp>

#include <cstdio>
#include <cstdlib>
#include <vector>

#include <jpeglib.h>

using namespace awesomecam::capture::linux_detail;

namespace {

bool near(int a, int b, int tolerance) { return std::abs(a - b) <= tolerance; }

// A BGRX pixel of the converted picture.
struct Bgr {
    int b, g, r;
};
Bgr at(const std::vector<std::uint8_t>& img, int width, int x, int y)
{
    const auto* p = img.data() + (static_cast<std::size_t>(y) * width + x) * 4;
    return {p[0], p[1], p[2]};
}

// BT.601 limited range for a full-range colour, as a camera would send it.
void rgbToYuv(int r, int g, int b, int& y, int& u, int& v)
{
    y = ((66 * r + 129 * g + 25 * b + 128) >> 8) + 16;
    u = ((-38 * r - 74 * g + 112 * b + 128) >> 8) + 128;
    v = ((112 * r - 94 * g - 18 * b + 128) >> 8) + 128;
}

std::vector<std::uint8_t> encodeJpeg(const std::vector<std::uint8_t>& bgrx, int width, int height)
{
    jpeg_compress_struct info;
    jpeg_error_mgr err;
    info.err = jpeg_std_error(&err);
    jpeg_create_compress(&info);
    unsigned char* out = nullptr;
    unsigned long size = 0;
    jpeg_mem_dest(&info, &out, &size);
    info.image_width = static_cast<JDIMENSION>(width);
    info.image_height = static_cast<JDIMENSION>(height);
    info.input_components = 4;
    info.in_color_space = JCS_EXT_BGRX;
    jpeg_set_defaults(&info);
    jpeg_set_quality(&info, 95, TRUE);
    jpeg_start_compress(&info, TRUE);
    while (info.next_scanline < info.image_height) {
        auto* row = const_cast<JSAMPROW>(bgrx.data() + static_cast<std::size_t>(info.next_scanline) * width * 4);
        jpeg_write_scanlines(&info, &row, 1);
    }
    jpeg_finish_compress(&info);
    jpeg_destroy_compress(&info);
    std::vector<std::uint8_t> bytes(out, out + size);
    std::free(out);
    return bytes;
}

} // namespace

TEST_CASE("YUYV and UYVY convert to BGRX")
{
    const int w = 4, h = 2;
    // Left pair red, right pair blue; second row white then black.
    const int colours[2][2][3] = {{{255, 0, 0}, {0, 0, 255}}, {{255, 255, 255}, {0, 0, 0}}};
    std::vector<std::uint8_t> yuyv, uyvy;
    for (int row = 0; row < h; ++row) {
        for (int pair = 0; pair < 2; ++pair) {
            int y, u, v;
            rgbToYuv(colours[row][pair][0], colours[row][pair][1], colours[row][pair][2], y, u, v);
            const auto Y = static_cast<std::uint8_t>(y), U = static_cast<std::uint8_t>(u), V = static_cast<std::uint8_t>(v);
            yuyv.insert(yuyv.end(), {Y, U, Y, V});
            uyvy.insert(uyvy.end(), {U, Y, V, Y});
        }
    }
    for (auto [pixel, data] : {std::pair{CameraPixel::YUYV, &yuyv}, std::pair{CameraPixel::UYVY, &uyvy}}) {
        std::vector<std::uint8_t> out(static_cast<std::size_t>(w) * h * 4);
        REQUIRE(convertToBgrx(pixel, data->data(), data->size(), w, h, w * 2, out.data(), w * 4));
        const Bgr red = at(out, w, 0, 0), blue = at(out, w, 3, 0), white = at(out, w, 1, 1), black = at(out, w, 2, 1);
        CHECK(near(red.r, 255, 3));
        CHECK(near(red.g, 0, 3));
        CHECK(near(red.b, 0, 3));
        CHECK(near(blue.b, 255, 3));
        CHECK(near(blue.r, 0, 3));
        CHECK(near(white.r, 255, 2));
        CHECK(near(white.g, 255, 2));
        CHECK(near(black.g, 0, 2));
        CHECK(out[3] == 255);
    }
}

TEST_CASE("NV12 converts to BGRX, with a padded stride")
{
    const int w = 4, h = 2, stride = 8;
    std::vector<std::uint8_t> nv12(static_cast<std::size_t>(stride) * (h + h / 2), 0);
    int y, u, v;
    rgbToYuv(0, 255, 0, y, u, v); // green
    for (int row = 0; row < h; ++row) {
        for (int x = 0; x < w; ++x) nv12[static_cast<std::size_t>(row) * stride + x] = static_cast<std::uint8_t>(y);
    }
    for (int x = 0; x < w; x += 2) {
        nv12[static_cast<std::size_t>(h) * stride + x] = static_cast<std::uint8_t>(u);
        nv12[static_cast<std::size_t>(h) * stride + x + 1] = static_cast<std::uint8_t>(v);
    }
    std::vector<std::uint8_t> out(static_cast<std::size_t>(w) * h * 4);
    REQUIRE(convertToBgrx(CameraPixel::NV12, nv12.data(), nv12.size(), w, h, stride, out.data(), w * 4));
    const Bgr g = at(out, w, 3, 1);
    CHECK(near(g.g, 255, 3));
    CHECK(near(g.r, 0, 3));
    CHECK(near(g.b, 0, 3));
}

TEST_CASE("short frames are refused")
{
    std::vector<std::uint8_t> small(10), out(64 * 4);
    CHECK_FALSE(convertToBgrx(CameraPixel::YUYV, small.data(), small.size(), 8, 8, 16, out.data(), 32));
    CHECK_FALSE(convertToBgrx(CameraPixel::NV12, small.data(), small.size(), 8, 8, 8, out.data(), 32));
}

TEST_CASE("MJPG decodes to BGRX and checks its size")
{
    const int w = 64, h = 48;
    std::vector<std::uint8_t> picture(static_cast<std::size_t>(w) * h * 4);
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            auto* p = picture.data() + (static_cast<std::size_t>(y) * w + x) * 4;
            const bool left = x < w / 2;
            p[0] = left ? 0 : 255;   // B
            p[1] = 0;                // G
            p[2] = left ? 255 : 0;   // R
            p[3] = 255;
        }
    }
    const auto jpeg = encodeJpeg(picture, w, h);
    std::vector<std::uint8_t> out(picture.size());
    std::string error;
    REQUIRE(convertToBgrx(CameraPixel::MJPG, jpeg.data(), jpeg.size(), w, h, 0, out.data(), w * 4, &error));
    const Bgr red = at(out, w, 8, 24), blue = at(out, w, 56, 24);
    CHECK(near(red.r, 255, 12));
    CHECK(near(red.b, 0, 12));
    CHECK(near(blue.b, 255, 12));
    CHECK(near(blue.r, 0, 12));

    CHECK_FALSE(convertToBgrx(CameraPixel::MJPG, jpeg.data(), jpeg.size(), 32, 24, 0, out.data(), 32 * 4, &error));
    CHECK(error.find("64x48") != std::string::npos);

    std::vector<std::uint8_t> garbage(500, 0x5a);
    CHECK_FALSE(convertToBgrx(CameraPixel::MJPG, garbage.data(), garbage.size(), w, h, 0, out.data(), w * 4, &error));
}

TEST_CASE("camera mode: closest size, then rate; raw wins a tie")
{
    std::vector<CameraModeCandidate> modes = {
        {640, 480, 30, CameraPixel::YUYV, 1, 30},
        {1920, 1080, 5, CameraPixel::YUYV, 1, 5},
        {1920, 1080, 30, CameraPixel::MJPG, 1, 30},
        {1280, 720, 30, CameraPixel::YUYV, 1, 30},
        {1280, 720, 30, CameraPixel::MJPG, 1, 30},
    };
    CHECK(pickCameraMode(modes, 1920, 1080, 30) == 2); // 1080p30 only as MJPG beats raw 1080p5
    CHECK(pickCameraMode(modes, 1280, 720, 30) == 3);  // same mode both ways: raw
    CHECK(pickCameraMode(modes, 320, 240, 30) == 0);
    CHECK(pickCameraMode({}, 1920, 1080, 30) == -1);
}
