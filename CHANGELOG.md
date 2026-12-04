# Changelog

User-visible changes, newest first. Format: [Keep a Changelog](https://keepachangelog.com/en/1.1.0/). Versions: [SemVer](https://semver.org/). Rules: [docs/dev/standards.md](docs/dev/standards.md#changelog).

## [Unreleased]

### Added

- Portable Windows build: unzip `CamAwesome-<version>-windows-x64-portable.zip` anywhere and run `CamAwesome.exe`. Nothing is installed; settings stay in the folder's `data` subfolder, so it runs from a USB stick.
- A notification-area icon that turns red while recording; its menu starts and stops recording.
- Record counts down 3, 2, 1 first, and can minimize the window until you stop. Both are options on the Record tab.
- Ctrl+Shift+R starts and stops recording from any application (Windows).
- Record part of the screen: choose Region on the Record tab and drag a rectangle over the display.
- A Record tab in the app: pick a display or window, frame rate, microphones, computer audio and a webcam, then Record and Stop. Each source gets its own track. If the app stops mid-recording, the next start offers to repair the file.
- Webcam recording on Windows: `camawesome-cli capture --webcam NAME` records a camera on its own video track beside the screen and microphones, in step with them. `--list` shows the cameras.
- Recordings survive a crash: if the recorder is killed or the computer stops, the file keeps everything but the last second and plays. `camawesome-cli repair FILE` restores its length and seek index. MP4 recordings no longer become unreadable when cut off.
- JavaScript plugins that draw animated shapes and text over the video, run in a sandbox with no access to files or the network. The first is a Callout; `camawesome --callouts 50` draws fifty over the preview.
- Timeline preview in the app: open up to four video files (`camawesome a.mkv b.mkv ...`) to play them as layered tracks at full frame rate, step frame by frame, and scrub. `camawesome --bench` measures playback and scrubbing.
- Project scaffold: CMake presets for Windows (MSVC) and Linux (GCC, Clang), empty Qt Quick window, `camawesome-cli --version`.
- `camawesome-cli capture` on Linux (Wayland): screen through the desktop's screen-cast portal and PipeWire, microphones and system audio from PipeWire, encoded with VA-API, NVENC or a software fallback.
- `camawesome-cli capture` records microphones (`--mic`) and system audio (`--system-audio`) on separate tracks in the same file as the screen, kept in sync with the video over long recordings.

### Changed

- Recordings carry a keyframe every second instead of every two, so the editor can show any frame of them quickly.
