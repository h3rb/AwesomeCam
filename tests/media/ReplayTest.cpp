// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
// Replay recordings: the encoders run as usual, but the last seconds stay in memory and saveReplay() writes
// them to a file of their own, starting on a keyframe and timed from zero. Needs a GPU with a hardware
// H.264 encoder; skips where there is none (CI VMs).
#include "awesomecam/media/AudioReader.hpp"
#include "awesomecam/media/Recording.hpp"
#include "awesomecam/media/VideoDecoder.hpp"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <windows.h>
#include <d3d11_4.h>

#include <winrt/base.h>

#include <chrono>
#include <cmath>
#include <filesystem>
#include <memory>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

using namespace awesomecam;
namespace fs = std::filesystem;

namespace {

winrt::com_ptr<ID3D11Device> makeDevice()
{
    const D3D_FEATURE_LEVEL levels[] = {D3D_FEATURE_LEVEL_11_1, D3D_FEATURE_LEVEL_11_0};
    winrt::com_ptr<ID3D11Device> device;
    const UINT flags = D3D11_CREATE_DEVICE_BGRA_SUPPORT | D3D11_CREATE_DEVICE_VIDEO_SUPPORT;
    if (FAILED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, flags, levels, ARRAYSIZE(levels),
                                 D3D11_SDK_VERSION, device.put(), nullptr, nullptr))) {
        return nullptr;
    }
    if (auto mt = device.try_as<ID3D11Multithread>()) {
        mt->SetMultithreadProtected(TRUE);
    }
    return device;
}

// A BGRA texture like the ones Windows.Graphics.Capture delivers, filled with one grey level.
winrt::com_ptr<ID3D11Texture2D> makeGreyTexture(ID3D11Device* device, int width, int height, float level)
{
    D3D11_TEXTURE2D_DESC desc{};
    desc.Width = static_cast<UINT>(width);
    desc.Height = static_cast<UINT>(height);
    desc.MipLevels = 1;
    desc.ArraySize = 1;
    desc.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
    desc.SampleDesc.Count = 1;
    desc.Usage = D3D11_USAGE_DEFAULT;
    desc.BindFlags = D3D11_BIND_RENDER_TARGET | D3D11_BIND_SHADER_RESOURCE;
    winrt::com_ptr<ID3D11Texture2D> texture;
    winrt::check_hresult(device->CreateTexture2D(&desc, nullptr, texture.put()));
    winrt::com_ptr<ID3D11RenderTargetView> rtv;
    winrt::check_hresult(device->CreateRenderTargetView(texture.get(), nullptr, rtv.put()));
    winrt::com_ptr<ID3D11DeviceContext> context;
    device->GetImmediateContext(context.put());
    const float colour[4] = {level, level, level, 1.0f};
    context->ClearRenderTargetView(rtv.get(), colour);
    return texture;
}

double meanLuma(const media::DecodedFrame& frame)
{
    double sum = 0;
    for (int y = 0; y < frame.height; ++y) {
        const std::uint8_t* row = frame.planes[0] + static_cast<std::ptrdiff_t>(y) * frame.strides[0];
        for (int x = 0; x < frame.width; ++x) sum += row[x];
    }
    return sum / (static_cast<double>(frame.width) * frame.height);
}

} // namespace

