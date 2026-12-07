// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <array>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace awesomecam::media {

// An animated GIF, written frame by frame from BGRA pictures (FFmpeg's GIF encoder and muxer). Each frame
// gets its own palette (quantize), which suits screen recordings: flat colours stay exact. It loops forever.
class GifWriter {
public:
    virtual ~GifWriter() = default;

    // Throws std::runtime_error if the file cannot be created or this build has no FFmpeg.
    static std::unique_ptr<GifWriter> open(const std::string& path, int width, int height, int fps);

    // One frame, `width` x `height` BGRA (alpha ignored), rows `stride` bytes apart.
    virtual void write(const std::uint8_t* bgra, int stride) = 0;
    // Flushes the encoder and closes the file. Called by the destructor if not called before.
    virtual void finish() = 0;
};

// A picture reduced to 256 colours: an index per pixel and the palette (0xFFRRGGBB).
struct Paletted {
    std::vector<std::uint8_t> indices;
    std::array<std::uint32_t, 256> palette{};
    int colours = 0; // palette entries in use
};

// The picture in 256 colours, each pixel mapped to the nearest. Exact when it has 256 colours or fewer;
// otherwise colours counted at 5 bits per channel, the ones covering much of the picture kept as they are
// and the rest chosen by median cut.
Paletted quantize(const std::uint8_t* bgra, int width, int height, int stride);

} // namespace awesomecam::media
