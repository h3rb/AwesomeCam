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
    std::size_t index = 0;  // in the constructor's list
    bool duck = false;      // turned down while the others are heard (setDucked)
    std::vector<float> noise; // the clip's noise profile, measured once
    std::unique_ptr<Denoiser> denoiser;
    // Speed other than 1: the file's frames read so far and not yet passed, from frame bufStart (counted
    // from the clip's in point).
    std::vector<float> buf;
    std::int64_t bufStart = 0;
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
    std::size_t index = 0;
    for (MixClip& c : clips) {
        const std::size_t i = index++;
        if (c.durationNs <= 0) continue;
        Source s;
        s.index = i;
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

void AudioMixer::setDucked(const std::vector<bool>& clips)
{
    for (Source& s : sources_) s.duck = s.index < clips.size() && clips[s.index];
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
    std::int64_t at = s.clip.inNs + (a - s.start) * 1'000'000'000 / rate_;
    if (s.clip.speed != 1.0) {
        s.bufStart = static_cast<std::int64_t>(std::floor(static_cast<double>(a - s.start) * s.clip.speed));
        s.buf.clear();
        at = s.clip.inNs + s.bufStart * 1'000'000'000 / rate_;
    }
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

void AudioMixer::readSource(Source& s, float* out, int frames)
{
    s.reader->read(out, frames);
    if (s.denoiser) s.denoiser->process(out, out, static_cast<std::size_t>(frames));
}

void AudioMixer::readFaster(Source& s, std::int64_t from, std::int64_t to)
{
    // Timeline frame k plays the file from (k - start) × speed. Faster: the average of the frames it spans
    // (a box filter, so little aliasing); slower: between the two nearest frames. Pitch follows the speed.
    const auto ch = static_cast<std::size_t>(channels_);
    const double speed = s.clip.speed;
    const auto have = [&] { return s.bufStart + static_cast<std::int64_t>(s.buf.size() / ch); };
    const auto need = [&](std::int64_t last) { // makes frame `last` available
        while (have() <= last) {
            const int n = static_cast<int>(std::max<std::int64_t>(1024, last + 1 - have()));
            const std::size_t old = s.buf.size();
            s.buf.resize(old + static_cast<std::size_t>(n) * ch);
            readSource(s, s.buf.data() + old, n);
        }
    };
    for (std::int64_t k = from; k < to; ++k) {
        const double p = static_cast<double>(k - s.start) * speed;
        const auto i = static_cast<std::int64_t>(std::floor(p));
        float* dst = part_.data() + static_cast<std::size_t>(k - from) * ch;
        if (speed > 1.0) {
            const auto j = std::max(i + 1, static_cast<std::int64_t>(std::floor(p + speed)));
            need(j - 1);
            for (std::size_t c = 0; c < ch; ++c) {
                double sum = 0;
                for (std::int64_t m = i; m < j; ++m) sum += s.buf[static_cast<std::size_t>(m - s.bufStart) * ch + c];
                dst[c] = static_cast<float>(sum / static_cast<double>(j - i));
            }
        } else {
            need(i + 1);
            const auto f = static_cast<float>(p - static_cast<double>(i));
            const float* x0 = s.buf.data() + static_cast<std::size_t>(i - s.bufStart) * ch;
            for (std::size_t c = 0; c < ch; ++c) dst[c] = x0[c] + (x0[c + ch] - x0[c]) * f;
        }
        // Let go of what has been passed, now and then.
        if (i - s.bufStart > 8192) {
            s.buf.erase(s.buf.begin(), s.buf.begin() + static_cast<std::ptrdiff_t>(static_cast<std::size_t>(i - s.bufStart) * ch));
            s.bufStart = i;
        }
    }
}

void AudioMixer::seek(std::int64_t ns)
{
    pos_ = toSamples(std::max<std::int64_t>(ns, 0), rate_);
    limiter_ = Limiter(rate_, channels_);
    duckGain_ = 1;
    duckHold_ = 0;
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
    const bool ducking = std::any_of(sources_.begin(), sources_.end(), [](const Source& s) { return s.duck; });
    if (ducking) ducked_.assign(static_cast<std::size_t>(frames) * ch, 0.0f);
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
        if (s.clip.speed == 1.0) {
            readSource(s, part_.data(), static_cast<int>(b - a));
        } else {
            readFaster(s, a, b);
        }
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
            float* dst = s.duck ? ducked_.data() : out;
            for (std::size_t c = 0; c < ch; ++c) dst[off + from + c] += static_cast<float>(part_[from + c] * g);
        }
    }
    if (ducking) {
        // Follow the level of what is not ducked: down quickly when it is heard, held through the gaps
        // between words, then back up slowly.
        const double attack = 1 - std::exp(-1.0 / (kDuckAttackSeconds * rate_));
        const double release = 1 - std::exp(-1.0 / (kDuckReleaseSeconds * rate_));
        const auto hold = static_cast<std::int64_t>(kDuckHoldSeconds * rate_);
        for (std::size_t k = 0; k < static_cast<std::size_t>(frames); ++k) {
            float level = 0;
            for (std::size_t c = 0; c < ch; ++c) level = std::max(level, std::abs(out[k * ch + c]));
            if (level > kDuckThreshold) {
                duckHold_ = hold;
            } else if (duckHold_ > 0) {
                --duckHold_;
            }
            const double target = duckHold_ > 0 ? kDuckGain : 1.0;
            duckGain_ += (target - duckGain_) * (target < duckGain_ ? attack : release);
            for (std::size_t c = 0; c < ch; ++c) out[k * ch + c] += static_cast<float>(ducked_[k * ch + c] * duckGain_);
        }
    }
    // Ticks at the clicks that sound in this block.
    if (!clicks_.empty()) {
        const auto length = static_cast<std::int64_t>(click_.size());
        for (auto it = std::lower_bound(clicks_.begin(), clicks_.end(), s0 - length + 1); it != clicks_.end() && *it < s1; ++it) {
            for (std::int64_t k = std::max(*it, s0); k < std::min(*it + length, s1); ++k) {
                const float v = click_[static_cast<std::size_t>(k - *it)];
                for (std::size_t c = 0; c < ch; ++c) out[static_cast<std::size_t>(k - s0) * ch + c] += v;
            }
        }
    }
    limiter_.process(out, static_cast<std::size_t>(frames));
    for (std::size_t i = 0; i < static_cast<std::size_t>(frames) * ch; ++i) out[i] = std::clamp(out[i], -1.0f, 1.0f);
    pos_ = s1;
}

void AudioMixer::setClicks(std::vector<std::int64_t> timelineNs)
{
    clicks_.clear();
    for (std::int64_t ns : timelineNs) clicks_.push_back(toSamples(std::max<std::int64_t>(ns, 0), rate_));
    std::sort(clicks_.begin(), clicks_.end());
    if (!clicks_.empty() && click_.empty()) click_ = clickSound(rate_);
}

std::vector<float> AudioMixer::clickSound(int sampleRate)
{
    // Two quickly dying tones, like a mouse button: a body at 1.8 kHz and a snap at 4.2 kHz.
    const auto n = static_cast<std::size_t>(kClickSeconds * sampleRate);
    std::vector<float> out(n);
    constexpr double kTau = 6.283185307179586;
    for (std::size_t i = 0; i < n; ++i) {
        const double t = static_cast<double>(i) / sampleRate;
        const double v = std::sin(kTau * 1800 * t) * std::exp(-t / 0.002) + 0.5 * std::sin(kTau * 4200 * t) * std::exp(-t / 0.0012);
        out[i] = static_cast<float>(v / 1.25 * kClickGain);
    }
    return out;
}

} // namespace camawesome::media