TEST_CASE("a replay recording keeps the last seconds and saves them on demand", "[media][gpu]")
{
    auto device = makeDevice();
    if (!device) SKIP("no hardware D3D11 device");

    constexpr int kWidth = 320;
    constexpr int kHeight = 240;
    constexpr int kFps = 30;
    constexpr int kSeconds = 6;
    // One grey level per second of recording, so the saved replay shows which second it starts in.
    const auto level = [](int second) { return 0.1f + 0.15f * static_cast<float>(second); };
    std::vector<winrt::com_ptr<ID3D11Texture2D>> sources;
    for (int s = 0; s < kSeconds; ++s) sources.push_back(makeGreyTexture(device.get(), kWidth, kHeight, level(s)));

    const fs::path buffer = fs::temp_directory_path() / "awesomecam-replay-test-buffer.mkv";
    const fs::path saved = fs::temp_directory_path() / "awesomecam-replay-test.mkv";
    fs::remove(buffer);
    fs::remove(saved);

    media::RecordingOptions ro;
    ro.replaySeconds = 2;
    auto recording = media::createRecording(buffer.string(), ro);
    REQUIRE(recording != nullptr);
    media::EncoderOptions eo;
    eo.width = kWidth;
    eo.height = kHeight;
    eo.fps = kFps;
    eo.offline = true;
    media::VideoEncoder* video = nullptr;
    try {
        video = &recording->addVideo(eo, device.get());
    } catch (const std::exception& e) {
        SKIP(std::string("no hardware encoder: ") + e.what());
    }
    media::AudioTrackOptions ao;
    ao.title = "Test mic";
    ao.offline = true;
    capture::AudioFormat format;
    format.channels = 1;
    auto& audio = recording->addAudio(ao, format, false);

    constexpr std::int64_t kOrigin = 1'000'000'000;
    recording->start(kOrigin);
    std::vector<float> tone(480);
    for (int i = 0; i < 480; ++i) tone[static_cast<std::size_t>(i)] = 0.25f * std::sin(static_cast<float>(i) * 0.0575f);
    for (int i = 0; i < kSeconds * kFps; ++i) {
        capture::VideoFrame frame;
        frame.kind = capture::NativeKind::D3D11Texture;
        frame.texture = sources[static_cast<std::size_t>(i / kFps)].get();
        frame.width = kWidth;
        frame.height = kHeight;
        frame.index = static_cast<std::uint64_t>(i);
        frame.timestampNs = kOrigin + i * 1'000'000'000LL / kFps;
        frame.crop = capture::Rect{0, 0, kWidth, kHeight};
        video->submit(frame);
        // 10 ms audio packets, up to this frame's time.
        for (int k = i * 100 / kFps; k < (i + 1) * 100 / kFps; ++k) {
            capture::AudioPacket p;
            p.samples = tone.data();
            p.frames = 480;
            p.timestampNs = kOrigin + k * 10'000'000LL;
            p.arrivalNs = p.timestampNs;
            p.devicePosition = static_cast<std::uint64_t>(k) * 480;
            audio.submit(p);
        }
    }
    // The encoders run on their own threads; give them time to hand every packet to the muxer.
    std::this_thread::sleep_for(std::chrono::milliseconds(1500));

    const double seconds = recording->saveReplay(saved.string());
    CHECK(seconds >= 2.0);
    CHECK(seconds < 3.1);
    CHECK_FALSE(fs::exists(buffer)); // a replay recording writes nothing until it is asked to

    {
        media::DecoderOptions options;
        options.hardware = "software";
        auto decoder = media::VideoDecoder::open(saved.string(), options);
        int frames = 0;
        double firstLuma = -1;
        std::int64_t firstPts = -1;
        while (auto frame = decoder->next()) {
            if (frames == 0) {
                firstPts = frame->ptsNs;
                firstLuma = meanLuma(*frame);
            }
            ++frames;
        }
        INFO("frames " << frames << ", first luma " << firstLuma);
        CHECK(firstPts < 50'000'000); // timed from zero
        CHECK(frames >= 2 * kFps);
        CHECK(frames <= 3 * kFps + 5);
        // It starts on the keyframe at 3 s, the last one before the cut at about 3.97 s: luma of level(3).
        CHECK(std::abs(firstLuma - (16.0 + 219.0 * level(3))) < 12.0);
    }
    {
        auto reader = media::AudioReader::open(saved.string());
        CHECK(reader->streams() == 1);
        CHECK_THAT(static_cast<double>(reader->durationNs()) / 1e9, Catch::Matchers::WithinAbs(seconds, 0.3));
    }

    // The recording goes on, and a second save works too.
    CHECK(recording->saveReplay(saved.string()) >= 2.0);
    recording->finish(kOrigin + kSeconds * 1'000'000'000LL);
    CHECK_FALSE(fs::exists(buffer));
    fs::remove(saved);
}

TEST_CASE("an ordinary recording has no replay to save", "[media]")
{
    const fs::path path = fs::temp_directory_path() / "awesomecam-replay-test-plain.mkv";
    auto recording = media::createRecording(path.string());
    if (recording == nullptr) SKIP("no FFmpeg");
    CHECK_THROWS_AS(recording->saveReplay(path.string() + ".replay.mkv"), std::logic_error);
}
