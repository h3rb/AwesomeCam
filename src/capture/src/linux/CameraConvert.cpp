// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
#include "CameraConvert.hpp"

#include <algorithm>
#include <cmath>
#include <csetjmp>
#include <cstdio>
#include <limits>

#include <jpeglib.h>

#ifndef JCS_EXTENSIONS
#error "libjpeg-turbo is needed (JCS_EXT_BGRX): install libjpeg-turbo8-dev"
#endif

namespace canawesome::capture::linux_detail {

const char* cameraPixelName(CameraPixel p)
{
    switch (p) {
    case CameraPixel::YUYV: return "YUYV";
    case CameraPixel::UYVY: return "UYVY";
    case CameraPixel::NV12: return "NV12";
    case CameraPixel::MJPG: return "MJPG";
    }
    return "?";
}

int pickCameraMode(const std::vector<CameraModeCandidate>& modes, int wantWidth, int wantHeight, double wantFps)
{
    const double wantArea = static_cast<double>(std::max(wantWidth, 1)) * std::max(wantHeight, 1);
    int best = -1;
    double bestScore = std::numeric_limits<double>::max();
    for (std::size_t i = 0; i < modes.size(); ++i) {
        const auto& m = modes[i];
        if (m.width <= 0 || m.height <= 0) continue;
        const double sizeMiss = std::abs(std::log(static_cast<double>(m.width) * m.height / wantArea));
        const double rateMiss = std::abs(std::log(std::max(m.fps, 1.0) / std::max(wantFps, 1.0)));
        const double score = sizeMiss * 10 + rateMiss * 4 + (m.pixel == CameraPixel::MJPG ? 0.01 : 0);
        if (score < bestScore) {
            bestScore = score;
            best = static_cast<int>(i);
        }
    }
    return best;
}

namespace {

inline std::uint8_t clamp8(int v) { return static_cast<std::uint8_t>(std::clamp(v, 0, 255)); }

// BT.601 limited range to full-range RGB, 8.8 fixed point.
inline void yuvToBgrx(int y, int u, int v, std::uint8_t* out)
{
    const int c = 298 * (y - 16);
    const int d = u - 128;
    const int e = v - 128;
    out[0] = clamp8((c + 516 * d + 128) >> 8);
    out[1] = clamp8((c - 100 * d - 208 * e + 128) >> 8);
    out[2] = clamp8((c + 409 * e + 128) >> 8);
    out[3] = 255;
}

void packed422(const std::uint8_t* src, int width, int height, int stride, std::uint8_t* dst, int dstStride, bool yFirst)
{
    for (int row = 0; row < height; ++row) {
        const std::uint8_t* s = src + static_cast<std::ptrdiff_t>(row) * stride;
        std::uint8_t* o = dst + static_cast<std::ptrdiff_t>(row) * dstStride;
        for (int x = 0; x + 1 < width; x += 2, s += 4, o += 8) {
            const int y0 = yFirst ? s[0] : s[1];
            const int y1 = yFirst ? s[2] : s[3];
            const int u = yFirst ? s[1] : s[0];
            const int v = yFirst ? s[3] : s[2];
            yuvToBgrx(y0, u, v, o);
            yuvToBgrx(y1, u, v, o + 4);
        }
        if (width % 2 != 0) yuvToBgrx(yFirst ? s[0] : s[1], yFirst ? s[1] : s[0], yFirst ? s[3] : s[2], o);
    }
}

void nv12(const std::uint8_t* src, int width, int height, int stride, std::uint8_t* dst, int dstStride)
{
    const std::uint8_t* chroma = src + static_cast<std::ptrdiff_t>(stride) * height;
    for (int row = 0; row < height; ++row) {
        const std::uint8_t* yRow = src + static_cast<std::ptrdiff_t>(row) * stride;
        const std::uint8_t* uv = chroma + static_cast<std::ptrdiff_t>(row / 2) * stride;
        std::uint8_t* o = dst + static_cast<std::ptrdiff_t>(row) * dstStride;
        for (int x = 0; x < width; ++x) yuvToBgrx(yRow[x], uv[(x & ~1)], uv[(x & ~1) + 1], o + x * 4);
    }
}

struct JpegError {
    jpeg_error_mgr mgr;
    std::jmp_buf jump;
    char message[JMSG_LENGTH_MAX];
};

void jpegFail(j_common_ptr info)
{
    auto* err = reinterpret_cast<JpegError*>(info->err);
    (*info->err->format_message)(info, err->message);
    std::longjmp(err->jump, 1);
}

void jpegQuiet(j_common_ptr) {}

// No C++ objects with destructors live in this function: longjmp skips them.
bool decodeMjpg(const std::uint8_t* src, std::size_t size, int width, int height, std::uint8_t* dst, int dstStride, char* message)
{
    jpeg_decompress_struct info;
    JpegError err;
    info.err = jpeg_std_error(&err.mgr);
    err.mgr.error_exit = jpegFail;
    err.mgr.output_message = jpegQuiet; // corrupt-data warnings: the frame still decodes
    err.message[0] = '\0';
    if (setjmp(err.jump) != 0) {
        std::snprintf(message, JMSG_LENGTH_MAX, "%s", err.message);
        jpeg_destroy_decompress(&info);
        return false;
    }
    jpeg_create_decompress(&info);
    // UVC MJPG frames often leave out the Huffman tables; libjpeg-turbo fills in the standard ones.
    jpeg_mem_src(&info, src, static_cast<unsigned long>(size));
    jpeg_read_header(&info, TRUE);
    info.out_color_space = JCS_EXT_BGRX;
    info.dct_method = JDCT_IFAST;
    jpeg_start_decompress(&info);
    if (static_cast<int>(info.output_width) != width || static_cast<int>(info.output_height) != height) {
        std::snprintf(message, JMSG_LENGTH_MAX, "MJPG frame is %ux%u, expected %dx%d", info.output_width, info.output_height,
                      width, height);
        jpeg_destroy_decompress(&info);
        return false;
    }
    while (info.output_scanline < info.output_height) {
        JSAMPROW row = dst + static_cast<std::ptrdiff_t>(info.output_scanline) * dstStride;
        jpeg_read_scanlines(&info, &row, 1);
    }
    jpeg_finish_decompress(&info);
    jpeg_destroy_decompress(&info);
    return true;
}

} // namespace

bool convertToBgrx(CameraPixel pixel, const std::uint8_t* src, std::size_t size, int width, int height, int srcStride,
                   std::uint8_t* dst, int dstStride, std::string* error)
{
    auto fail = [error](std::string why) {
        if (error != nullptr) *error = std::move(why);
        return false;
    };
    if (src == nullptr || dst == nullptr || width <= 0 || height <= 0) return fail("no frame");
    const auto rows = static_cast<std::size_t>(height);
    switch (pixel) {
    case CameraPixel::YUYV:
    case CameraPixel::UYVY:
        if (srcStride < width * 2 || size < static_cast<std::size_t>(srcStride) * (rows - 1) + static_cast<std::size_t>(width) * 2) {
            return fail("short frame");
        }
        packed422(src, width, height, srcStride, dst, dstStride, pixel == CameraPixel::YUYV);
        return true;
    case CameraPixel::NV12:
        if (srcStride < width || size < static_cast<std::size_t>(srcStride) * (rows + (rows + 1) / 2)) return fail("short frame");
        nv12(src, width, height, srcStride, dst, dstStride);
        return true;
    case CameraPixel::MJPG: {
        if (size < 4) return fail("short frame");
        char message[JMSG_LENGTH_MAX];
        if (!decodeMjpg(src, size, width, height, dst, dstStride, message)) return fail(message);
        return true;
    }
    }
    return fail("unknown format");
}

} // namespace canawesome::capture::linux_detail
