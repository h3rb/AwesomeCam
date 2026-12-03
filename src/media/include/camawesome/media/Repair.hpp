// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace camawesome::media {

struct RepairedTrack {
    std::string kind;   // video, audio, other
    std::string title;
    std::string codec;
    std::uint64_t packets = 0;
    double seconds = 0; // end of the last packet kept
};

struct RepairReport {
    // False when the file was never closed (the app or the computer stopped mid-recording): it has no
    // duration in its header. Such a file plays, but seeks badly and shows no length.
    bool wasFinished = true;
    std::vector<RepairedTrack> tracks;
    std::uint64_t droppedPackets = 0; // cut short or damaged at the end of the file
};

// Copies every track of `input` into a new, properly closed file at `output` without re-encoding: the
// result has its duration and seek index. Reads up to the last whole packet, so it works on a recording
// whose writer was killed. The container follows `output`'s extension. Throws std::runtime_error when the
// input cannot be read at all.
RepairReport repairRecording(const std::string& input, const std::string& output);

} // namespace camawesome::media
