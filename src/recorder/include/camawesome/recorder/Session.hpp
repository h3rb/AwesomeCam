// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "camawesome/capture/Capture.hpp"

#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

namespace camawesome::recorder {

struct SessionOptions {
    std::string path;                 // output file; .mkv recommended (crash-safe, keeps track names)
    bool screen = true;               // false: audio and webcam only
    capture::TargetKind target = capture::TargetKind::Display;
    int display = 0;
    std::uintptr_t window = 0;
    capture::Rect region;             // inside the display or window; empty = all of it
    int fps = 60;
    std::string codec = "h264";
    std::string encoder = "auto";
    std::vector<std::string> mics;    // audio device ids, one track each
    bool systemAudio = false;
    std::string systemDevice = "default-system";
    std::string webcam;               // camera id from capture::listCameras(); empty = none
    int webcamWidth = 1920;
    int webcamHeight = 1080;
    double webcamFps = 30;
    bool recordInput = true;          // cursor and clicks to <path>.input.jsonl, for auto-zoom later
};

struct TrackStatus {
    std::string title;
    std::string kind; // screen, webcam, mic, system
    std::uint64_t frames = 0;   // video frames encoded, or audio packets
    std::uint64_t dropped = 0;  // video frames the encoder refused because it was behind
    double peakDb = -120;       // audio: loudest sample so far
};

struct SessionStatus {
    bool recording = false;
    double seconds = 0;
    std::vector<TrackStatus> tracks;
    std::string error; // the recording stopped by itself, and why
};

// One recording: the screen (display, window or region), any number of microphones and system audio,
// and a webcam, in one crash-safe file, all timed from one origin. The same pipeline as
// `camawesome-cli capture`, without its measurements. While it runs, <path>.recording marks the file as
// unfinished; a marker left behind means the app stopped mid-recording (see findUnfinished).
class Session {
public:
    Session();
    ~Session();
    Session(const Session&) = delete;
    Session& operator=(const Session&) = delete;

    // Throws std::runtime_error (no such display or device, file not writable, no encoder).
    void start(const SessionOptions& options);
    // Drains every encoder and closes the file. Safe to call twice.
    void stop();
    [[nodiscard]] SessionStatus status() const;

private:
    struct Impl;
    std::unique_ptr<Impl> d_;
};

// Recordings in `folder` whose writer stopped without closing them (a .recording marker remains).
[[nodiscard]] std::vector<std::filesystem::path> findUnfinished(const std::filesystem::path& folder);
// Repairs an unfinished recording in place: rewrites it closed (media::repairRecording), keeps the cut-off
// original as <name>.cut-off<ext> and removes the marker. Throws std::runtime_error.
void recoverUnfinished(const std::filesystem::path& recording);

} // namespace camawesome::recorder
