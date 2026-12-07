// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
// recorder::Session without hardware: an injected screen source (SessionOptions::screenSource) feeding a
// measure-only session (empty path), the setup awesomecam-cli capture --synthetic uses without --out.
#include "awesomecam/recorder/Session.hpp"

#include <catch2/catch_test_macros.hpp>

#include <atomic>
#include <memory>
#include <thread>

namespace cap = awesomecam::capture;
namespace rec = awesomecam::recorder;

namespace {

// Sends `count` frames 10 ms apart (a 100 Hz source) on its own thread, as a capture backend would.
class FakeScreen : public cap::ScreenCapture {
public:
    explicit FakeScreen(int count) : count_(count) {}
    ~FakeScreen() override { stop(); }
    FakeScreen(const FakeScreen&) = delete;
    FakeScreen& operator=(const FakeScreen&) = delete;

    [[nodiscard]] void* device() const override { return nullptr; }
    cap::Rect prepare(const cap::CaptureOptions&) override { return {0, 0, 640, 360}; }
    void start(const cap::CaptureOptions&, cap::FrameCallback onFrame) override
    {
        thread_ = std::thread([this, onFrame = std::move(onFrame)] {
            const std::int64_t t0 = cap::monotonicNowNs() + 1'000'000;
            for (int i = 0; i < count_; ++i) {
                cap::VideoFrame f;
                f.timestampNs = t0 + static_cast<std::int64_t>(i) * 10'000'000;
                f.index = static_cast<std::uint64_t>(i);
                f.width = 640;
                f.height = 360;
                f.kind = cap::NativeKind::Memory;
                f.crop = {0, 0, 640, 360};
                onFrame(f);
            }
        });
    }
    void stop() override
    {
        if (thread_.joinable()) thread_.join();
    }

private:
    int count_;
    std::thread thread_;
};

} // namespace

TEST_CASE("a measure-only session paces an injected screen source and writes nothing", "[recorder]")
{
    rec::SessionOptions o; // empty path: measure only
    o.fps = 50;
    o.sourceHz = 100;
    o.recordInput = false;
    o.screenSource = [] { return std::make_unique<FakeScreen>(30); };
    std::atomic<int> seen{0}, kept{0};
    o.onScreenFrame = [&](std::int64_t, bool k) {
        ++seen;
        if (k) ++kept;
    };

    rec::Session session;
    session.start(o);
    session.stop(); // joins the source thread, so every frame has been delivered
    const rec::SessionReport r = session.report();

    CHECK(r.area.width == 640);
    CHECK(r.area.height == 360);
    CHECK(r.screen.delivered == 30);
    CHECK(seen == 30);
    // A 100 Hz source paced to 50 fps keeps every other frame.
    CHECK(r.screen.kept == 15);
    CHECK(r.screen.skipped == 15);
    CHECK(kept == 15);
    CHECK(r.screenEncoder.packets == 0);
    CHECK(r.audio.empty());
}

TEST_CASE("a measure-only session refuses audio", "[recorder]")
{
    rec::SessionOptions o;
    o.screen = false;
    o.mics = {"any"};
    rec::Session session;
    CHECK_THROWS(session.start(o));
}
