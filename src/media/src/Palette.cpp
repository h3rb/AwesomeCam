// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
#include "camawesome/media/GifWriter.hpp"

#include <algorithm>
#include <cstddef>
#include <limits>
#include <unordered_map>

namespace camawesome::media {

namespace {

std::uint32_t rgbAt(const std::uint8_t* p)
{
    return 0xFF000000u | (std::uint32_t{p[2]} << 16) | (std::uint32_t{p[1]} << 8) | p[0];
}

int bin15(const std::uint8_t* p)
{
    return ((p[2] >> 3) << 10) | ((p[1] >> 3) << 5) | (p[0] >> 3);
}

} // namespace

Paletted quantize(const std::uint8_t* bgra, int width, int height, int stride)
{
    Paletted out;
    out.indices.resize(static_cast<std::size_t>(width) * static_cast<std::size_t>(height));

    // Few colours (a slide, a settings window): every one exactly.
    {
        std::unordered_map<std::uint32_t, std::uint8_t> exact;
        exact.reserve(512);
        bool fits = true;
        for (int y = 0; y < height && fits; ++y) {
            const std::uint8_t* row = bgra + static_cast<std::ptrdiff_t>(y) * stride;
            for (int x = 0; x < width; ++x) {
                const std::uint32_t c = rgbAt(row + x * 4);
                auto [it, fresh] = exact.try_emplace(c, static_cast<std::uint8_t>(exact.size() & 0xFF));
                if (fresh && exact.size() > 256) {
                    fits = false;
                    break;
                }
                out.indices[static_cast<std::size_t>(y) * static_cast<std::size_t>(width) + static_cast<std::size_t>(x)] = it->second;
            }
        }
        if (fits) {
            for (const auto& [colour, index] : exact) out.palette[index] = colour;
            out.colours = static_cast<int>(exact.size());
            return out;
        }
    }

    // Many colours: count them at 5 bits per channel, choose 256, and map every bin to the nearest.
    constexpr int kBins = 1 << 15;
    std::vector<std::uint32_t> count(kBins, 0);
    std::vector<std::uint64_t> sum(static_cast<std::size_t>(kBins) * 3, 0);
    for (int y = 0; y < height; ++y) {
        const std::uint8_t* row = bgra + static_cast<std::ptrdiff_t>(y) * stride;
        for (int x = 0; x < width; ++x) {
            const std::uint8_t* p = row + x * 4;
            const auto b = static_cast<std::size_t>(bin15(p));
            ++count[b];
            sum[b * 3] += p[2];
            sum[b * 3 + 1] += p[1];
            sum[b * 3 + 2] += p[0];
        }
    }
    std::vector<int> used;
    for (int b = 0; b < kBins; ++b)
        if (count[static_cast<std::size_t>(b)] > 0) used.push_back(b);
    // The palette: the colours that cover much of the picture (a window's background, text) each get an
    // entry of their own; the rest share the remaining entries by median cut, so gradients and photos get
    // colours spread over what they use.
    std::array<int, 256 * 3> rgb{};
    std::size_t keep = 0;
    const auto add = [&](std::uint64_t n, std::uint64_t r, std::uint64_t g, std::uint64_t bl) {
        rgb[keep * 3] = static_cast<int>(r / n);
        rgb[keep * 3 + 1] = static_cast<int>(g / n);
        rgb[keep * 3 + 2] = static_cast<int>(bl / n);
        ++keep;
    };
    const std::uint64_t pixels = static_cast<std::uint64_t>(width) * static_cast<std::uint64_t>(height);
    std::vector<int> rest;
    {
        std::vector<int> byCount = used;
        std::sort(byCount.begin(), byCount.end(),
                  [&](int x, int y) { return count[static_cast<std::size_t>(x)] > count[static_cast<std::size_t>(y)]; });
        for (int bin : byCount) {
            const auto ub = static_cast<std::size_t>(bin);
            if (keep < 64 && count[ub] * 200 >= pixels) // half a percent of the picture or more
                add(count[ub], sum[ub * 3], sum[ub * 3 + 1], sum[ub * 3 + 2]);
            else
                rest.push_back(bin);
        }
    }
    // Median cut over the other bins: split the box with the most pixels along its widest channel, at the
    // pixel-weighted median, until the palette is full.
    struct Box {
        std::size_t from;
        std::size_t to; // [from, to) in rest
        std::uint64_t pixels;
    };
    const auto channel = [](int bin, int c) { return (bin >> (10 - 5 * c)) & 31; }; // 0 red, 1 green, 2 blue
    std::vector<Box> boxes;
    if (!rest.empty()) {
        std::uint64_t n = 0;
        for (int bin : rest) n += count[static_cast<std::size_t>(bin)];
        boxes.push_back({0, rest.size(), n});
    }
    while (!boxes.empty() && keep + boxes.size() < 256) {
        std::size_t pick = boxes.size();
        for (std::size_t i = 0; i < boxes.size(); ++i)
            if (boxes[i].to - boxes[i].from > 1 && (pick == boxes.size() || boxes[i].pixels > boxes[pick].pixels)) pick = i;
        if (pick == boxes.size()) break; // every box is one bin
        Box box = boxes[pick];
        int widest = 0;
        int widestRange = -1;
        for (int c = 0; c < 3; ++c) {
            int lo = 31;
            int hi = 0;
            for (std::size_t i = box.from; i < box.to; ++i) {
                lo = std::min(lo, channel(rest[i], c));
                hi = std::max(hi, channel(rest[i], c));
            }
            if (hi - lo > widestRange) {
                widestRange = hi - lo;
                widest = c;
            }
        }
        const auto first = rest.begin() + static_cast<std::ptrdiff_t>(box.from);
        const auto last = rest.begin() + static_cast<std::ptrdiff_t>(box.to);
        std::sort(first, last, [&](int x, int y) { return channel(x, widest) < channel(y, widest); });
        std::uint64_t half = 0;
        std::size_t cut = box.from + 1;
        for (std::size_t i = box.from; i + 1 < box.to; ++i) {
            half += count[static_cast<std::size_t>(rest[i])];
            cut = i + 1;
            if (half * 2 >= box.pixels) break;
        }
        boxes[pick] = {box.from, cut, half};
        boxes.push_back({cut, box.to, box.pixels - half});
    }
    for (const Box& box : boxes) {
        std::uint64_t n = 0;
        std::uint64_t r = 0;
        std::uint64_t g = 0;
        std::uint64_t bl = 0;
        for (std::size_t i = box.from; i < box.to; ++i) {
            const auto ub = static_cast<std::size_t>(rest[i]);
            n += count[ub];
            r += sum[ub * 3];
            g += sum[ub * 3 + 1];
            bl += sum[ub * 3 + 2];
        }
        if (n > 0) add(n, r, g, bl);
    }
    for (std::size_t i = 0; i < keep; ++i)
        out.palette[i] = 0xFF000000u | (static_cast<std::uint32_t>(rgb[i * 3]) << 16) | (static_cast<std::uint32_t>(rgb[i * 3 + 1]) << 8) |
                         static_cast<std::uint32_t>(rgb[i * 3 + 2]);
    out.colours = static_cast<int>(keep);
    std::vector<std::uint8_t> nearest(kBins, 0);
    for (int b : used) {
        const auto ub = static_cast<std::size_t>(b);
        const int r = static_cast<int>(sum[ub * 3] / count[ub]);
        const int g = static_cast<int>(sum[ub * 3 + 1] / count[ub]);
        const int bl = static_cast<int>(sum[ub * 3 + 2] / count[ub]);
        int best = 0;
        int bestDistance = std::numeric_limits<int>::max();
        for (std::size_t i = 0; i < keep; ++i) {
            const int dr = r - rgb[i * 3];
            const int dg = g - rgb[i * 3 + 1];
            const int db = bl - rgb[i * 3 + 2];
            const int d = 2 * dr * dr + 4 * dg * dg + 3 * db * db; // weighted for the eye
            if (d < bestDistance) {
                bestDistance = d;
                best = static_cast<int>(i);
            }
        }
        nearest[ub] = static_cast<std::uint8_t>(best);
    }
    for (int y = 0; y < height; ++y) {
        const std::uint8_t* row = bgra + static_cast<std::ptrdiff_t>(y) * stride;
        std::uint8_t* dst = out.indices.data() + static_cast<std::ptrdiff_t>(y) * width;
        for (int x = 0; x < width; ++x) dst[x] = nearest[static_cast<std::size_t>(bin15(row + x * 4))];
    }
    return out;
}

} // namespace camawesome::media
