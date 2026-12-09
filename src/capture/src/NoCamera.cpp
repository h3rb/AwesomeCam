// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
// Platforms without a camera backend (Windows: win/MfCamera.cpp, Linux: linux/V4l2Camera.cpp).
#include "canawesome/capture/Camera.hpp"

namespace canawesome::capture {

std::vector<CameraInfo> listCameras() { return {}; }
std::unique_ptr<CameraCapture> createCameraCapture() { return nullptr; }

} // namespace canawesome::capture
