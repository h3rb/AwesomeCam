// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
// Webcam pixels to BGRX and the choice of camera mode, for the V4L2 backend. Kept apart from the device
// code so tests can run them without a camera.
#pragma once

#include <cstddef>
#include <cstdint>
#include <string>
#include <vector>

namespace canawesome::capture::linux_detail {

// What a webcam sends, as far as we read it.
enum class CameraPixel { YUYV, UYVY, NV12, MJPG };

[[nodiscard]] const char* cameraPixelName(CameraPixel p);

// One way the camera can run.
struct CameraModeCandidate {
    int width = 0;
    int height = 0;
    double fps = 0;
    CameraPixel pixel = CameraPixel::YUYV;
    std::uint32_t intervalNum = 1; // the frame interval to ask the driver for (seconds = num / den)
    std::uint32_t intervalDen = 30;
};

// The mode closest to the wanted size, then rate. Uncompressed wins a tie (no decode); MJPG wins over a
// mode that misses: most USB 2 cameras offer 1080p30 only as MJPG. -1 when there are none.
[[nodiscard]] int pickCameraMode(const std::vector<CameraModeCandidate>& modes, int wantWidth, int wantHeight, double wantFps);

// Converts one camera frame to BGRX (DRM_FORMAT_XRGB8888 in memory: B, G, R, X bytes). YUYV, UYVY and
// NV12 are taken as BT.601 limited range, as UVC cameras send them. srcStride: bytes per row of the
// packed or luma plane (NV12's chroma plane follows the luma plane at the same stride). MJPG ignores it.
// Returns false when the data is short or does not decode to width x height.
[[nodiscard]] bool convertToBgrx(CameraPixel pixel, const std::uint8_t* src, std::size_t size, int width, int height,
                                 int srcStride, std::uint8_t* dst, int dstStride, std::string* error = nullptr);

} // namespace canawesome::capture::linux_detail
