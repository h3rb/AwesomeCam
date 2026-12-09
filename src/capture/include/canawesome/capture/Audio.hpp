// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
// Platform-neutral audio capture: microphones and system audio (what the speakers play), one stream per
// device so each lands on its own track. Backends: WASAPI (Windows), PipeWire (Linux, spike 3). Qt-free.
#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace canawesome::capture {

struct AudioDeviceInfo {
    std::string id;          // stable OS endpoint id; also "default-mic" and "default-system"
    std::string name;        // friendly name, e.g. "Microphone (BRIO 300)"
    bool system = false;     // an output device: recording it captures what it plays (loopback)
    bool isDefault = false;
    int sampleRate = 0;      // the device's shared-mode rate
    int channels = 0;
};

// Samples arrive interleaved 32-bit float at the device's own rate and channel count.
struct AudioFormat {
    int sampleRate = 48000;
    int channels = 2;
};

// Valid only for the duration of the callback.
struct AudioPacket {
    const float* samples = nullptr; // interleaved; zeros when the device flags the packet as silent
    int frames = 0;                 // samples per channel
    // Capture time of the first frame, on the same clock as VideoFrame::timestampNs (QPC on Windows).
    std::int64_t timestampNs = 0;
    // When the packet reached us. Coarser than timestampNs; kept to cross-check the device's timestamps.
    std::int64_t arrivalNs = 0;
    std::uint64_t devicePosition = 0; // frames the device has produced since start, on its own clock
    bool discontinuity = false;       // the device lost data before this packet (we were too slow)
};

using AudioCallback = std::function<void(const AudioPacket&)>;

class AudioCapture {
public:
    virtual ~AudioCapture() = default;
    [[nodiscard]] virtual AudioFormat format() const = 0;
    [[nodiscard]] virtual const AudioDeviceInfo& device() const = 0;
    // Packets arrive on a backend thread, about every 10 ms. System audio sends nothing while nothing
    // plays; consumers fill the gap from the timestamps.
    virtual void start(AudioCallback onPacket) = 0;
    virtual void stop() = 0;
};

// Microphones first, then system (output) devices.
[[nodiscard]] std::vector<AudioDeviceInfo> listAudioDevices();
// id: from listAudioDevices(), or "default-mic" / "default-system". A name substring also matches.
// Throws std::runtime_error when the device cannot be opened; nullptr when the platform has no backend.
[[nodiscard]] std::unique_ptr<AudioCapture> createAudioCapture(const std::string& id);

} // namespace canawesome::capture
