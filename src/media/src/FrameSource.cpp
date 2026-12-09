// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
#include "canawesome/media/FrameSource.hpp"

#include <algorithm>
#include <chrono>
#include <limits>

namespace canawesome::media {

namespace {

// A jump at most this far ahead of the decoder's position is served by decoding forward, which beats a
// seek as long as the jump stays inside the current group of pictures (recordings use 2 s).
constexpr std::int64_t kForwardWindowNs = 1'000'000'000;

} // namespace

int pickFrame(const std::deque<std::shared_ptr<DecodedFrame>>& frames, std::int64_t t)
{
    int found = -1;
    for (std::size_t i = 0; i < frames.size(); ++i) {
        if (frames[i]->ptsNs > t) break;
        found = static_cast<int>(i);
    }
    return found;
}

bool covers(const DecodedFrame& f, std::int64_t t)
{
    return f.ptsNs <= t && t < f.ptsNs + std::max<std::int64_t>(f.durationNs, 1);
}

FrameSource::FrameSource(std::unique_ptr<VideoDecoder> decoder, int readAhead)
    : decoder_(std::move(decoder)), info_(decoder_->info()), description_(decoder_->describe()),
      readAhead_(std::max(2, readAhead))
{
    worker_ = std::thread([this] { run(); });
}

FrameSource::~FrameSource()
{
    {
        std::lock_guard lock(mutex_);
        stop_ = true;
    }
    wake_.notify_all();
    worker_.join();
}

void FrameSource::seek(std::int64_t ptsNs)
{
    {
        std::lock_guard lock(mutex_);
        playing_ = false;
        target_ = ptsNs;
        ++generation_;
        ended_ = false;
    }
    wake_.notify_all();
}

void FrameSource::play(std::int64_t fromNs)
{
    {
        std::lock_guard lock(mutex_);
        playing_ = true;
        target_ = fromNs;
        ++generation_;
        ended_ = false;
    }
    wake_.notify_all();
}

void FrameSource::pause()
{
    std::lock_guard lock(mutex_);
    playing_ = false;
}

std::shared_ptr<const DecodedFrame> FrameSource::frameAt(std::int64_t t)
{
    bool freed = false;
    std::shared_ptr<const DecodedFrame> result;
    {
        std::lock_guard lock(mutex_);
        const int idx = pickFrame(queue_, t);
        if (idx >= 0) {
            shown_ = queue_[static_cast<std::size_t>(idx)];
            queue_.erase(queue_.begin(), queue_.begin() + idx); // keep the shown frame at the front
            freed = idx > 0;
        }
        if (playing_ && !ended_ && (shown_ == nullptr || !covers(*shown_, t))) ++stats_.underruns;
        result = shown_;
    }
    if (freed) wake_.notify_all();
    return result;
}

bool FrameSource::ready(std::int64_t t)
{
    std::lock_guard lock(mutex_);
    if (shown_ != nullptr && covers(*shown_, t)) return true;
    return std::any_of(queue_.begin(), queue_.end(), [t](const auto& f) { return covers(*f, t); });
}

FrameSource::Stats FrameSource::stats() const
{
    std::lock_guard lock(mutex_);
    Stats s = stats_;
    s.decodeMsPerFrame = s.decoded > 0 ? decodeMsTotal_ / static_cast<double>(s.decoded) : 0;
    return s;
}

void FrameSource::run()
{
    using Clock = std::chrono::steady_clock;
    std::uint64_t handled = 0;
    bool positioned = false; // lastPts is the decoder's real position
    std::int64_t lastPts = std::numeric_limits<std::int64_t>::min();

    // Pulls one frame with the lock released. Returns nullptr at the end of the stream.
    auto decodeOne = [&](std::unique_lock<std::mutex>& lock, std::int64_t keepFrom) {
        lock.unlock();
        const auto start = Clock::now();
        std::shared_ptr<DecodedFrame> f;
        try {
            f = decoder_->next(keepFrom);
        } catch (...) {
            f = nullptr; // a damaged stream ends the track rather than the app
        }
        const double ms = std::chrono::duration<double, std::milli>(Clock::now() - start).count();
        lock.lock();
        if (f != nullptr) {
            ++stats_.decoded;
            decodeMsTotal_ += ms;
            lastPts = f->ptsNs;
            positioned = true;
        } else {
            ended_ = true;
        }
        return f;
    };

    std::unique_lock lock(mutex_);
    for (;;) {
        wake_.wait(lock, [&] {
            return stop_ || generation_ != handled ||
                   (playing_ && !ended_ && queue_.size() < static_cast<std::size_t>(readAhead_));
        });
        if (stop_) return;

        if (generation_ != handled) {
            handled = generation_;
            const std::int64_t target = target_;
            // Already decoded (a small step, or read-ahead covers it)?
            const auto it = std::find_if(queue_.begin(), queue_.end(), [&](const auto& f) { return covers(*f, target); });
            if (it != queue_.end()) {
                queue_.erase(queue_.begin(), it);
                if (!playing_) queue_.resize(1);
                continue;
            }
            queue_.clear();
            const bool forward = positioned && target >= lastPts && target - lastPts <= kForwardWindowNs;
            if (forward) {
                ++stats_.retargets;
            } else {
                ++stats_.seeks;
                lock.unlock();
                try {
                    decoder_->seek(target);
                } catch (...) {
                }
                lock.lock();
                positioned = false;
                lastPts = std::numeric_limits<std::int64_t>::min();
            }
            // Decode up to the frame on screen at the target, dropping the ones before it. After a keyframe
            // seek the keyframe itself is kept and shown at once, so a jump answers in one decode while the
            // exact frame follows.
            bool interim = !forward;
            for (;;) {
                auto f = decodeOne(lock, interim ? std::numeric_limits<std::int64_t>::min() : target);
                if (stop_) return;
                if (f == nullptr) break;
                if (interim) {
                    interim = false;
                    if (generation_ == handled && !covers(*f, target) && f->ptsNs < target) {
                        ++stats_.interimFrames;
                        queue_.push_back(std::move(f));
                        continue;
                    }
                }
                if (generation_ != handled) {
                    // A newer jump arrived; let the loop above decide (frames passed over carry no pixels).
                    if (f->holder != nullptr) queue_.push_back(std::move(f));
                    break;
                }
                if (covers(*f, target) || f->ptsNs > target) {
                    queue_.push_back(std::move(f));
                    break;
                }
            }
            continue;
        }

        // Playing: read ahead.
        auto f = decodeOne(lock, std::numeric_limits<std::int64_t>::min());
        if (stop_) return;
        if (f != nullptr) queue_.push_back(std::move(f));
    }
}

} // namespace canawesome::media
