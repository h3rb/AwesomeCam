# 0004 Qt 6 Quick and C++20 stack

- Status: Accepted
- Date: 2026-12-02

## Context

The cross-platform stack question was open since the Freebuff handoff ([[log/2026-12-02]]). The [dev plan](https://claude.ai/artifact/3Fio2kpAxDZQFUnU7vDbNg) compared Qt, Dear ImGui on SDL3, Rust with Tauri or Slint, C# with Avalonia, Electron and MLT. Friend approved the Qt route.

## Decision

- C++20 core, capture and engine; Qt 6 Quick (QML) for the UI under LGPLv3, dynamically linked; FFmpeg (LGPL build) for codecs; native capture backend per OS.
- Track the newest Qt 6 release, not the LTS line (open-source users get only early LTS patches). Pin the exact version in CI; minimum 6.8. Pinned at 6.12.1 on 2026-12-02.
- Dear ImGui only for internal test tools (capture-spike harness, debug overlays).
- Targets: Windows with MSVC, Linux with GCC or Clang. Linux builds run in WSL2 (Ubuntu 24.04) on REMORSE for compile and unit tests; capture needs real Linux.
- Build: CMake 3.28+ presets and Ninja. Catch2 for tests.

## Consequences

- Qt must ship as shared libraries with LGPL notices, a source offer, and no DRM wrapper that blocks replacing them.
- Qt upgrades every 6 to 12 months, each in its own PR.
- `src/core` stays Qt-free so the CLI and tests build without Qt.
- Scaffold: see [[log/2026-12-02]] and `docs/dev/building.md`.
