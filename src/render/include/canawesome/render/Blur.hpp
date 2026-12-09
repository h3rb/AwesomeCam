// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "canawesome/render/Compositor.hpp"

#include <QRectF>

#include <cstddef>
#include <vector>

namespace canawesome::render {

// A blur clip at one moment: the rectangle to hide on the 1920 x 1080 canvas, and its block size in canvas
// pixels.
struct BlurRegion {
    QRectF rect;
    double block = 24;
    int track = 0; // its annotation's track
};

// Draws each region over the picture: every layer under it again, pixelated and only inside the region.
// `canvas` is where the 1920 x 1080 canvas lands in output pixels; call before zooming the layers, which
// then carry their masks along.
inline void addBlurLayers(std::vector<Layer>& layers, const std::vector<BlurRegion>& regions, QRectF canvas)
{
    const double unit = canvas.width() / 1920.0;
    const std::size_t count = layers.size();
    for (const BlurRegion& b : regions) {
        const QRectF out(canvas.x() + b.rect.x() * unit, canvas.y() + b.rect.y() * unit, b.rect.width() * unit, b.rect.height() * unit);
        for (std::size_t i = 0; i < count; ++i) {
            const Layer& l = layers[i];
            const QRectF hit = out.intersected(l.rect);
            if (hit.isEmpty() || l.rect.width() <= 0 || l.rect.height() <= 0) continue;
            Layer copy = l;
            copy.mask = QRectF((hit.x() - l.rect.x()) / l.rect.width(), (hit.y() - l.rect.y()) / l.rect.height(),
                               hit.width() / l.rect.width(), hit.height() / l.rect.height());
            copy.pixelate = static_cast<float>(b.block * unit);
            copy.track = b.track;
            layers.push_back(copy);
        }
    }
}

} // namespace canawesome::render
