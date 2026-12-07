// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "camawesome/core/CommandBus.hpp"
#include "camawesome/core/Faces.hpp"
#include "camawesome/render/Compositor.hpp"

#include <QColor>
#include <QRectF>
#include <QSize>

#include <array>
#include <memory>
#include <span>
#include <string>
#include <vector>

class QRhi;
class QRhiCommandBuffer;
class QRhiRenderTarget;
class QRhiResourceUpdateBatch;

namespace camawesome::render {

class ShapeRenderer;

// One draw of the filter shader (shaders/filter.frag) over the whole picture.
struct FilterPass {
    int kind = 0;               // the shader's kinds: filter.frag below 100, particles.frag from 100
    std::array<float, 24> p{};  // its settings, six vec4s
    bool lastOfFilter = false;  // the filter's mix applies here
    std::string code;           // a user shader's GLSL (kind kUserShaderKind)
    std::string image;          // the picture its iChannel1 reads, or empty
    double imageSeconds = 0;    // where an animated picture (GIF) is: seconds into the filter's clip
};

// The kind of a pass that runs a user shader (core::kDefaultUserShader shows the form).
inline constexpr int kUserShaderKind = 200;

// Compiles a user shader as the filter runs it: an empty string when it compiles, else the compiler's messages
// with line numbers counted in `code`. Safe on any thread; needs no GPU.
std::string checkUserShader(const std::string& code);

// Compiles user shaders (FilterPass::code) on a worker thread, for every graphics API, so the first frame that
// shows one does not wait for the compiler. Safe on any thread; already compiled ones are skipped.
void prepareUserShaders(const std::vector<std::string>& codes);

// A filter (core/Filters.hpp) as the passes that draw it, at `seconds` into its clip. `unit` is output pixels
// per canvas pixel, `aspect` the frame's width over its height.
std::vector<FilterPass> filterPasses(const core::Json& filter, double seconds, double unit, double aspect);

enum class FilterScope { Below, Above, Layer, Frame };

FilterScope filterScopeOf(const std::string& name);

// A filter clip on the playhead: where it sits and what it runs.
struct FilterStep {
    FilterScope scope = FilterScope::Below;
    int track = 0;   // its track's index
    int target = -1; // Layer: the video track it changes
    double seconds = 0; // into the clip
    double strength = 1; // its fade in and out
    std::vector<core::Json> filters; // normalized (core::normalizeFilter), in order
};

// The filter clips playing at `t` (nanoseconds) on a project's filter tracks. `trackKinds[i]` is track i's kind
// (to find a layer filter's video track); `hidden[i]` leaves a track's filters out.
struct FilterClip {
    int track = 0;
    std::int64_t startNs = 0;
    std::int64_t durationNs = 0;
    core::Json params; // scope, filters, fade
};
std::vector<FilterStep> filterStepsAt(std::span<const FilterClip> clips, std::span<const std::string> trackKinds, std::int64_t t);

// What a frame is drawn from, for Effects::render. The renderers must have been prepared against
// Effects::sceneTarget() in this frame. `layers` are as given to the compositor, in track order (blur regions
// over their track's layers); shapes (cursors and callouts) sit at `shapesTrack`, captions over everything.
struct SceneParts {
    ShapeRenderer* background = nullptr;
    Compositor* compositor = nullptr;
    ShapeRenderer* shapes = nullptr;
    ShapeRenderer* captions = nullptr;
    std::span<const Layer> layers;
    int shapesTrack = 1 << 20;
    QColor clear{0, 0, 0};
    QRectF frame;      // the exported frame's part of the target, in pixels (where filters apply)
    double unit = 1;   // output pixels per canvas pixel
    // Faces for user shaders (faceEyes, faceMouth): up to eight, each both eyes then both mouth corners, in uv
    // of the frame from its bottom left; all 0 for none (faceUniforms makes them).
    std::array<float, 64> faces{};
};

// A picture drawn at `rect` (pixels of the target) and the faces found in it (core::facesAt).
struct FaceLayer {
    QRectF rect;
    std::vector<core::FacePoints> faces;
};
// SceneParts::faces for the faces of `layers` (the later ones, drawn on top, first) in `frame`.
std::array<float, 64> faceUniforms(std::span<const FaceLayer> layers, QRectF frame);

// Full-screen filters: draws a frame through textures of its own so filter clips can change parts of it,
// then copies the result to the target. Lives on the render thread of the QRhi it was made with.
class Effects {
public:
    explicit Effects(QRhi* rhi);
    ~Effects();
    Effects(const Effects&) = delete;
    Effects& operator=(const Effects&) = delete;

    // The target to prepare the frame's renderers against: the size of `out`, in the format the textures use.
    QRhiRenderTarget* sceneTarget(QSize size);
    // Draws the frame with `steps` applied and writes it to `out`. `updates` (holding the renderers' uploads) is
    // submitted with the first pass.
    void render(QRhiCommandBuffer* cb, QRhiResourceUpdateBatch* updates, const SceneParts& parts, std::span<const FilterStep> steps,
                QRhiRenderTarget* out);

private:
    struct Resources;
    std::unique_ptr<Resources> res_;
};

} // namespace camawesome::render
