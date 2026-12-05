// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "camawesome/core/Look.hpp"
#include "camawesome/plugins/Plugin.hpp"
#include "camawesome/plugins/Shape.hpp"

#include <vector>

namespace camawesome::plugins {

// What goes behind the picture when the look sets it in, on the 1920 x 1080 canvas: the background, top to
// bottom in thin bands for a gradient, then a soft shadow under where the picture sits. Nothing when the
// picture fills the frame.
inline void appendBackgroundShapes(std::vector<Shape>& out, const core::Look& look)
{
    if (look.padding <= 0) return;
    const auto colors = core::backgroundColors(look.background);
    Color top, bottom;
    if (!parseColor(colors[0], top) || !parseColor(colors[1], bottom)) return;
    // The bottom colour under everything, so the bands' antialiased edges never show black through.
    Shape base;
    base.kind = ShapeKind::Rect;
    base.w = 1920;
    base.h = 1080;
    base.fill = {bottom.r, bottom.g, bottom.b, 1};
    out.push_back(base);
    constexpr int kBands = 64;
    constexpr float kBand = 1080.0f / kBands;
    for (int i = 0; i < kBands; ++i) {
        const float k = (static_cast<float>(i) + 0.5f) / kBands;
        Shape s;
        s.kind = ShapeKind::Rect;
        s.x = 0;
        s.y = static_cast<float>(i) * kBand;
        s.w = 1920;
        s.h = i + 1 < kBands ? kBand * 2 : kBand; // overlap the next band, so no seams show
        s.fill = {top.r + (bottom.r - top.r) * k, top.g + (bottom.g - top.g) * k, top.b + (bottom.b - top.b) * k, 1};
        out.push_back(s);
    }
    if (!look.shadow) return;
    const auto r = look.inner();
    // Layers of a dark rounded rectangle, each larger and fainter: a shadow falling down and out.
    for (int i = 0; i < 6; ++i) {
        const float grow = 6.0f + 7.0f * static_cast<float>(i);
        Shape s;
        s.kind = ShapeKind::Rect;
        s.x = static_cast<float>(r[0]) - grow;
        s.y = static_cast<float>(r[1]) - grow + 18;
        s.w = static_cast<float>(r[2]) + 2 * grow;
        s.h = static_cast<float>(r[3]) + 2 * grow;
        s.radius = static_cast<float>(look.radius) + grow;
        s.fill = {0, 0, 0, 0.09f};
        out.push_back(s);
    }
}

} // namespace camawesome::plugins
