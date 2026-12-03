// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
// Platforms without a camera backend yet (Linux: V4L2 or the camera portal, after the Windows recorder).
#include "camawesome/capture/Camera.hpp"

namespace camawesome::capture {

std::vector<CameraInfo> listCameras() { return {}; }
std::unique_ptr<CameraCapture> createCameraCapture() { return nullptr; }

} // namespace camawesome::capture
