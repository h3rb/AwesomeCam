// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <rhi/qrhi.h>

#include <QSize>

#include <memory>

namespace canawesome::render {

// Motion blur by averaging: several moments of a frame are drawn one after another into scene(), each
// added into a half-float buffer with its weight, and the average is written to the output at the end.
// Lives on the thread of the QRhi it was made with. Sampling assumes a Y-down framebuffer (Direct3D, Metal,
// Vulkan), which is what the export uses.
class Accumulator {
public:
    Accumulator(QRhi* rhi, QSize size, QRhiTexture::Format sceneFormat);
    ~Accumulator();
    Accumulator(const Accumulator&) = delete;
    Accumulator& operator=(const Accumulator&) = delete;

    // Where to draw each moment (the same size and format as the output).
    [[nodiscard]] QRhiTextureRenderTarget* scene() const;
    // Adds what was just drawn into scene() with `weight` (the weights of one frame add up to 1). `first`
    // starts a new frame. Call in the same frame as the scene's pass, after it.
    void add(QRhiCommandBuffer* cb, float weight, bool first);
    // Writes the sum to `out`.
    void resolve(QRhiCommandBuffer* cb, QRhiRenderTarget* out);

private:
    struct Resources;
    QRhi* rhi_;
    QSize size_;
    std::unique_ptr<Resources> res_;
};

} // namespace canawesome::render
