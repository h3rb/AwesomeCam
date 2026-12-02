# Third-party notices

Components shipped with CamAwesome binaries. Update this file in the same change that adds, removes or upgrades a shipped dependency.

| Component | Version | License | How it ships | Obligations |
|---|---|---|---|---|
| Qt 6 (Core, Gui, Qml, Quick, Quick Controls) | 6.12.1 | LGPL-3.0-only | Shared libraries next to the executable | Dynamic linking; license text and notice in the About screen; Qt source or a written offer for it; users may replace the Qt libraries |

Not yet shipped, planned:

| Component | License | Notes |
|---|---|---|
| FFmpeg (LGPL build, shared) | LGPL-2.1-or-later | A GPL build (for x264) is license-compatible with CamAwesome but needs a decision note first. Never `--enable-nonfree` |

Build and test only (not shipped): Catch2 (BSL-1.0).

Qt source: https://download.qt.io/official_releases/qt/
