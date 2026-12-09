// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

// 3D models on the canvas: a model clip (the built-in "model" overlay plugin) draws a .obj or .stl file,
// turning in place. The model is drawn on the CPU into a picture, which the shape renderer puts on the frame
// like text; no 3D pipeline is needed for a lit, solid model.

#include <QColor>
#include <QImage>

#include <array>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace canawesome::render {

struct Mesh {
    std::vector<std::array<float, 3>> vertices; // centred on the model's middle, upright is +y
    std::vector<std::array<std::uint32_t, 3>> triangles;
    float radius = 1; // of the sphere around it, from the middle
};

// The most triangles a model may have.
constexpr std::size_t kMaxModelTriangles = 500000;

// Reads a Wavefront .obj (vertices and faces; materials are ignored) or an .stl (binary or text). STL files
// are Z-up and are turned to Y-up. Throws std::runtime_error with a reason when the file cannot be used.
Mesh loadMesh(const std::string& path);

// The mesh in `path`, read once and kept (thread-safe); null when it cannot be read (`error` says why).
std::shared_ptr<const Mesh> cachedMesh(const std::string& path, std::string* error = nullptr);

// Draws `mesh` into a square picture `pixels` across (premultiplied RGBA, transparent around it): turned by
// `turn` degrees about its upright axis, then tilted `tilt` degrees toward the viewer, lit from the upper left.
QImage drawMesh(const Mesh& mesh, int pixels, float turn, float tilt, QColor color);

} // namespace canawesome::render
