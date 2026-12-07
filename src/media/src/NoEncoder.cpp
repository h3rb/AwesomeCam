// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
// Builds without FFmpeg, or platforms without an encode path yet (Linux VA-API arrives with spike 3).
#include "awesomecam/media/GifWriter.hpp"
#include "awesomecam/media/Recording.hpp"
#include "awesomecam/media/Repair.hpp"
#include "awesomecam/media/VideoEncoder.hpp"

#include <stdexcept>

namespace awesomecam::media {

std::unique_ptr<VideoEncoder> createHardwareEncoder() { return nullptr; }
std::unique_ptr<Recording> createRecording(const std::string&, const RecordingOptions&) { return nullptr; }

std::unique_ptr<GifWriter> GifWriter::open(const std::string&, int, int, int)
{
    throw std::runtime_error("this build has no FFmpeg, so it cannot write GIFs");
}

RepairReport repairRecording(const std::string&, const std::string&)
{
    throw std::runtime_error("this build has no FFmpeg, so it cannot read recordings");
}

std::vector<ExtraVideo> extraVideoTracks(const std::string&)
{
    return {};
}

void extractTrack(const std::string&, int, const std::string&)
{
    throw std::runtime_error("this build has no FFmpeg, so it cannot read recordings");
}

} // namespace awesomecam::media
