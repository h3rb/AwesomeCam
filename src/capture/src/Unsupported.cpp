// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
// Placeholder for platforms without a capture backend yet. Linux (portal + PipeWire) replaces this in spike 3.
#include "canawesome/capture/Audio.hpp"
#include "canawesome/capture/Capture.hpp"

#include <chrono>

namespace canawesome::capture {

std::vector<DisplayInfo> listDisplays(bool /*probePower*/) { return {}; }
std::vector<WindowInfo> listWindows() { return {}; }
bool captureSupported() { return false; }
std::unique_ptr<ScreenCapture> createScreenCapture() { return nullptr; }
std::unique_ptr<InputRecorder> createInputRecorder() { return nullptr; }
std::vector<AudioDeviceInfo> listAudioDevices() { return {}; }
std::unique_ptr<AudioCapture> createAudioCapture(const std::string&) { return nullptr; }

std::int64_t monotonicNowNs()
{
    return std::chrono::duration_cast<std::chrono::nanoseconds>(
               std::chrono::steady_clock::now().time_since_epoch())
        .count();
}

} // namespace canawesome::capture
