// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
#include "camawesome/media/AudioMixer.hpp"

#include "camawesome/media/Denoiser.hpp"

#include <algorithm>
#include <cmath>
#include <exception>
#include <utility>

namespace camawesome::media {

struct AudioMixer::Source {
    MixClip clip;
    std::int64_t start = 0; // timeline samples
    std::int64_t end = 0;
    std::unique_ptr<AudioReader> reader;
    std::int64_t next = -1; // the timeline sample the reader gives next; -1: it has to seek
    bool failed = false;    // the file could not be opened, or has no sound
    std::vector<float> noise; // the clip's noise profile, measured once
    std::unique_ptr<Denoiser> denoiser;
};

namespace {

// How much of a clip the noise profile is measured from: enough to find its pauses.
constexpr double kProfileSeconds = 10.0;

std::int64_t toSamples(std::int64_t ns, int rate)
{
    return static_cast<std::int64_t>(std::llround(static_cast<double>(ns) * rate / 1e9));
}

} // namespace

AudioMixer::AudioMixer(std::vector<MixClip> clips, int sampleRate, int channels, Opener open)
    : rate_(std::max(1, sampleRate))
    , channels_(std::max(1, channels))
    , open_(open ? std::move(open) : Opener([](const std::string& path, int r, int c) { return AudioReader::open(path, r, c); }))
    , limiter_(rate_, channels_)
{
    for (MixClip& c : clips) {
        if (c.durationNs <= 0) continue;
        Source s;
        s.start = toSamples(c.startNs, rate_);
        s.end = s.start + toSamples(c.durationNs, rate_);
        s.clip = std::move(c);
        sources_.push_back(std::move(s));
    }
}

AudioMixer::~AudioMixer() = default;

std::int64_t AudioMixer::positionNs() const
{
    return pos_ * 1'000'000'000 / rate_;
}

void AudioMixer::open(Source& s)
{
    if (s.reader || s.failed) return;
    try {
        s.reader = open_(s.clip.path, rate_, channels_);
        s.failed = s.reader == nullptr || s.reader->streams() == 0;
    } catch (const std::exception&) {
        s.failed = true;
    }
    if (s.failed) s.reader.reset();
    s.next = -1;
    if (s.reader && s.clip.denoise > 0 && !s.denoiser) {
        if (s.noise.empty()) {
            const std::int64_t frames = std::min(s.end - s.start, static_cast<std::int64_t>(kProfileSeconds * rate_));
            std::vector<float> sample(static_cast<std::size_t>(frames) * static_cast<std::size_t>(channels_));
            s.reader->seek(s.clip.inNs);
            s.reader->read(sample.data(), static_cast<int>(frames));
            s.noise = Denoiser::profile(sample.data(), static_cast<std::size_t>(frames), channels_);
        }
        if (!s.noise.empty()) s.denoiser = std::make_unique<Denoiser>(channels_, s.noise, s.clip.denoise);
    }
}

void AudioMixer::seekSource(Source& s, std::int64_t a)
{
    const std::int64_t at = s.clip.inNs + (a - s.start) * 1'000'000'000 / rate_;
    if (!s.denoiser) {
        s.reader->seek(at);
        return;
    }
    // The denoiser's output is late by kLatency, so the reader runs that far ahead: prime it with the
    // sound from `at` on, and what it gives next starts at `at`.
    std::vector<float> lead(static_cast<std::size_t>(Denoiser::kLatency) * static_cast<std::size_t>(channels_));
    s.reader->seek(at);
    s.reader->read(lead.data(), Denoiser::kLatency);
    s.denoiser->reset();
    s.denoiser->prime(lead.data(), static_cast<std::size_t>(Denoiser::kLatency));
}

void AudioMixer::seek(std::int64_t ns)
{
    pos_ = toSamples(std::max<std::int64_t>(ns, 0), rate_);
    limiter_ = Limiter(rate_, channels_);
    for (Source& s : sources_) {
        s.next = -1;
        if (pos_ >= s.start && pos_ < s.end) open(s);
    }
}

void AudioMixer::mix(float* out, int frames)
{
    if (frames <= 0) return;
    const auto ch = static_cast<std::size_t>(channels_);
    std::fill(out, out + static_cast<std::size_t>(frames) * ch, 0.0f);
    const std::int64_t s0 = pos_;
    const std::int64_t s1 = pos_ + frames;
    for (Source& s : sources_) {
        const std::int64_t a = std::max(s0, s.start);
        const std::int64_t b = std::min(s1, s.end);
        if (a >= b) {
            if (s0 >= s.end) { // done with it
                s.reader.reset();
                s.denoiser.reset();
            }
            continue;
        }
        open(s);
        if (!s.reader) continue;
        if (s.next != a) seekSource(s, a);
        part_.resize(static_cast<std::size_t>(b - a) * ch);
        s.reader->read(part_.data(), static_cast<int>(b - a));
        if (s.denoiser) s.denoiser->process(part_.data(), part_.data(), static_cast<std::size_t>(b - a));
        s.next = b;
        const std::size_t off = static_cast<std::size_t>(a - s0) * ch;
        const double fadeIn = static_cast<double>(toSamples(s.clip.fadeInNs, rate_));
        const double fadeOut = static_cast<double>(toSamples(s.clip.fadeOutNs, rate_));
        for (std::int64_t k = a; k < b; ++k) {
            double g = s.clip.volume;
            const double sinceStart = static_cast<double>(k - s.start);
            const double toEnd = static_cast<double>(s.end - k);
            if (fadeIn > 0 && sinceStart < fadeIn) g *= sinceStart / fadeIn;
            if (fadeOut > 0 && toEnd < fadeOut) g *= toEnd / fadeOut;
            const auto from = static_cast<std::size_t>(k - a) * ch;
            for (std::size_t c = 0; c < ch; ++c) out[off + from + c] += static_cast<float>(part_[from + c] * g);
        }
    }
    limiter_.process(out, static_cast<std::size_t>(frames));
    for (std::size_t i = 0; i < static_cast<std::size_t>(frames) * ch; ++i) out[i] = std::clamp(out[i], -1.0f, 1.0f);
    pos_ = s1;
}

} // namespace camawesome::media
