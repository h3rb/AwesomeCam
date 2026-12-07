// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
#include "awesomecam/media/FrameSource.hpp"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <thread>

using namespace awesomecam::media;

namespace {

constexpr std::int64_t kFrameNs = 16'666'667; // 60 fps
constexpr int kFrames = 600;                  // 10 s
constexpr int kGop = 60;                      // a keyframe every second

// A 60 fps stream with a keyframe every second. Counts frames and seeks so the tests can check that the
// source decodes forward when that is cheaper.
class FakeDecoder final : public VideoDecoder {
public:
    explicit FakeDecoder(std::atomic<int>* seeks) : seeks_(seeks)
    {
        info_.width = 16;
        info_.height = 16;
        info_.frameRate = 60;
        info_.durationNs = kFrames * kFrameNs;
        info_.codec = "fake";
    }
    const StreamInfo& info() const override { return info_; }
    std::string describe() const override { return "fake"; }
    void seek(std::int64_t ptsNs) override
    {
        const int frame = static_cast<int>(std::clamp<std::int64_t>(ptsNs / kFrameNs, 0, kFrames - 1));
        next_ = frame / kGop * kGop;
        if (seeks_ != nullptr) ++*seeks_;
    }
    std::shared_ptr<DecodedFrame> next(std::int64_t keepFromNs) override
    {
        if (next_ >= kFrames) return nullptr;
        auto f = std::make_shared<DecodedFrame>();
        f->ptsNs = next_ * kFrameNs;
        f->durationNs = kFrameNs;
        f->width = 16;
        f->height = 16;
        ++next_;
        if (f->ptsNs + kFrameNs > keepFromNs) f->holder = std::make_shared<int>(0); // "pixels"
        return f;
    }

private:
    StreamInfo info_;
    int next_ = 0;
    std::atomic<int>* seeks_;
};

template <typename Pred>
bool waitFor(Pred pred)
{
    const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
    while (std::chrono::steady_clock::now() < deadline) {
        if (pred()) return true;
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    return false;
}

// A new source shows its first frame by itself (a seek to 0) once its thread starts, which can happen before
// or after a test's own first seek. Waits for that frame and zeroes the count, so a test counts only its own
// seeks whichever thread runs first.
void settle(FrameSource& source, std::atomic<int>& seeks)
{
    REQUIRE(waitFor([&] { return source.ready(0); }));
    seeks = 0;
}

} // namespace

TEST_CASE("pickFrame takes the latest frame not after t")
{
    std::deque<std::shared_ptr<DecodedFrame>> q;
    for (int i = 0; i < 3; ++i) {
        auto f = std::make_shared<DecodedFrame>();
        f->ptsNs = i * kFrameNs;
        f->durationNs = kFrameNs;
        q.push_back(f);
    }
    CHECK(pickFrame(q, -1) == -1);
    CHECK(pickFrame(q, 0) == 0);
    CHECK(pickFrame(q, kFrameNs - 1) == 0);
    CHECK(pickFrame(q, kFrameNs) == 1);
    CHECK(pickFrame(q, 10 * kFrameNs) == 2);
    CHECK(covers(*q[1], kFrameNs + 5));
    CHECK_FALSE(covers(*q[1], 2 * kFrameNs));
}

TEST_CASE("a seek shows the exact frame, with pixels")
{
    std::atomic<int> seeks{0};
    FrameSource source(std::make_unique<FakeDecoder>(&seeks));
    settle(source, seeks);
    const std::int64_t t = 250 * kFrameNs + 100; // inside frame 250
    source.seek(t);
    REQUIRE(waitFor([&] { return source.ready(t); }));
    auto f = source.frameAt(t);
    REQUIRE(f != nullptr);
    CHECK(f->ptsNs == 250 * kFrameNs);
    CHECK(f->holder != nullptr);
    CHECK(seeks.load() == 1);
}

TEST_CASE("a short jump ahead decodes forward instead of seeking")
{
    std::atomic<int> seeks{0};
    FrameSource source(std::make_unique<FakeDecoder>(&seeks));
    settle(source, seeks);
    const std::int64_t a = 130 * kFrameNs;
    source.seek(a);
    REQUIRE(waitFor([&] { return source.ready(a); }));
    const std::int64_t b = 150 * kFrameNs; // 20 frames later, inside the forward window
    source.seek(b);
    REQUIRE(waitFor([&] { return source.ready(b); }));
    CHECK(source.frameAt(b)->ptsNs == b);
    CHECK(seeks.load() == 1);
    CHECK(source.stats().retargets == 1);
}

TEST_CASE("a jump back seeks to the keyframe and shows it while decoding on")
{
    std::atomic<int> seeks{0};
    FrameSource source(std::make_unique<FakeDecoder>(&seeks));
    settle(source, seeks);
    source.seek(400 * kFrameNs);
    REQUIRE(waitFor([&] { return source.ready(400 * kFrameNs); }));
    const std::int64_t t = 75 * kFrameNs; // keyframe at 60
    source.seek(t);
    REQUIRE(waitFor([&] { return source.ready(t); }));
    CHECK(source.frameAt(t)->ptsNs == t);
    CHECK(seeks.load() == 2);
    CHECK(source.stats().interimFrames >= 1);
}

TEST_CASE("playback reads ahead and hands out frames in order")
{
    FrameSource source(std::make_unique<FakeDecoder>(nullptr), 8);
    source.play(0);
    std::int64_t last = -1;
    for (int i = 0; i < 120; ++i) {
        const std::int64_t t = i * kFrameNs + kFrameNs / 2;
        REQUIRE(waitFor([&] { return source.ready(t); }));
        auto f = source.frameAt(t);
        REQUIRE(f != nullptr);
        CHECK(f->ptsNs == i * kFrameNs);
        CHECK(f->ptsNs > last);
        last = f->ptsNs;
    }
}
