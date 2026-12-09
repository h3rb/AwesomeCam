// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "canawesome/media/VideoDecoder.hpp"

#include <QRect>
#include <QRectF>
#include <QSize>

#include <array>
#include <cstdint>
#include <memory>
#include <span>
#include <vector>

class QRhi;
class QRhiCommandBuffer;
class QRhiRenderTarget;
class QRhiResourceUpdateBatch;

namespace canawesome::render {

// One picture on the canvas, bottom to top in the order given.
struct Layer {
    std::shared_ptr<const media::DecodedFrame> frame;
    QRectF rect;            // where the frame lands, in output pixels (top-left origin)
    float rotationDeg = 0;  // about the rect's centre
    float opacity = 1;
    float radius = 0;       // rounded corners, output pixels
    // Pixelate: blocks this many output pixels across, drawn only inside `mask` (the layer's own 0..1
    // coordinates; empty: everywhere). A blur region is the same frame drawn again with both set.
    float pixelate = 0;
    QRectF mask;
    // The part of the frame shown, in the frame's 0..1 coordinates (a crop); the whole frame by default.
    QRectF source{0, 0, 1, 1};
    // A line just inside the edge, following the corners: red, green, blue (0..1) and width in output pixels.
    std::array<float, 4> border{0, 0, 0, 0};
    // A colour taken out (core::ChromaKey): its Cb and Cr, tolerance and softness (tolerance 0: none).
    std::array<float, 4> chromaKey{0, 0, 0, 0};
    // Colour adjustment (core::ColorAdjust): brightness, contrast, saturation, and 1 when on.
    std::array<float, 4> adjust{0, 0, 0, 0};
    // The project track it comes from (its index): filters (Effects.hpp) pick layers by it. Blur regions
    // take the track of their annotation.
    int track = 0;
    // Stretched across and down about its centre by fitToFrame, after the picture is fitted to its place.
    std::array<double, 2> stretch{1, 1};
    // Each corner pulled off its place (top-left, top-right, bottom-right, bottom-left; x then y) as fractions
    // of rect's size before the rotation: drawn as that four-sided shape, in perspective. All 0: the rect.
    std::array<float, 8> warp{};
    // A wipe (core::wipePatterns): its pattern (from 1; 0: none), how far it has gone (0..1) and the softness
    // of its edge: the layer shows only where the pattern has reached.
    std::array<float, 4> wipe{0, 0, 0, 0};
};

// Draws decoded frames as layers with the GPU: uploads each new frame's planes once, converts YUV to RGB
// in the fragment shader and blends with premultiplied alpha. Lives on the render thread; all calls take
// the QRhi it was made with.
class Compositor {
public:
    explicit Compositor(QRhi* rhi);
    ~Compositor();
    Compositor(const Compositor&) = delete;
    Compositor& operator=(const Compositor&) = delete;

    // Before the render pass: queue texture uploads and uniform updates for these layers.
    void prepare(QRhiResourceUpdateBatch* updates, QRhiRenderTarget* target, std::span<const Layer> layers);
    // Inside the render pass: draw the layers prepared last.
    void draw(QRhiCommandBuffer* cb, QSize outputPixels);
    // Only layers [first, first + count) of those prepared last.
    void draw(QRhiCommandBuffer* cb, QSize outputPixels, std::size_t first, std::size_t count);
    // Draws only inside this rectangle (output pixels); empty: the whole output. For a zoomed picture that
    // must stay inside the preview's letterbox.
    void setClip(QRect clip) { clip_ = clip; }

    // Bytes of plane data uploaded so far.
    [[nodiscard]] std::uint64_t uploadedBytes() const { return uploadedBytes_; }
    // Frames uploaded so far (a frame shown on several refreshes counts once).
    [[nodiscard]] std::uint64_t uploadedFrames() const { return uploadedFrames_; }

private:
    QRect clip_;
    struct Slot;
    void ensurePipeline(QRhiRenderTarget* target);

    QRhi* rhi_;
    std::vector<std::unique_ptr<Slot>> slots_;
    std::size_t active_ = 0;
    struct Resources;
    std::unique_ptr<Resources> res_;
    std::uint64_t uploadedBytes_ = 0;
    std::uint64_t uploadedFrames_ = 0;
};

} // namespace canawesome::render
