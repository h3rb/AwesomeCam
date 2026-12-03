# Changelog

User-visible changes, newest first. Format: [Keep a Changelog](https://keepachangelog.com/en/1.1.0/). Versions: [SemVer](https://semver.org/). Rules: [docs/dev/standards.md](docs/dev/standards.md#changelog).

## [Unreleased]

### Added

- JavaScript plugins that draw animated shapes and text over the video, run in a sandbox with no access to files or the network. The first is a Callout; `camawesome --callouts 50` draws fifty over the preview.
- Timeline preview in the app: open up to four video files (`camawesome a.mkv b.mkv ...`) to play them as layered tracks at full frame rate, step frame by frame, and scrub. `camawesome --bench` measures playback and scrubbing.
- Project scaffold: CMake presets for Windows (MSVC) and Linux (GCC, Clang), empty Qt Quick window, `camawesome-cli --version`.
- `camawesome-cli capture` on Linux (Wayland): screen through the desktop's screen-cast portal and PipeWire, microphones and system audio from PipeWire, encoded with VA-API, NVENC or a software fallback.
- `camawesome-cli capture` records microphones (`--mic`) and system audio (`--system-audio`) on separate tracks in the same file as the screen, kept in sync with the video over long recordings.

### Changed

- Recordings carry a keyframe every second instead of every two, so the editor can show any frame of them quickly.
