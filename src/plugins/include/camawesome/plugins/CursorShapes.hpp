// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "camawesome/core/Cursor.hpp"
#include "camawesome/plugins/Shape.hpp"

#include <algorithm>
#include <cmath>
#include <vector>

namespace camawesome::plugins {

// The cursor spotlight: a clear circle this many canvas units across the middle of its soft edge, and the
// edge's width, in steps of rings; each step's dim together make about 60% black outside.
constexpr float kSpotlightRadius = 170;
constexpr float kSpotlightSoftness = 60;
constexpr int kSpotlightSteps = 16;
constexpr float kSpotlightStepAlpha = 0.0556f;

// The recorded cursor as shapes: an optional spotlight (everything dimmed but a circle round the pointer),
// an optional highlight disc, then click rings, under a white arrow with a dark outline. Positions are canvas
// units of the recording; `layerX/Y/W/H` is where that recording is drawn on the canvas (render::placeTrack),
// so a picture-in-picture recording's cursor stays on it.
inline void appendCursorShapes(std::vector<Shape>& out, const core::CursorState& cursor,
                               const std::vector<core::ClickRing>& rings, const core::CursorStyle& style,
                               float layerX = 0, float layerY = 0, float layerW = 1920, float layerH = 1080,
                               double aspect = 16.0 / 9.0)
{
    // The recording sits in its layer at its own shape (render::fitAspect), centred: map into that part.
    const float k = static_cast<float>(std::max(layerW / core::kCanvasWidth, layerH / core::kCanvasHeight) * style.scale);
    if (aspect > 0 && layerW > 0 && layerH > 0) {
        const double own = static_cast<double>(layerW) / layerH;
        if (aspect > own) {
            const auto h = static_cast<float>(layerW / aspect);
            layerY += (layerH - h) / 2;
            layerH = h;
        } else if (aspect < own) {
            const auto w = static_cast<float>(layerH * aspect);
            layerX += (layerW - w) / 2;
            layerW = w;
        }
    }
    const auto mapX = [&](double x) { return static_cast<float>(layerX + x / core::kCanvasWidth * layerW); };
    const auto mapY = [&](double y) { return static_cast<float>(layerY + y / core::kCanvasHeight * layerH); };

    if (style.spotlight && cursor.visible) {
        // Rings whose inside edges step outward and whose outside edges reach past any canvas: together a dim
        // everywhere but round the pointer, with a soft edge (each ring adds a little more of the dim).
        const float unit = static_cast<float>(std::max(layerW / core::kCanvasWidth, layerH / core::kCanvasHeight));
        const float reach = 4 * static_cast<float>(core::kCanvasWidth + core::kCanvasHeight) * std::max(unit, 1.0f);
        for (int i = 0; i < kSpotlightSteps; ++i) {
            const float inner = (kSpotlightRadius + kSpotlightSoftness * (static_cast<float>(i) / (kSpotlightSteps - 1) - 0.5f)) * unit;
            Shape s;
            s.kind = ShapeKind::Ellipse;
            const float mid = inner + reach / 2;
            s.x = mapX(cursor.x) - mid;
            s.y = mapY(cursor.y) - mid;
            s.w = s.h = 2 * mid;
            s.stroke = {0, 0, 0, kSpotlightStepAlpha};
            s.strokeWidth = reach;
            out.push_back(s);
        }
    }
    if (style.highlight && cursor.visible) {
        // Centred a little below and right of the tip, so the arrow sits in the middle of it.
        const float radius = 34 * k;
        Shape s;
        s.kind = ShapeKind::Ellipse;
        s.x = mapX(cursor.x) + 6 * k - radius;
        s.y = mapY(cursor.y) + 9 * k - radius;
        s.w = s.h = 2 * radius;
        s.fill = {1.0f, 0.86f, 0.2f, 0.38f};
        s.stroke = {1.0f, 0.86f, 0.2f, 0.6f};
        s.strokeWidth = 2 * k;
        out.push_back(s);
    }
    if (style.rings) {
        for (const core::ClickRing& r : rings) {
            const float p = static_cast<float>(r.progress);
            const float radius = (10 + 30 * p) * k;
            Shape s;
            s.kind = ShapeKind::Ellipse;
            s.x = mapX(r.x) - radius;
            s.y = mapY(r.y) - radius;
            s.w = s.h = 2 * radius;
            s.fill = {1.0f, 0.78f, 0.2f, 0.25f};
            s.stroke = {1.0f, 0.78f, 0.2f, 1.0f};
            s.strokeWidth = 4 * k;
            s.opacity = 1 - p * p;
            out.push_back(s);
        }
    }
    if (!cursor.visible) return;

    // An arrow 26 units tall with its tip on the point: a head and a tail, drawn twice, first in a thick dark
    // stroke for the outline, then filled white over it.
    const float ox = mapX(cursor.x), oy = mapY(cursor.y);
    const auto px = [&](float x) { return ox + x * k; };
    const auto py = [&](float y) { return oy + y * k; };
    constexpr float kTailAngle = 67.6f; // degrees, from the notch down and to the right
    const float tailCx = 8.6f, tailCy = 19.6f, tailLen = 9.5f, tailW = 3.6f;
    for (int pass = 0; pass < 2; ++pass) {
        const bool outline = pass == 0;
        const Color white{1, 1, 1, 1};
        const Color dark{0.08f, 0.08f, 0.1f, 1};
        Shape head;
        head.kind = ShapeKind::Triangle;
        head.x = px(0);
        head.y = py(0);
        head.x2 = px(0);
        head.y2 = py(21);
        head.x3 = px(15);
        head.y3 = py(15.5f);
        head.fill = outline ? dark : white;
        if (outline) {
            head.stroke = dark;
            head.strokeWidth = 3 * k;
        }
        Shape tail;
        tail.kind = ShapeKind::Rect;
        tail.w = tailLen * k;
        tail.h = tailW * k;
        tail.x = px(tailCx) - tail.w / 2;
        tail.y = py(tailCy) - tail.h / 2;
        tail.rotation = kTailAngle;
        tail.fill = head.fill;
        if (outline) {
            tail.stroke = dark;
            tail.strokeWidth = 3 * k;
        }
        out.push_back(head);
        out.push_back(tail);
    }
}

} // namespace camawesome::plugins
