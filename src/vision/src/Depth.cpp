// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
#include "canawesome/vision/Depth.hpp"

#include "Frames.hpp"
#include "canawesome/media/VideoDecoder.hpp"

#include <algorithm>
#include <cmath>
#include <stdexcept>

#ifdef CANAWESOME_HAVE_ONNX
#include <onnxruntime_cxx_api.h>
#endif

namespace canawesome::vision {

const DepthModelInfo& depthModel()
{
    static const DepthModelInfo info{"depth_anything_v2_small_int8.onnx",
                                     "https://huggingface.co/onnx-community/depth-anything-v2-small/resolve/main/onnx/model_int8.onnx",
                                     "01aa7a23de3f4a0ee1a2bb9997e6918104c85a9f95dea46d27b9b3fb0c6b9001", 27};
    return info;
}

struct FrameReader::State {
    std::string path;
    std::unique_ptr<media::VideoDecoder> decoder;
    std::shared_ptr<media::DecodedFrame> last; // the last frame read, with its picture
    bool ended = false;
};

FrameReader::FrameReader() : state_(std::make_unique<State>()) {}
FrameReader::~FrameReader() = default;

void FrameReader::read(const std::string& path, double seconds, std::vector<std::uint8_t>& bgr, int& width, int& height)
{
    State& s = *state_;
    const auto at = static_cast<std::int64_t>(std::max(0.0, seconds) * 1e9);
    const auto covers = [&](const media::DecodedFrame& f) { return f.ptsNs <= at && at < f.ptsNs + std::max<std::int64_t>(f.durationNs, 1); };
    // On from the last frame when the moment is a little after it (up to 3 s); else open and seek.
    const bool onward = s.decoder && s.path == path && s.last && at >= s.last->ptsNs && at - s.last->ptsNs < 3'000'000'000LL;
    if (!onward) {
        media::DecoderOptions options;
        options.hardware = "software";
        options.threads = 4;
        s.decoder = media::VideoDecoder::open(path, options);
        s.path = path;
        s.last.reset();
        s.ended = false;
        s.decoder->seek(at);
    }
    while (!s.ended && !(s.last && covers(*s.last))) {
        auto frame = s.decoder->next(at - 1);
        if (!frame) {
            s.ended = true;
            break;
        }
        if (!frame->holder) continue;
        s.last = frame;
        if (frame->ptsNs + std::max<std::int64_t>(frame->durationNs, 1) > at) break;
    }
    if (!s.last) throw std::runtime_error("no picture at that moment of " + path);
    frameToBgr(*s.last, bgr, width, height);
}

void decodeFrameBgr(const std::string& path, double seconds, std::vector<std::uint8_t>& bgr, int& width, int& height)
{
    FrameReader().read(path, seconds, bgr, width, height);
}

#ifdef CANAWESOME_HAVE_ONNX

struct DepthEstimator::Model {
    Ort::Env env{ORT_LOGGING_LEVEL_ERROR, "canawesome-depth"};
    Ort::Session session{nullptr};
    std::string inName, outName;
};

DepthEstimator::DepthEstimator(const std::string& modelPath, int threads, bool steady) : model_(std::make_unique<Model>()), steady_(steady)
{
    try {
        Ort::SessionOptions options;
        options.SetIntraOpNumThreads(std::max(1, threads));
        options.SetInterOpNumThreads(1);
        options.SetGraphOptimizationLevel(GraphOptimizationLevel::ORT_ENABLE_ALL);
#ifdef _WIN32
        const std::wstring wide(modelPath.begin(), modelPath.end());
        model_->session = Ort::Session(model_->env, wide.c_str(), options);
#else
        model_->session = Ort::Session(model_->env, modelPath.c_str(), options);
#endif
        Ort::AllocatorWithDefaultOptions alloc;
        model_->inName = model_->session.GetInputNameAllocated(0, alloc).get();
        model_->outName = model_->session.GetOutputNameAllocated(0, alloc).get();
    } catch (const Ort::Exception& e) {
        throw std::runtime_error(std::string("the depth model failed: ") + e.what());
    }
}

DepthEstimator::~DepthEstimator() = default;

DepthMap DepthEstimator::estimate(const std::uint8_t* bgr, int width, int height)
{
    try {
        Ort::Session& session = model_->session;
        const std::string& inName = model_->inName;
        const std::string& outName = model_->outName;
        // The model's side: 518 tall (364 for a depth video, about twice as fast), the width at the picture's
        // shape, both multiples of 14.
        const int side = steady_ ? 364 : 518;
        const auto shape = session.GetInputTypeInfo(0).GetTensorTypeAndShapeInfo().GetShape();
        int H = side, W = side;
        if (shape.size() == 4 && shape[2] > 0 && shape[3] > 0) {
            H = static_cast<int>(shape[2]);
            W = static_cast<int>(shape[3]);
        } else {
            const double aspect = static_cast<double>(width) / std::max(1, height);
            W = std::clamp(static_cast<int>(std::lround(side * aspect / 14.0)) * 14, 182, 2 * side);
        }
        // Normalized RGB planes (ImageNet mean and deviation), sampled with a box filter.
        std::vector<float> input(static_cast<std::size_t>(3 * W * H));
        const float mean[3] = {0.485f, 0.456f, 0.406f}, dev[3] = {0.229f, 0.224f, 0.225f};
        for (int y = 0; y < H; ++y) {
            const int y0 = y * height / H, y1 = std::max(y0 + 1, (y + 1) * height / H);
            for (int x = 0; x < W; ++x) {
                const int x0 = x * width / W, x1 = std::max(x0 + 1, (x + 1) * width / W);
                float sum[3] = {0, 0, 0};
                int n = 0;
                for (int sy = y0; sy < y1; sy += std::max(1, (y1 - y0) / 3))
                    for (int sx = x0; sx < x1; sx += std::max(1, (x1 - x0) / 3)) {
                        const std::uint8_t* p = bgr + (static_cast<std::ptrdiff_t>(sy) * width + sx) * 3;
                        for (int c = 0; c < 3; ++c) sum[c] += p[2 - c];
                        ++n;
                    }
                for (int c = 0; c < 3; ++c)
                    input[static_cast<std::size_t>(c * W * H + y * W + x)] = (sum[c] / static_cast<float>(n) / 255.0f - mean[c]) / dev[c];
            }
        }
        const std::int64_t inShape[4] = {1, 3, H, W};
        const auto mem = Ort::MemoryInfo::CreateCpu(OrtArenaAllocator, OrtMemTypeDefault);
        Ort::Value in = Ort::Value::CreateTensor<float>(mem, input.data(), input.size(), inShape, 4);
        const char* inNames[] = {inName.c_str()};
        const char* outNames[] = {outName.c_str()};
        auto outs = session.Run(Ort::RunOptions{nullptr}, inNames, &in, 1, outNames, 1);
        const auto outShape = outs[0].GetTensorTypeAndShapeInfo().GetShape();
        const int oh = static_cast<int>(outShape[outShape.size() - 2]), ow = static_cast<int>(outShape.back());
        const float* d = outs[0].GetTensorData<float>();
        float lo = d[0], hi = d[0];
        for (std::size_t i = 0; i < static_cast<std::size_t>(ow) * static_cast<std::size_t>(oh); ++i) {
            lo = std::min(lo, d[i]);
            hi = std::max(hi, d[i]);
        }
        // Back at the picture's shape (bilinear), at most 1280 wide.
        DepthMap out;
        out.width = std::min(width, 1280);
        out.height = std::max(1, static_cast<int>(std::lround(static_cast<double>(height) * out.width / width)));
        out.gray.resize(static_cast<std::size_t>(out.width) * static_cast<std::size_t>(out.height));
        if (steady_) {
            // Follows the frame's range a third of the way each frame: steady light and dark in a depth video.
            if (haveRange_) {
                lo = lo_ + (lo - lo_) / 3.0f;
                hi = hi_ + (hi - hi_) / 3.0f;
            }
            lo_ = lo;
            hi_ = hi;
            haveRange_ = true;
        }
        const float range = std::max(hi - lo, 1e-6f);
        for (int y = 0; y < out.height; ++y) {
            const float fy = std::clamp((static_cast<float>(y) + 0.5f) * static_cast<float>(oh) / static_cast<float>(out.height) - 0.5f, 0.0f,
                                        static_cast<float>(oh - 1));
            const int y0 = static_cast<int>(fy), y1 = std::min(y0 + 1, oh - 1);
            const float ty = fy - static_cast<float>(y0);
            for (int x = 0; x < out.width; ++x) {
                const float fx = std::clamp((static_cast<float>(x) + 0.5f) * static_cast<float>(ow) / static_cast<float>(out.width) - 0.5f, 0.0f,
                                            static_cast<float>(ow - 1));
                const int x0 = static_cast<int>(fx), x1 = std::min(x0 + 1, ow - 1);
                const float tx = fx - static_cast<float>(x0);
                const auto at = [&](int yy, int xx) { return d[static_cast<std::size_t>(yy) * static_cast<std::size_t>(ow) + static_cast<std::size_t>(xx)]; };
                const float v = (at(y0, x0) * (1 - tx) + at(y0, x1) * tx) * (1 - ty) + (at(y1, x0) * (1 - tx) + at(y1, x1) * tx) * ty;
                // The model gives nearness (bigger is nearer): light near, as the depth filter expects by default.
                out.gray[static_cast<std::size_t>(y) * static_cast<std::size_t>(out.width) + static_cast<std::size_t>(x)] =
                    static_cast<std::uint8_t>(std::clamp((v - lo) / range * 255.0f, 0.0f, 255.0f));
            }
        }
        return out;
    } catch (const Ort::Exception& e) {
        throw std::runtime_error(std::string("the depth model failed: ") + e.what());
    }
}

DepthMap estimateDepth(const std::string& modelPath, const std::uint8_t* bgr, int width, int height, int threads)
{
    return DepthEstimator(modelPath, threads).estimate(bgr, width, height);
}

#else

struct DepthEstimator::Model {};

DepthEstimator::DepthEstimator(const std::string&, int, bool)
{
    throw std::runtime_error("this build of CanAwesome cannot estimate depth (built without ONNX Runtime)");
}

DepthEstimator::~DepthEstimator() = default;

DepthMap DepthEstimator::estimate(const std::uint8_t*, int, int)
{
    return {};
}

DepthMap estimateDepth(const std::string&, const std::uint8_t*, int, int, int)
{
    // Not through DepthEstimator: its constructor always throws here, and MSVC calls the rest unreachable (C4702).
    throw std::runtime_error("this build of CanAwesome cannot estimate depth (built without ONNX Runtime)");
}

#endif

} // namespace canawesome::vision
