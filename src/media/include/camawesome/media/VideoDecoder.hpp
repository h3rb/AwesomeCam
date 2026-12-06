// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <algorithm>
#include <cctype>
#include <cstdint>
#include <memory>
#include <string>

namespace camawesome::media {

// Planar YUV as the decoder produced it. The compositor converts to RGB on the GPU.
enum class PlaneLayout {
    Nv12,    // Y plane, then interleaved UV at half size (hardware decoders)
    Yuv420p, // Y, U, V planes, chroma at half size (software decoders)
    Yuva420p, // Y, U, V, then a full-size alpha plane: a picture with see-through parts (PNG, GIF, WebP)
};

// One decoded picture in system memory. Holds the decoder's buffer until the last reference goes away,
// so a renderer can upload straight from it.
struct DecodedFrame {
    std::int64_t ptsNs = 0;      // presentation time from the start of the stream
    std::int64_t durationNs = 0; // nominal frame duration (from the stream's frame rate)
    int width = 0;
    int height = 0;
    PlaneLayout layout = PlaneLayout::Yuv420p;
    bool fullRange = false; // JPEG/PC range; most video is limited (16-235)
    bool bt601 = false;     // BT.601 matrix (SD content); otherwise BT.709
    const std::uint8_t* planes[4] = {};
    int strides[4] = {};
    std::shared_ptr<void> holder; // keeps the planes alive
};

struct StreamInfo {
    int width = 0;
    int height = 0;
    double frameRate = 0;
    std::int64_t durationNs = 0;
    std::string codec;
};

struct DecoderOptions {
    // "auto" (hardware where available, else software), "d3d11va" (Windows), "vaapi" (Linux),
    // "software" or "none".
    std::string hardware = "auto";
    int threads = 0; // software decoding threads; 0 = FFmpeg picks
};

// A picture file (PNG, JPEG, BMP, WebP, TIFF) by its extension. VideoDecoder::open shows one as a video that
// holds that picture for kStillDurationNs, so an image clip can be as long as wanted.
inline bool isStillImage(const std::string& path)
{
    const auto dot = path.find_last_of('.');
    if (dot == std::string::npos) return false;
    std::string ext = path.substr(dot + 1);
    std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return ext == "png" || ext == "jpg" || ext == "jpeg" || ext == "bmp" || ext == "webp" || ext == "tif" || ext == "tiff";
}
// An animated picture (GIF) by its extension. VideoDecoder::open decodes its frames once and plays them over
// and over, for as long as kStillDurationNs, so its clip can be any length.
inline bool isAnimatedPicture(const std::string& path)
{
    const auto dot = path.find_last_of('.');
    if (dot == std::string::npos) return false;
    std::string ext = path.substr(dot + 1);
    std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return ext == "gif";
}
inline constexpr std::int64_t kStillDurationNs = 24LL * 3600 * 1'000'000'000; // a day

// Sequential decoder for one video file: seek to a keyframe, then pull frames in order. Not thread-safe;
// FrameSource drives one from its own thread.
class VideoDecoder {
public:
    virtual ~VideoDecoder() = default;

    // Throws std::runtime_error if the file cannot be opened or has no decodable video.
    static std::unique_ptr<VideoDecoder> open(const std::string& path, const DecoderOptions& options = {});

    [[nodiscard]] virtual const StreamInfo& info() const = 0;
    // Which decoder runs, e.g. "h264 (d3d11va)" or "h264 (software, 16 threads)".
    [[nodiscard]] virtual std::string describe() const = 0;

    // Positions the decoder at the last keyframe at or before ptsNs. The next frames start there.
    virtual void seek(std::int64_t ptsNs) = 0;
    // The next frame in presentation order, or nullptr at the end of the stream. Frames that end at or
    // before keepFromNs come back with timing only (no planes, holder empty): seeking decodes forward from a
    // keyframe, and skipping the pixels of the frames it passes saves the hardware read-back.
    virtual std::shared_ptr<DecodedFrame> next(std::int64_t keepFromNs = INT64_MIN) = 0;
};

} // namespace camawesome::media
