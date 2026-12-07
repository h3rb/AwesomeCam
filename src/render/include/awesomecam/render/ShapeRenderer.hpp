// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "awesomecam/plugins/Shape.hpp"

#include <QRect>
#include <QRectF>
#include <QSize>

#include <cstdint>
#include <memory>
#include <span>

class QRhi;
class QRhiCommandBuffer;
class QRhiRenderTarget;
class QRhiResourceUpdateBatch;

namespace awesomecam::render {

// Draws plugin shapes (plugins::Shape, in 1920 x 1080 canvas pixels) on the GPU. Rectangles, ellipses,
// lines and triangles are instanced quads filled by signed-distance functions, so they stay sharp and
// anti-aliased at any scale; consecutive ones go out in one draw call. Text is laid out by Qt once per
// string and size step, cached as a texture, and drawn as a quad.
class ShapeRenderer {
public:
    explicit ShapeRenderer(QRhi* rhi);
    ~ShapeRenderer();
    ShapeRenderer(const ShapeRenderer&) = delete;
    ShapeRenderer& operator=(const ShapeRenderer&) = delete;

    // Before the render pass. `canvas` is where the 1920 x 1080 canvas lands, in output pixels.
    void prepare(QRhiResourceUpdateBatch* updates, QRhiRenderTarget* target, std::span<const plugins::Shape> shapes,
                 QRectF canvas);
    // Inside the render pass.
    void draw(QRhiCommandBuffer* cb, QSize outputPixels);
    // Draws only inside this rectangle (output pixels); empty: the whole output. For a zoomed picture that
    // must stay inside the preview's letterbox.
    void setClip(QRect clip) { clip_ = clip; }

    [[nodiscard]] std::uint64_t textRasterized() const { return textRasterized_; }
    [[nodiscard]] std::size_t lastDrawCalls() const { return lastDrawCalls_; }

private:
    QRect clip_;
    struct Impl;
    std::unique_ptr<Impl> d_;
    std::uint64_t textRasterized_ = 0;
    std::size_t lastDrawCalls_ = 0;
};

} // namespace awesomecam::render
