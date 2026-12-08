// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <algorithm>
#include <cstddef>
#include <string>
#include <vector>

namespace awesomecam::plugins {

// What a plugin draws: plain vector shapes and text in canvas pixels (1920 x 1080, top-left origin).
// The compositor draws them on the GPU; plugins never touch pixels, files or the graphics API.
enum class ShapeKind {
    Rect,     // x, y, w, h, radius (corner), rotation
    Ellipse,  // x, y, w, h (bounding box), rotation
    Line,     // x, y to x2, y2, strokeWidth thick, round caps, drawn in stroke (or fill) colour
    Triangle, // x, y / x2, y2 / x3, y3
    Text,     // anchored at x, y (baseline), size, align, drawn in fill colour, in `font` if given
    Model,    // a 3D model file (`model`: .obj or .stl) centred on x, y, `size` canvas pixels across, turned by
              // rotation (degrees about its upright axis) and tilted by `tilt` (degrees), lit, in fill colour
    Image,    // a picture file (`model` holds its path: .png, .jpg, .webp ...) filling x, y, w, h (a background)
};

struct Color {
    float r = 0, g = 0, b = 0, a = 0; // straight alpha, 0..1
};

struct Shape {
    ShapeKind kind = ShapeKind::Rect;
    float x = 0, y = 0, w = 0, h = 0;
    float x2 = 0, y2 = 0, x3 = 0, y3 = 0;
    float radius = 0;
    float rotation = 0; // degrees, about the shape's centre (rect, ellipse)
    Color fill;
    Color stroke;
    float strokeWidth = 0;
    float opacity = 1;
    std::string text;
    float size = 32;        // text size in canvas pixels
    int align = 0;          // text: -1 left, 0 centre, 1 right
    bool bold = false;
    // Text: a font family, or a .ttf or .otf file the host loads. Empty: the default font.
    std::string font;
    // Model: the model file; tilt in degrees (toward the viewer).
    std::string model;
    float tilt = 0;
};

// Overlay clips (callouts, annotations, a plugin's clip) fade out over their last kOverlayFadeOutSeconds
// instead of vanishing: the host turns down what the plugin drew at that moment. Plugins animate their own
// way in; the way out is the host's, so every plugin gets it. A clip shorter than twice this does not fade.
constexpr double kOverlayFadeOutSeconds = 0.3;

// Fades shapes[from...] for a clip with `remaining` seconds left of its `duration`.
inline void fadeOverlayOut(std::vector<Shape>& shapes, std::size_t from, double remaining, double duration)
{
    if (duration < 2 * kOverlayFadeOutSeconds || remaining >= kOverlayFadeOutSeconds) return;
    const auto k = static_cast<float>(std::clamp(remaining / kOverlayFadeOutSeconds, 0.0, 1.0));
    for (std::size_t i = from; i < shapes.size(); ++i) shapes[i].opacity *= k;
}

} // namespace awesomecam::plugins
