// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
#include "camawesome/vision/Faces.hpp"

#include "camawesome/media/VideoDecoder.hpp"

#include <algorithm>
#include <cmath>
#include <stdexcept>

#ifdef CAMAWESOME_HAVE_ONNX
#include <onnxruntime_cxx_api.h>
#endif

namespace camawesome::vision {

namespace {

float iou(const Face& a, const Face& b)
{
    const float x1 = std::max(a.x, b.x), y1 = std::max(a.y, b.y);
    const float x2 = std::min(a.x + a.w, b.x + b.w), y2 = std::min(a.y + a.h, b.y + b.h);
    const float inter = std::max(0.0f, x2 - x1) * std::max(0.0f, y2 - y1);
    const float uni = a.w * a.h + b.w * b.h - inter;
    return uni > 0 ? inter / uni : 0;
}

// Keeps the strongest of faces that overlap, strongest first, at most `most`.
std::vector<Face> suppress(std::vector<Face> faces, std::size_t most)
{
    std::sort(faces.begin(), faces.end(), [](const Face& a, const Face& b) { return a.score > b.score; });
    std::vector<Face> out;
    for (const Face& f : faces) {
        bool keep = true;
        for (const Face& o : out)
            if (iou(f, o) > 0.3f) keep = false;
        if (keep) out.push_back(f);
        if (out.size() == most) break;
    }
    return out;
}

// Orders a pair of points left to right.
void order(float* a, float* b)
{
    if (a[0] > b[0]) {
        std::swap(a[0], b[0]);
        std::swap(a[1], b[1]);
    }
}

} // namespace

#ifdef CAMAWESOME_HAVE_ONNX

bool facesAvailable() { return true; }
std::string facesUnavailableReason() { return {}; }

struct FaceFinder::Impl {
    Ort::Env env{ORT_LOGGING_LEVEL_ERROR, "camawesome-faces"};
    Ort::Session session{nullptr};
    std::string inputName;
    std::vector<std::string> outputNames;
    int inW = 640, inH = 640;
    std::vector<float> input;
};

FaceFinder::FaceFinder(const std::string& modelPath, int threads) : impl_(new Impl)
{
    try {
        Ort::SessionOptions options;
        options.SetIntraOpNumThreads(std::max(1, threads));
        options.SetInterOpNumThreads(1);
        options.SetGraphOptimizationLevel(GraphOptimizationLevel::ORT_ENABLE_ALL);
#ifdef _WIN32
        const std::wstring wide(modelPath.begin(), modelPath.end());
        impl_->session = Ort::Session(impl_->env, wide.c_str(), options);
#else
        impl_->session = Ort::Session(impl_->env, modelPath.c_str(), options);
#endif
        Ort::AllocatorWithDefaultOptions alloc;
        impl_->inputName = impl_->session.GetInputNameAllocated(0, alloc).get();
        const auto shape = impl_->session.GetInputTypeInfo(0).GetTensorTypeAndShapeInfo().GetShape();
        if (shape.size() == 4 && shape[2] > 0 && shape[3] > 0) {
            impl_->inH = static_cast<int>(shape[2]);
            impl_->inW = static_cast<int>(shape[3]);
        }
        for (std::size_t i = 0; i < impl_->session.GetOutputCount(); ++i)
            impl_->outputNames.emplace_back(impl_->session.GetOutputNameAllocated(i, alloc).get());
    } catch (const Ort::Exception& e) {
        delete impl_;
        impl_ = nullptr;
        throw std::runtime_error(std::string("cannot load the face model: ") + e.what());
    }
}

FaceFinder::~FaceFinder() { delete impl_; }

std::vector<Face> FaceFinder::find(const std::uint8_t* bgr, int width, int height, int stride, float minScore)
{
    Impl& m = *impl_;
    const int W = m.inW, H = m.inH;
    // Scaled to fit the model's input, top left, the rest black: planar BGR, 0..255.
    const float scale = std::min(static_cast<float>(W) / static_cast<float>(width), static_cast<float>(H) / static_cast<float>(height));
    const int sw = std::max(1, static_cast<int>(static_cast<float>(width) * scale));
    const int sh = std::max(1, static_cast<int>(static_cast<float>(height) * scale));
    m.input.assign(static_cast<std::size_t>(3 * W * H), 0.0f);
    for (int y = 0; y < sh; ++y) {
        const int sy = std::min(height - 1, static_cast<int>((static_cast<float>(y) + 0.5f) / scale));
        const std::uint8_t* row = bgr + static_cast<std::ptrdiff_t>(sy) * stride;
        for (int x = 0; x < sw; ++x) {
            const int sx = std::min(width - 1, static_cast<int>((static_cast<float>(x) + 0.5f) / scale));
            const std::uint8_t* px = row + sx * 3;
            for (int c = 0; c < 3; ++c) m.input[static_cast<std::size_t>(c * W * H + y * W + x)] = px[c];
        }
    }
    const std::int64_t shape[4] = {1, 3, H, W};
    const auto mem = Ort::MemoryInfo::CreateCpu(OrtArenaAllocator, OrtMemTypeDefault);
    Ort::Value in = Ort::Value::CreateTensor<float>(mem, m.input.data(), m.input.size(), shape, 4);
    const char* inName = m.inputName.c_str();
    std::vector<const char*> outNames;
    for (const auto& n : m.outputNames) outNames.push_back(n.c_str());
    auto outs = m.session.Run(Ort::RunOptions{nullptr}, &inName, &in, 1, outNames.data(), outNames.size());
    const auto out = [&](const std::string& name) -> const float* {
        for (std::size_t i = 0; i < m.outputNames.size(); ++i)
            if (m.outputNames[i] == name) return outs[i].GetTensorData<float>();
        throw std::runtime_error("the face model has no output " + name);
    };

    // YuNet: for each stride, a grid of cells each with a class and an objectness score, a box and five points.
    std::vector<Face> found;
    for (const int s : {8, 16, 32}) {
        const std::string k = std::to_string(s);
        const float* cls = out("cls_" + k);
        const float* obj = out("obj_" + k);
        const float* box = out("bbox_" + k);
        const float* kps = out("kps_" + k);
        const int cols = W / s, rows = H / s;
        for (int r = 0; r < rows; ++r) {
            for (int c = 0; c < cols; ++c) {
                const int i = r * cols + c;
                const float score = std::sqrt(std::clamp(cls[i], 0.0f, 1.0f) * std::clamp(obj[i], 0.0f, 1.0f));
                if (score < minScore) continue;
                const float* b = box + 4 * i;
                const float cx = (static_cast<float>(c) + b[0]) * static_cast<float>(s);
                const float cy = (static_cast<float>(r) + b[1]) * static_cast<float>(s);
                const float bw = std::exp(b[2]) * static_cast<float>(s);
                const float bh = std::exp(b[3]) * static_cast<float>(s);
                // From model pixels to parts of the picture.
                const float fx = 1.0f / (scale * static_cast<float>(width)), fy = 1.0f / (scale * static_cast<float>(height));
                Face f;
                f.x = (cx - bw / 2) * fx;
                f.y = (cy - bh / 2) * fy;
                f.w = bw * fx;
                f.h = bh * fy;
                float* pts[5] = {f.eyeA, f.eyeB, f.nose, f.mouthA, f.mouthB};
                const float* p = kps + 10 * i;
                for (int j = 0; j < 5; ++j) {
                    pts[j][0] = (p[2 * j] + static_cast<float>(c)) * static_cast<float>(s) * fx;
                    pts[j][1] = (p[2 * j + 1] + static_cast<float>(r)) * static_cast<float>(s) * fy;
                }
                order(f.eyeA, f.eyeB);
                order(f.mouthA, f.mouthB);
                f.score = score;
                found.push_back(f);
            }
        }
    }
    return suppress(std::move(found), 8);
}

#else

bool facesAvailable() { return false; }
std::string facesUnavailableReason() { return "this build of CamAwesome cannot find faces (built without ONNX Runtime)"; }

struct FaceFinder::Impl {};

FaceFinder::FaceFinder(const std::string&, int) { throw std::runtime_error(facesUnavailableReason()); }
FaceFinder::~FaceFinder() { delete impl_; }
std::vector<Face> FaceFinder::find(const std::uint8_t*, int, int, int, float) { return {}; }

#endif

std::vector<FaceSample> findFacesInVideo(const std::string& modelPath, const std::string& path, double from, double to, double step,
                                         const std::function<bool(double)>& progress)
{
    FaceFinder finder(modelPath);
    media::DecoderOptions options;
    options.hardware = "software";
    options.threads = 4;
    auto decoder = media::VideoDecoder::open(path, options);
    const auto& info = decoder->info();
    if (info.durationNs > 0) to = std::min(to, static_cast<double>(info.durationNs) / 1e9);
    step = std::max(step, 0.02);
    std::vector<FaceSample> out;
    if (to <= from) return out;
    decoder->seek(static_cast<std::int64_t>(from * 1e9));
    double next = from;
    std::vector<std::uint8_t> bgr;
    while (next <= to) {
        auto frame = decoder->next(static_cast<std::int64_t>(next * 1e9) - 1);
        if (!frame) break;
        const double end = static_cast<double>(frame->ptsNs + std::max<std::int64_t>(frame->durationNs, 1)) / 1e9;
        if (!frame->holder || end <= next) continue;
        // The picture as BGR (limited-range BT.709 or BT.601, as the frame says).
        const int w = frame->width, h = frame->height;
        bgr.resize(static_cast<std::size_t>(w) * static_cast<std::size_t>(h) * 3);
        const bool nv12 = frame->layout == media::PlaneLayout::Nv12;
        const bool full = frame->fullRange;
        const float kr = frame->bt601 ? 1.402f : 1.5748f, kgu = frame->bt601 ? 0.344f : 0.1873f, kgv = frame->bt601 ? 0.714f : 0.4681f,
                    kb = frame->bt601 ? 1.772f : 1.8556f;
        for (int y = 0; y < h; ++y) {
            const std::uint8_t* Y = frame->planes[0] + static_cast<std::ptrdiff_t>(y) * frame->strides[0];
            const std::uint8_t* U = frame->planes[1] + static_cast<std::ptrdiff_t>(y / 2) * frame->strides[1];
            const std::uint8_t* V = nv12 ? U + 1 : frame->planes[2] + static_cast<std::ptrdiff_t>(y / 2) * frame->strides[2];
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
        FaceSample s;
        s.at = next;
        s.faces = finder.find(bgr.data(), w, h, w * 3);
        out.push_back(std::move(s));
        while (next < end) next += step;
        if (progress && !progress(std::clamp((next - from) / (to - from), 0.0, 1.0))) break;
    }
    return out;
}

} // namespace camawesome::vision
