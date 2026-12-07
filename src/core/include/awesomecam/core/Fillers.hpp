// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
// Filler words ("um", "uh") in the captions' word timings, and the stretches of time to cut to take them out.
// Qt-free.
#pragma once

#include "awesomecam/core/Captions.hpp"
#include "awesomecam/core/Timeline.hpp"

#include <algorithm>
#include <cctype>
#include <string>
#include <vector>

namespace awesomecam::core {

// The words taken as fillers when none are given.
inline const std::vector<std::string>& defaultFillers()
{
    static const std::vector<std::string> words = {"um", "umm", "uh", "uhh", "uhm", "erm", "er", "ah", "hmm", "mm", "mhm"};
    return words;
}

// A word as it is compared: lower case, without the punctuation round it ("Um," is "um").
inline std::string fillerKey(const std::string& word)
{
    std::size_t a = 0, b = word.size();
    const auto letter = [](char c) { return std::isalnum(static_cast<unsigned char>(c)) != 0 || (static_cast<unsigned char>(c) & 0x80) != 0; };
    while (a < b && !letter(word[a])) ++a;
    while (b > a && !letter(word[b - 1])) --b;
    std::string out = word.substr(a, b - a);
    for (char& c : out) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return out;
}

struct FillerCut {
    Micros from = 0; // timeline time
    Micros to = 0;
    std::vector<std::string> words; // as written in the captions
};

// Where the filler words are in the project's captions (visible caption tracks), as stretches to cut, in
// order and not overlapping. Each runs from the word's start to the next word's start when that comes within
// `bridge` (word end times run early, and the pause after a filler goes with it), else to the word's end.
// Fillers next to each other make one stretch.
inline std::vector<FillerCut> fillerCuts(const Project& p, const std::vector<std::string>& fillers, Micros bridge = 600'000)
{
    std::vector<CaptionWord> words;
    for (const Track& t : p.tracks) {
        if (t.kind != "caption" || t.hidden) continue;
        for (const Clip& c : t.clips)
            for (const CaptionWord& w : captionWords(c)) words.push_back(w);
    }
    std::stable_sort(words.begin(), words.end(), [](const CaptionWord& a, const CaptionWord& b) { return a.start < b.start; });
    std::vector<std::string> keys;
    for (const std::string& f : fillers)
        if (const std::string k = fillerKey(f); !k.empty()) keys.push_back(k);
    std::vector<FillerCut> out;
    for (std::size_t i = 0; i < words.size(); ++i) {
        const CaptionWord& w = words[i];
        if (std::find(keys.begin(), keys.end(), fillerKey(w.text)) == keys.end()) continue;
        Micros to = w.end;
        if (i + 1 < words.size() && words[i + 1].start - w.end <= bridge) to = std::max(to, words[i + 1].start);
        if (to <= w.start) continue;
        if (!out.empty() && w.start <= out.back().to) {
            out.back().to = std::max(out.back().to, to);
        } else {
            out.push_back({w.start, to, {}});
        }
        out.back().words.push_back(w.text);
    }
    return out;
}

} // namespace awesomecam::core
