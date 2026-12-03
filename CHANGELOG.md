# Changelog

User-visible changes, newest first. Format: [Keep a Changelog](https://keepachangelog.com/en/1.1.0/). Versions: [SemVer](https://semver.org/). Rules: [docs/dev/standards.md](docs/dev/standards.md#changelog).

## [Unreleased]

### Added

- Project scaffold: CMake presets for Windows (MSVC) and Linux (GCC, Clang), empty Qt Quick window, `camawesome-cli --version`.
- `camawesome-cli capture` on Linux (Wayland): screen through the desktop's screen-cast portal and PipeWire, microphones and system audio from PipeWire, encoded with VA-API, NVENC or a software fallback.
- `camawesome-cli capture` records microphones (`--mic`) and system audio (`--system-audio`) on separate tracks in the same file as the screen, kept in sync with the video over long recordings.
