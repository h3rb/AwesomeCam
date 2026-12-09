// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
// Platforms without a camera backend (Windows: win/MfCamera.cpp, Linux: linux/V4l2Camera.cpp).
#include "awesomecam/capture/Camera.hpp"

namespace awesomecam::capture {

std::vector<CameraInfo> listCameras() { return {}; }
std::unique_ptr<CameraCapture> createCameraCapture() { return nullptr; }

} // namespace awesomecam::capture
