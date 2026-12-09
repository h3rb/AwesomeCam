// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "canawesome/core/CommandBus.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace canawesome::core {

// Faces found in a video clip (faces.find), kept in its params as "faces": samples [at, then 12 numbers a face]
// with `at` in seconds of the source and each face as parts of the picture (0..1, y down):
//   x, y, w, h (its box), the two eyes and the two mouth corners (x, y each), left to right as seen.
inline constexpr std::size_t kFaceNumbers = 12;
// The most faces a face effect follows at once.
inline constexpr std::size_t kMaxTrackedFaces = 8;

using FacePoints = std::array<float, kFaceNumbers>;

// The faces at `at` seconds of the source: the samples on either side blended when they hold as many faces,
// else the nearer one; none further than `hold` seconds from a sample.
inline std::vector<FacePoints> facesAt(const Json& params, double at, double hold = 0.6)
{
    std::vector<FacePoints> out;
    if (!params.is_object() || !params.contains("faces") || !params["faces"].is_array()) return out;
    const Json& s = params["faces"];
    if (s.empty()) return out;
    const auto timeOf = [&](std::size_t i) { return s[i].is_array() && !s[i].empty() ? s[i][0].get<double>() : 0.0; };
    // The first sample after `at`.
    std::size_t hi = 0, lo = 0, n = s.size();
    {
        std::size_t a = 0, b = n;
        while (a < b) {
            const std::size_t m = (a + b) / 2;
            if (timeOf(m) <= at) a = m + 1;
            else b = m;
        }
        hi = a;
    }
    const auto facesOf = [&](std::size_t i) {
        std::vector<FacePoints> f;
        const Json& row = s[i];
        for (std::size_t k = 1; k + kFaceNumbers <= row.size() && f.size() < kMaxTrackedFaces; k += kFaceNumbers) {
            FacePoints p{};
            for (std::size_t j = 0; j < kFaceNumbers; ++j) p[j] = row[k + j].get<float>();
            f.push_back(p);
        }
        return f;
    };
    if (hi == 0) {
        if (timeOf(0) - at > hold) return out;
        return facesOf(0);
    }
    lo = hi - 1;
    if (hi == n) {
        if (at - timeOf(lo) > hold) return out;
        return facesOf(lo);
    }
    const double t0 = timeOf(lo), t1 = timeOf(hi);
    auto a = facesOf(lo), b = facesOf(hi);
    if (at - t0 > hold && t1 - at > hold) return out;
    if (a.size() != b.size() || t1 - t0 > 2 * hold) return at - t0 <= t1 - at ? a : b;
    const auto k = static_cast<float>(std::clamp((at - t0) / std::max(t1 - t0, 1e-6), 0.0, 1.0));
    // Pair each face with the nearest one in the next sample.
    for (auto& f : a) {
        const FacePoints* best = nullptr;
        float bestD = 1e9f;
        for (const auto& g : b) {
            const float d = std::hypot(f[0] + f[2] / 2 - g[0] - g[2] / 2, f[1] + f[3] / 2 - g[1] - g[3] / 2);
            if (d < bestD) bestD = d, best = &g;
        }
        if (best != nullptr && bestD < 0.25f)
            for (std::size_t j = 0; j < kFaceNumbers; ++j) f[j] += ((*best)[j] - f[j]) * k;
    }
    return a;
}

} // namespace canawesome::core
