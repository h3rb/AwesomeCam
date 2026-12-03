// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
// Platform-neutral screen capture interface. Backends: Windows.Graphics.Capture (Windows),
// xdg-desktop-portal + PipeWire (Linux, spike 3). Qt-free so the recorder process and CLI use it directly.
#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace camawesome::capture {

struct Rect {
    int x = 0;
    int y = 0;
    int width = 0;
    int height = 0;
    [[nodiscard]] bool empty() const { return width <= 0 || height <= 0; }
};

struct DisplayInfo {
    int index = 0;            // stable for the session, used on the command line
    std::string name;         // OS device name, e.g. \\.\DISPLAY1
    Rect bounds;              // virtual-desktop coordinates, physical pixels
    double refreshHz = 0.0;   // current mode; caps how many frames the compositor can deliver
    bool primary = false;
    std::uintptr_t nativeHandle = 0; // HMONITOR on Windows
};

struct WindowInfo {
    std::uintptr_t nativeHandle = 0; // HWND on Windows
    std::string title;
};

enum class TargetKind { Display, Window };

struct CaptureOptions {
    TargetKind kind = TargetKind::Display;
    int displayIndex = 0;
    std::uintptr_t window = 0;
    Rect region;              // crop inside the target, empty = whole target. Applied on the GPU by the consumer.
    int maxFps = 120;         // frames arriving faster than this are skipped, not counted as drops
    bool drawCursor = false;  // off by default: the cursor is recorded as data and drawn by the editor
};

// Where a frame's pixels live. The consumer must match the backend's device.
enum class NativeKind { D3D11Texture, DmaBuf };

// Valid only for the duration of the callback. Consumers copy what they need on the GPU.
struct VideoFrame {
    std::int64_t timestampNs = 0; // monotonic clock shared with InputRecorder (QPC on Windows)
    std::uint64_t index = 0;      // delivered-frame counter
    int width = 0;
    int height = 0;
    NativeKind kind = NativeKind::D3D11Texture;
    void* texture = nullptr;      // ID3D11Texture2D* (BGRA8), owned by the backend
    Rect crop;                    // region to keep, already clipped to the frame
};

using FrameCallback = std::function<void(const VideoFrame&)>;

class ScreenCapture {
public:
    virtual ~ScreenCapture() = default;
    // Native device the frames live on (ID3D11Device* on Windows). Encoders share it for zero-copy.
    [[nodiscard]] virtual void* device() const = 0;
    // Frames arrive on a backend thread. Throws std::runtime_error when the target cannot be captured.
    virtual void start(const CaptureOptions& options, FrameCallback onFrame) = 0;
    virtual void stop() = 0;
};

[[nodiscard]] std::vector<DisplayInfo> listDisplays();
[[nodiscard]] std::vector<WindowInfo> listWindows();
[[nodiscard]] bool captureSupported();
// nullptr when the platform has no backend yet.
[[nodiscard]] std::unique_ptr<ScreenCapture> createScreenCapture();

// Monotonic nanoseconds on the same clock as VideoFrame::timestampNs.
[[nodiscard]] std::int64_t monotonicNowNs();

// Cursor and click data for auto-zoom and cursor effects, recorded beside the video.
struct InputEvent {
    enum class Type : std::uint8_t { Move, ButtonDown, ButtonUp, Wheel };
    Type type = Type::Move;
    std::int64_t timestampNs = 0;
    int x = 0;                // virtual-desktop pixels
    int y = 0;
    int button = 0;           // 1 left, 2 right, 3 middle, 4/5 extra
    int wheelDelta = 0;
};

class InputRecorder {
public:
    virtual ~InputRecorder() = default;
    virtual void start() = 0;
    virtual void stop() = 0;
    // Takes everything recorded since the last call. Thread-safe.
    [[nodiscard]] virtual std::vector<InputEvent> drain() = 0;
};

[[nodiscard]] std::unique_ptr<InputRecorder> createInputRecorder();

} // namespace camawesome::capture
