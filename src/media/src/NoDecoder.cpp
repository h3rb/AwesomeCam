// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
// Builds without FFmpeg (AWESOMECAM_WITH_FFMPEG=OFF) cannot decode video.
#include "awesomecam/media/VideoDecoder.hpp"

#include <stdexcept>

namespace awesomecam::media {

std::unique_ptr<VideoDecoder> VideoDecoder::open(const std::string& path, const DecoderOptions&)
{
    throw std::runtime_error("cannot open " + path + ": this build has no FFmpeg (AWESOMECAM_WITH_FFMPEG=OFF)");
}

} // namespace awesomecam::media

#include "awesomecam/media/AudioReader.hpp"

namespace awesomecam::media {

std::unique_ptr<AudioReader> AudioReader::open(const std::string& path, int, int)
{
    throw std::runtime_error("cannot open " + path + ": this build has no FFmpeg (AWESOMECAM_WITH_FFMPEG=OFF)");
}

} // namespace awesomecam::media
