// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace camawesome::vision {

// The depth model: Depth Anything V2 Small (Apache-2.0; the larger ones are not licensed for commercial use),
// 8-bit quantized ONNX, downloaded on request (not shipped).
struct DepthModelInfo {
    const char* file;
    const char* url;
    const char* sha256;
    int megabytes;
};
const DepthModelInfo& depthModel();

// A depth picture: one byte a pixel, light near and dark far, stretched over the range found.
struct DepthMap {
    int width = 0;
    int height = 0;
    std::vector<std::uint8_t> gray;
};

// The frame of the video at `path` shown at `seconds`, as packed BGR. Throws std::runtime_error on a bad file.
void decodeFrameBgr(const std::string& path, double seconds, std::vector<std::uint8_t>& bgr, int& width, int& height);

// Estimates the depth of a BGR picture on the CPU, at the picture's size (at most 1280 wide). Throws
// std::runtime_error when the model cannot be loaded or this build has no ONNX Runtime.
DepthMap estimateDepth(const std::string& modelPath, const std::uint8_t* bgr, int width, int height, int threads = 4);

} // namespace camawesome::vision
