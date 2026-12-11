// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include "canawesome/capture/Audio.hpp"
#include "canawesome/capture/Camera.hpp"
#include "canawesome/capture/Capture.hpp"
#include "canawesome/capture/FrameStats.hpp"
#include "canawesome/media/Recording.hpp"
#include "canawesome/media/VideoEncoder.hpp"

#include <cstdint>
#include <filesystem>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace canawesome::recorder {

struct SessionOptions {
    std::string path;                 // output file; .mkv recommended (crash-safe, keeps track names).
                                      // Empty: measure only, no file and no encoders (no audio then)
    bool screen = true;               // false: audio and webcam only
    capture::TargetKind target = capture::TargetKind::Display;
    int display = 0;
    std::uintptr_t window = 0;
    capture::Rect region;             // inside the display or window; empty = all of it. Target Desktop: the
                                      // area in virtual-desktop pixels, on one display or across several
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
    // > 0: replay mode. Nothing is written to `path` (it only names the format) and no cursor file is kept;
    // the last replaySeconds stay in memory and saveReplay() writes them to a file of their own.
    double replaySeconds = 0;

    // Finer control, mostly for canawesome-cli capture. Defaults suit the app.
    int width = 0;                    // screen track size; 0 = the captured area's
    int height = 0;
    std::int64_t bitrate = 0;         // bits per second; 0 = picked from size and fps
    std::string convert = "auto";     // Linux VA-API colour conversion: auto or cpu
    std::string audioCodec = "flac";
    bool driftCorrection = true;
    bool drawCursor = false;
    std::string captureSession = "portal"; // Linux: portal or mutter (see capture::CaptureOptions)
    bool allowDmaBuf = false;

    std::string inputPath;            // cursor data file; empty = <path>.input.jsonl
    double sourceHz = 0;              // the screen source's rate for pacing; 0 = the display's refresh
    // Where screen frames come from; empty = capture::createScreenCapture(). For synthetic test sources.
    std::function<std::unique_ptr<capture::ScreenCapture>()> screenSource;

    // Observers, called on capture threads; keep them short. For measurements and logs.
    std::function<void(std::int64_t timestampNs, bool kept)> onScreenFrame; // every delivered frame; kept = paced in
    std::function<void(std::size_t track, const capture::AudioPacket&)> onAudioPacket;
};

// What a finished session did, in detail: for measurements (canawesome-cli capture) and logs.
struct SessionReport {
    capture::Rect area;               // what the screen track shows
    double refreshHz = 0;             // the display's
    capture::FrameStats::Summary screen;
    media::EncoderStats screenEncoder;
    double submitMsAverage = 0;       // time the screen encoder took to accept a frame
    std::string cameraName;
    capture::CameraMode cameraMode;
    capture::CameraStats camera;
    std::uint64_t cameraFrames = 0;
    std::uint64_t cameraDropped = 0;
    std::int64_t cameraFirstNs = -1;
    std::int64_t cameraLastNs = -1;
    media::EncoderStats cameraEncoder;
    std::vector<media::AudioTrackStats> audio;
    std::int64_t originNs = 0;
    std::int64_t endNs = 0;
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
// `canawesome-cli capture`, without its measurements. While it runs, <path>.recording marks the file as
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
    // Replay mode: writes the last replaySeconds to `path` while recording goes on; returns the seconds
    // written. Callable from any thread. Throws std::logic_error when not recording in replay mode,
    // std::runtime_error when the file cannot be written.
    double saveReplay(const std::string& path);
    [[nodiscard]] SessionStatus status() const;
    // Valid after stop().
    [[nodiscard]] SessionReport report() const;

private:
    struct Impl;
    std::unique_ptr<Impl> d_;
};

// Recordings in `folder` whose writer stopped without closing them (a .recording marker remains).
[[nodiscard]] std::vector<std::filesystem::path> findUnfinished(const std::filesystem::path& folder);
// Repairs an unfinished recording in place: rewrites it closed (media::repairRecording), keeps the cut-off
// original as <name>.cut-off<ext> and removes the marker. Throws std::runtime_error.
void recoverUnfinished(const std::filesystem::path& recording);

} // namespace canawesome::recorder
