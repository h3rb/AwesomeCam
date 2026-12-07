// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "camawesome/media/VideoDecoder.hpp"

#include <algorithm>
#include <cstdint>
#include <vector>

namespace camawesome::vision {

// A decoded frame (software layouts: NV12 or YUV 4:2:0) as packed BGR, 3 bytes a pixel.
inline void frameToBgr(const media::DecodedFrame& f, std::vector<std::uint8_t>& bgr, int& w, int& h)
{
    w = f.width;
    h = f.height;
    // The picture as BGR (limited-range BT.709 or BT.601, as the frame says).
    bgr.resize(static_cast<std::size_t>(w) * static_cast<std::size_t>(h) * 3);
    const bool nv12 = f.layout == media::PlaneLayout::Nv12;
    const bool full = f.fullRange;
    const float kr = f.bt601 ? 1.402f : 1.5748f, kgu = f.bt601 ? 0.344f : 0.1873f, kgv = f.bt601 ? 0.714f : 0.4681f,
                kb = f.bt601 ? 1.772f : 1.8556f;
    for (int y = 0; y < h; ++y) {
        const std::uint8_t* Y = f.planes[0] + static_cast<std::ptrdiff_t>(y) * f.strides[0];
        const std::uint8_t* U = f.planes[1] + static_cast<std::ptrdiff_t>(y / 2) * f.strides[1];
        const std::uint8_t* V = nv12 ? U + 1 : f.planes[2] + static_cast<std::ptrdiff_t>(y / 2) * f.strides[2];
        std::uint8_t* o = bgr.data() + static_cast<std::size_t>(y) * static_cast<std::size_t>(w) * 3;
        for (int x = 0; x < w; ++x) {
            const int ci = nv12 ? (x / 2) * 2 : x / 2;
            float yy = Y[x], uu = static_cast<float>(U[ci]) - 128.0f, vv = static_cast<float>(V[ci]) - 128.0f;
            if (!full) {
                yy = (yy - 16.0f) * (255.0f / 219.0f);
                uu *= 255.0f / 224.0f;
                vv *= 255.0f / 224.0f;
            }
            const auto clampByte = [](float v) { return static_cast<std::uint8_t>(std::clamp(v, 0.0f, 255.0f)); };
            o[3 * x + 0] = clampByte(yy + kb * uu);
            o[3 * x + 1] = clampByte(yy - kgu * uu - kgv * vv);
            o[3 * x + 2] = clampByte(yy + kr * vv);
        }
    }
}

} // namespace camawesome::vision
