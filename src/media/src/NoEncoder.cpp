// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
// Builds without FFmpeg, or platforms without an encode path yet (Linux VA-API arrives with spike 3).
#include "camawesome/media/Recording.hpp"
#include "camawesome/media/Repair.hpp"
#include "camawesome/media/VideoEncoder.hpp"

#include <stdexcept>

namespace camawesome::media {

std::unique_ptr<VideoEncoder> createHardwareEncoder() { return nullptr; }
std::unique_ptr<Recording> createRecording(const std::string&) { return nullptr; }

RepairReport repairRecording(const std::string&, const std::string&)
{
    throw std::runtime_error("this build has no FFmpeg, so it cannot read recordings");
}

} // namespace camawesome::media
