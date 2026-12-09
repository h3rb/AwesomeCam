// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
#include "canawesome/media/AudioOutput.hpp"

#include <stdexcept>

namespace canawesome::media {

std::unique_ptr<AudioOutput> AudioOutput::open(int, int, Pull)
{
    throw std::runtime_error("sound playback is not available on this platform yet");
}

} // namespace canawesome::media
