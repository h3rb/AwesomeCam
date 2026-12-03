// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
// Builds without FFmpeg, or platforms without an encode path yet (Linux VA-API arrives with spike 3).
#include "camawesome/media/Recording.hpp"
#include "camawesome/media/VideoEncoder.hpp"

namespace camawesome::media {

std::unique_ptr<VideoEncoder> createHardwareEncoder() { return nullptr; }
std::unique_ptr<Recording> createRecording(const std::string&) { return nullptr; }

} // namespace camawesome::media
