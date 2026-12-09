// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
// Internal: audio track encoder writing into a recording's shared muxer.
#pragma once

#include "Muxer.hpp"
#include "canawesome/media/Recording.hpp"

namespace canawesome::media {

std::unique_ptr<AudioTrackEncoder> createAudioTrack(std::shared_ptr<Muxer> muxer, const Origin* origin,
                                                    const AudioTrackOptions& options,
                                                    const capture::AudioFormat& format, bool system);
// After capture stopped: writes what is queued, pads the track to endNs and flushes the encoder.
void finishAudioTrack(AudioTrackEncoder& track, std::int64_t endNs);

} // namespace canawesome::media
