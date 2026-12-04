// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
// Builds without FFmpeg (CAMAWESOME_WITH_FFMPEG=OFF) cannot decode video.
#include "camawesome/media/VideoDecoder.hpp"

#include <stdexcept>

namespace camawesome::media {

std::unique_ptr<VideoDecoder> VideoDecoder::open(const std::string& path, const DecoderOptions&)
{
    throw std::runtime_error("cannot open " + path + ": this build has no FFmpeg (CAMAWESOME_WITH_FFMPEG=OFF)");
}

} // namespace camawesome::media

#include "camawesome/media/AudioReader.hpp"

namespace camawesome::media {

std::unique_ptr<AudioReader> AudioReader::open(const std::string& path, int, int)
{
    throw std::runtime_error("cannot open " + path + ": this build has no FFmpeg (CAMAWESOME_WITH_FFMPEG=OFF)");
}

} // namespace camawesome::media
