// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "camawesome/core/Crop.hpp"
#include "camawesome/core/Keyframes.hpp"
#include "camawesome/core/Transitions.hpp"
#include "camawesome/render/Compositor.hpp"

#include <QPointF>
#include <QSizeF>

#include <algorithm>
#include <array>
#include <cstddef>
#include <string>

namespace camawesome::render {

// Where a track's frame sits on the canvas, until clips carry their own transforms: track 0 fills the
// frame, the others are picture-in-picture tiles a third of the width in the corners, slightly rotated and
// translucent. The preview and the export both use this, so an export looks like the preview.
inline Layer placeTrack(std::size_t index, QSizeF canvas, QPointF origin = {})
{
    Layer l;
    if (index == 0) {
        l.rect = QRectF(origin, canvas);
        return l;
    }
    const double w = canvas.width() / 3.0;
    const double h = canvas.height() / 3.0;
    const double m = canvas.width() / 40.0;
    static constexpr std::array<std::array<double, 2>, 3> corners = {{{1, 0}, {1, 1}, {0, 1}}};
    const auto& c = corners[(index - 1) % 3];
    l.rect = QRectF(origin.x() + (c[0] > 0 ? canvas.width() - w - m : m), origin.y() + (c[1] > 0 ? canvas.height() - h - m : m),
                    w, h);
    l.opacity = 0.85f;
    l.rotationDeg = index == 2 ? -4.0f : 0.0f;
    return l;
}

// A layer cut down to its clip's crop: the part kept stays where it was in the whole picture, and only
// that part of the frame is sampled. After motion and transitions, which move and scale the whole picture
// about its centre; the crop goes along with it.
inline void applyCrop(Layer& l, const core::Crop& c)
{
    if (c.none()) return;
    const auto k = c.kept();
    l.rect = QRectF(l.rect.x() + k[0] * l.rect.width(), l.rect.y() + k[1] * l.rect.height(), k[2] * l.rect.width(), k[3] * l.rect.height());
    l.source = QRectF(k[0], k[1], k[2], k[3]);
}

// A layer drawn in its clip's shape (core::shapeOf): rounded corners, or the middle square as a circle.
// After applyCrop, so a circle is cut from what the crop left.
inline void applyShape(Layer& l, const std::string& shape)
{
    const double w = l.rect.width(), h = l.rect.height();
    if (w <= 0 || h <= 0) return;
    if (shape == "rounded") {
        l.radius = static_cast<float>(std::min(w, h) * 0.08);
    } else if (shape == "circle") {
        const double side = std::min(w, h);
        const double fx = (w - side) / 2 / w, fy = (h - side) / 2 / h;
        l.source = QRectF(l.source.x() + fx * l.source.width(), l.source.y() + fy * l.source.height(),
                          l.source.width() * side / w, l.source.height() * side / h);
        l.rect = QRectF(l.rect.x() + (w - side) / 2, l.rect.y() + (h - side) / 2, side, side);
        l.radius = static_cast<float>(side / 2);
    }
}

// A layer moved by its clip's keyframes at one moment. `unit` is output pixels per canvas pixel.
inline void applyMotion(Layer& l, const core::Motion& m, double unit)
{
    const QPointF centre = l.rect.center() + QPointF(m.x * unit, m.y * unit);
    const QSizeF size = l.rect.size() * m.scale;
    l.rect = QRectF(centre.x() - size.width() / 2, centre.y() - size.height() / 2, size.width(), size.height());
    l.opacity = static_cast<float>(l.opacity * std::clamp(m.opacity, 0.0, 1.0));
    l.rotationDeg = static_cast<float>(l.rotationDeg + m.rotation);
}

// A layer as a transition shows it at one moment: moved by whole canvases, scaled about its centre, faded.
inline void applyTransition(Layer& l, const core::TransitionLook& look, QSizeF canvas)
{
    const QPointF centre = l.rect.center() + QPointF(look.dx * canvas.width(), look.dy * canvas.height());
    const QSizeF size = l.rect.size() * look.scale;
    l.rect = QRectF(centre.x() - size.width() / 2, centre.y() - size.height() / 2, size.width(), size.height());
    l.opacity = static_cast<float>(l.opacity * look.opacity);
}

} // namespace camawesome::render
