// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <functional>
#include <string>
#include <vector>

namespace awesomecam::vision {

// A face in a picture, all as parts of the picture's width and height (0..1, y down): its box and five points,
// the eyes and the mouth's corners ordered left to right as seen.
struct Face {
    float x = 0, y = 0, w = 0, h = 0;
    float eyeA[2]{}, eyeB[2]{}, nose[2]{}, mouthA[2]{}, mouthB[2]{};
    float score = 0;
};

// The faces at one moment of a video, `at` seconds from its start.
struct FaceSample {
    double at = 0;
    std::vector<Face> faces;
};

// Whether this build can find faces, and why not when it cannot.
bool facesAvailable();
std::string facesUnavailableReason();

// The face finder (YuNet) on the CPU. Throws std::runtime_error when the model cannot be loaded.
class FaceFinder {
public:
    explicit FaceFinder(const std::string& modelPath, int threads = 2);
    ~FaceFinder();
    FaceFinder(const FaceFinder&) = delete;
    FaceFinder& operator=(const FaceFinder&) = delete;

    // Faces in a picture of `width` x `height` pixels, 3 bytes a pixel in blue, green, red order, strongest first.
    std::vector<Face> find(const std::uint8_t* bgr, int width, int height, int stride, float minScore = 0.6f);

private:
    struct Impl;
    Impl* impl_ = nullptr;
};

// Decodes `path` from `from` to `to` seconds and finds faces every `step` seconds. `progress` gets 0..1 and
// returns false to stop early (what was found so far comes back). Throws std::runtime_error on a bad file.
std::vector<FaceSample> findFacesInVideo(const std::string& modelPath, const std::string& path, double from, double to, double step,
                                         const std::function<bool(double)>& progress = {});

} // namespace awesomecam::vision
