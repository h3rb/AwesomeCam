// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
// Internal pieces of the Linux backend shared between its files.
#pragma once

#include "awesomecam/capture/Capture.hpp"

#include <cstdint>
#include <memory>
#include <string>

namespace awesomecam::capture::linux_detail {

// A screen-cast session opened over D-Bus: the PipeWire node to read and how to reach it.
struct ScreenCastStream {
    int pipewireFd = -1;     // portal: a private PipeWire connection; -1: the user's default PipeWire daemon
    std::uint32_t nodeId = 0;
    Rect area;               // size of the source, and its desktop position when the compositor says
    bool cursorMetadata = false; // the cursor comes as metadata, not drawn into the frames
    std::string via;         // "portal (backend)" or "mutter"
};

class ScreenCastSession {
public:
    virtual ~ScreenCastSession() = default;
    [[nodiscard]] virtual const ScreenCastStream& stream() const = 0;
};

// Blocks until the user picks a source (portal) or the stream exists (mutter). Throws std::runtime_error.
// connector: the wl_output name for "mutter"; the portal ignores it (the user or the backend's config picks).
std::unique_ptr<ScreenCastSession> openScreenCast(const CaptureOptions& options, const std::string& connector);

// Calls pw_init once per process.
void ensurePipeWire();

// Cursor positions from the screen-cast stream's metadata, for the InputRecorder. Desktop coordinates.
void publishCursor(std::int64_t timestampNs, int x, int y);

} // namespace awesomecam::capture::linux_detail
