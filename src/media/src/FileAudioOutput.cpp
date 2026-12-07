// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
#include "awesomecam/media/AudioOutput.hpp"

#include <atomic>
#include <chrono>
#include <cstring>
#include <fstream>
#include <stdexcept>
#include <thread>
#include <vector>

namespace awesomecam::media {

namespace {

// Writes what it pulls, 10 ms at a time on the clock, to a 32-bit float WAV; the sizes go in at the end.
class FileAudioOutput final : public AudioOutput {
public:
    FileAudioOutput(const std::string& path, int sampleRate, int channels, Pull pull)
        : path_(path), rate_(sampleRate), channels_(channels), pull_(std::move(pull)), file_(path, std::ios::binary)
    {
        if (!file_) throw std::runtime_error("cannot write " + path);
        writeHeader(0);
        thread_ = std::thread([this] { run(); });
    }

    ~FileAudioOutput() override
    {
        stop_ = true;
        if (thread_.joinable()) thread_.join();
        file_.seekp(0);
        writeHeader(frames_ * static_cast<std::uint32_t>(channels_) * 4);
    }

    [[nodiscard]] std::string name() const override { return path_; }
    [[nodiscard]] std::int64_t latencyNs() const override { return 0; }

private:
    template <typename T>
    void put(T v)
    {
        file_.write(reinterpret_cast<const char*>(&v), sizeof v);
    }

    void writeHeader(std::uint32_t dataBytes)
    {
        file_.write("RIFF", 4);
        put<std::uint32_t>(36 + dataBytes);
        file_.write("WAVEfmt ", 8);
        put<std::uint32_t>(16);
        put<std::uint16_t>(3); // IEEE float
        put<std::uint16_t>(static_cast<std::uint16_t>(channels_));
        put<std::uint32_t>(static_cast<std::uint32_t>(rate_));
        put<std::uint32_t>(static_cast<std::uint32_t>(rate_ * channels_ * 4));
        put<std::uint16_t>(static_cast<std::uint16_t>(channels_ * 4));
        put<std::uint16_t>(32);
        file_.write("data", 4);
        put<std::uint32_t>(dataBytes);
    }

    void run()
    {
        using Clock = std::chrono::steady_clock;
        const Clock::time_point start = Clock::now();
        std::vector<float> buffer;
        while (!stop_) {
            // Every sample due by now, so the file keeps pace with the clock.
            const auto elapsed = std::chrono::duration_cast<std::chrono::microseconds>(Clock::now() - start).count();
            const auto due = static_cast<std::uint32_t>(elapsed * rate_ / 1'000'000);
            if (due > frames_) {
                const std::uint32_t n = due - frames_;
                buffer.assign(static_cast<std::size_t>(n) * static_cast<std::size_t>(channels_), 0.0f);
                pull_(buffer.data(), static_cast<int>(n));
                file_.write(reinterpret_cast<const char*>(buffer.data()), static_cast<std::streamsize>(buffer.size() * sizeof(float)));
                frames_ = due;
            }
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        }
    }

    std::string path_;
    int rate_;
    int channels_;
    Pull pull_;
    std::ofstream file_;
    std::uint32_t frames_ = 0;
    std::atomic<bool> stop_{false};
    std::thread thread_;
};

} // namespace

std::unique_ptr<AudioOutput> AudioOutput::openFile(const std::string& wavPath, int sampleRate, int channels, Pull pull)
{
    return std::make_unique<FileAudioOutput>(wavPath, sampleRate, channels, std::move(pull));
}

} // namespace awesomecam::media
