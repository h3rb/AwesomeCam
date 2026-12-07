// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <memory>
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

// Frames of videos as BGR, one after another: a later moment of the same file decodes on from the last one
// instead of seeking again, which is much faster for a run of moments in order (a depth video).
class FrameReader {
public:
    FrameReader();
    ~FrameReader();
    FrameReader(const FrameReader&) = delete;
    FrameReader& operator=(const FrameReader&) = delete;
    // Throws std::runtime_error on a bad file or a moment past its end.
    void read(const std::string& path, double seconds, std::vector<std::uint8_t>& bgr, int& width, int& height);

private:
    struct State;
    std::unique_ptr<State> state_;
};

// Estimates the depth of a BGR picture on the CPU, at the picture's size (at most 1280 wide). Throws
// std::runtime_error when the model cannot be loaded or this build has no ONNX Runtime.
DepthMap estimateDepth(const std::string& modelPath, const std::uint8_t* bgr, int width, int height, int threads = 4);

// The depth model loaded once, for many frames: a depth video. With `steady`, the range that maps to light
// and dark moves slowly from frame to frame, so the video does not flicker, and the model runs smaller, for
// speed.
class DepthEstimator {
public:
    // Throws std::runtime_error when the model cannot be loaded or this build has no ONNX Runtime.
    DepthEstimator(const std::string& modelPath, int threads = 4, bool steady = false);
    ~DepthEstimator();
    DepthEstimator(const DepthEstimator&) = delete;
    DepthEstimator& operator=(const DepthEstimator&) = delete;

    DepthMap estimate(const std::uint8_t* bgr, int width, int height);

private:
    struct Model;
    std::unique_ptr<Model> model_;
    bool steady_ = false;
    bool haveRange_ = false;
    float lo_ = 0, hi_ = 1;
};

} // namespace camawesome::vision
