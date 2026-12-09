// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <string>

namespace canawesome::media {

// Plays sound as it is asked for: a thread of its own calls `pull` for the next interleaved float frames
// whenever the device has room. Plays from open() until destroyed.
class AudioOutput {
public:
    using Pull = std::function<void(float* out, int frames)>;

    virtual ~AudioOutput() = default;

    // The default playback device (WASAPI shared mode on Windows). Throws std::runtime_error when there is
    // none or it cannot be opened; other platforms have none yet.
    static std::unique_ptr<AudioOutput> open(int sampleRate, int channels, Pull pull);
    // No device: pulls in real time and writes what it gets to a WAV file (32-bit float). For tests, so
    // playback can be checked without a sound.
    static std::unique_ptr<AudioOutput> openFile(const std::string& wavPath, int sampleRate, int channels, Pull pull);

    // The device's name, or the file's path.
    [[nodiscard]] virtual std::string name() const = 0;
    // How long the device waits between being given a sample and playing it, about.
    [[nodiscard]] virtual std::int64_t latencyNs() const = 0;
};

} // namespace canawesome::media
