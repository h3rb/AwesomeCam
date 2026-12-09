// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
// Webcams on Linux through V4L2: memory-mapped buffers read on our own thread, frames converted to BGRX in
// memory (the screen's shared-memory path takes them from there). Cameras inside a Flatpak need the camera
// portal, which hands out a PipeWire node instead; that comes with the Flatpak build.
#include "CameraConvert.hpp"
#include "awesomecam/capture/Camera.hpp"

#include <linux/videodev2.h>

#include <algorithm>
#include <cmath>
#include <cerrno>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <map>
#include <mutex>
#include <stdexcept>
#include <thread>
#include <time.h>

#include <fcntl.h>
#include <poll.h>
#include <sys/eventfd.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <unistd.h>

namespace awesomecam::capture {

namespace {

namespace fs = std::filesystem;
using linux_detail::CameraModeCandidate;
using linux_detail::CameraPixel;

constexpr std::uint32_t kXR24 = 'X' | ('R' << 8) | ('2' << 16) | (static_cast<std::uint32_t>('4') << 24);

int xioctl(int fd, unsigned long request, void* arg)
{
    int r = 0;
    do {
        r = ::ioctl(fd, request, arg);
    } while (r == -1 && errno == EINTR);
    return r;
}

std::string errnoText(const std::string& what) { return what + ": " + std::strerror(errno); }

bool pixelOf(std::uint32_t fourcc, CameraPixel& out)
{
    switch (fourcc) {
    case V4L2_PIX_FMT_YUYV: out = CameraPixel::YUYV; return true;
    case V4L2_PIX_FMT_UYVY: out = CameraPixel::UYVY; return true;
    case V4L2_PIX_FMT_NV12: out = CameraPixel::NV12; return true;
    case V4L2_PIX_FMT_MJPEG:
    case V4L2_PIX_FMT_JPEG: out = CameraPixel::MJPG; return true;
    default: return false;
    }
}

std::uint32_t capsOf(const v4l2_capability& cap)
{
    return (cap.capabilities & V4L2_CAP_DEVICE_CAPS) != 0 ? cap.device_caps : cap.capabilities;
}

// A node we can record from: single-planar capture with streaming and at least one format we read.
// UVC drivers add a metadata node per camera; it has no video formats and is skipped here.
bool usableNode(int fd, v4l2_capability& cap)
{
    std::memset(&cap, 0, sizeof cap);
    if (xioctl(fd, VIDIOC_QUERYCAP, &cap) != 0) return false;
    const std::uint32_t caps = capsOf(cap);
    if ((caps & V4L2_CAP_VIDEO_CAPTURE) == 0 || (caps & V4L2_CAP_STREAMING) == 0) return false;
    for (std::uint32_t i = 0;; ++i) {
        v4l2_fmtdesc f{};
        f.index = i;
        f.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
        if (xioctl(fd, VIDIOC_ENUM_FMT, &f) != 0) return false;
        CameraPixel p{};
        if (pixelOf(f.pixelformat, p)) return true;
    }
}

// /dev/v4l/by-id names survive reboots and replugging into another port; /dev/videoN does not.
std::map<std::string, std::string> stableNames()
{
    std::map<std::string, std::string> out;
    std::error_code ec;
    for (const auto& e : fs::directory_iterator("/dev/v4l/by-id", ec)) {
        const fs::path target = fs::canonical(e.path(), ec);
        if (!ec && out.find(target.string()) == out.end()) out[target.string()] = e.path().string();
    }
    return out;
}

void addIntervals(int fd, std::uint32_t fourcc, CameraPixel pixel, int w, int h, double wantFps, std::vector<CameraModeCandidate>& out)
{
    bool any = false;
    for (std::uint32_t i = 0;; ++i) {
        v4l2_frmivalenum iv{};
        iv.index = i;
        iv.pixel_format = fourcc;
        iv.width = static_cast<std::uint32_t>(w);
        iv.height = static_cast<std::uint32_t>(h);
        if (xioctl(fd, VIDIOC_ENUM_FRAMEINTERVALS, &iv) != 0) break;
        if (iv.type == V4L2_FRMIVAL_TYPE_DISCRETE) {
            if (iv.discrete.numerator == 0 || iv.discrete.denominator == 0) continue;
            out.push_back({w, h, static_cast<double>(iv.discrete.denominator) / iv.discrete.numerator, pixel,
                           iv.discrete.numerator, iv.discrete.denominator});
            any = true;
        } else {
            // A range: ask for the wanted rate, clamped to what the camera allows.
            const auto& sw = iv.stepwise;
            const double fastest = sw.min.numerator > 0 ? static_cast<double>(sw.min.denominator) / sw.min.numerator : wantFps;
            const double slowest = sw.max.numerator > 0 ? static_cast<double>(sw.max.denominator) / sw.max.numerator : wantFps;
            const double fps = std::clamp(wantFps, std::min(slowest, fastest), std::max(slowest, fastest));
            out.push_back({w, h, fps, pixel, 1000, static_cast<std::uint32_t>(std::lround(fps * 1000))});
            any = true;
            break;
        }
    }
    if (!any) out.push_back({w, h, 30, pixel, 1, 30}); // the driver does not say: most cameras run 30
}

std::vector<CameraModeCandidate> enumerateModes(int fd, int wantWidth, int wantHeight, double wantFps)
{
    std::vector<CameraModeCandidate> out;
    for (std::uint32_t fi = 0;; ++fi) {
        v4l2_fmtdesc f{};
        f.index = fi;
        f.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
        if (xioctl(fd, VIDIOC_ENUM_FMT, &f) != 0) break;
        CameraPixel pixel{};
        if (!pixelOf(f.pixelformat, pixel)) continue;
        for (std::uint32_t si = 0;; ++si) {
            v4l2_frmsizeenum s{};
            s.index = si;
            s.pixel_format = f.pixelformat;
            if (xioctl(fd, VIDIOC_ENUM_FRAMESIZES, &s) != 0) break;
            if (s.type == V4L2_FRMSIZE_TYPE_DISCRETE) {
                addIntervals(fd, f.pixelformat, pixel, static_cast<int>(s.discrete.width), static_cast<int>(s.discrete.height), wantFps, out);
            } else {
                // A range: the wanted size snapped to the steps, and the largest.
                const auto& sw = s.stepwise;
                auto snap = [](int want, std::uint32_t lo, std::uint32_t hi, std::uint32_t step) {
                    const int st = std::max<int>(1, static_cast<int>(step));
                    const int v = std::clamp(want, static_cast<int>(lo), static_cast<int>(hi));
                    return static_cast<int>(lo) + (v - static_cast<int>(lo)) / st * st;
                };
                addIntervals(fd, f.pixelformat, pixel, snap(wantWidth, sw.min_width, sw.max_width, sw.step_width),
                             snap(wantHeight, sw.min_height, sw.max_height, sw.step_height), wantFps, out);
                addIntervals(fd, f.pixelformat, pixel, static_cast<int>(sw.max_width), static_cast<int>(sw.max_height), wantFps, out);
                break;
            }
        }
    }
    return out;
}

std::uint32_t fourccOf(CameraPixel p)
{
    switch (p) {
    case CameraPixel::YUYV: return V4L2_PIX_FMT_YUYV;
    case CameraPixel::UYVY: return V4L2_PIX_FMT_UYVY;
    case CameraPixel::NV12: return V4L2_PIX_FMT_NV12;
    case CameraPixel::MJPG: return V4L2_PIX_FMT_MJPEG;
    }
    return 0;
}

std::int64_t timevalNs(const timeval& tv)
{
    return static_cast<std::int64_t>(tv.tv_sec) * 1'000'000'000LL + static_cast<std::int64_t>(tv.tv_usec) * 1000LL;
}

class V4l2Camera final : public CameraCapture {
public:
    ~V4l2Camera() override
    {
        stop();
        for (auto& b : buffers_) {
            if (b.data != MAP_FAILED && b.data != nullptr) ::munmap(b.data, b.length);
        }
        if (fd_ >= 0) ::close(fd_);
        if (wake_ >= 0) ::close(wake_);
    }

    CameraMode open(const CameraOptions& options) override
    {
        fd_ = ::open(options.id.c_str(), O_RDWR | O_NONBLOCK | O_CLOEXEC);
        if (fd_ < 0) throw std::runtime_error(errnoText("cannot open camera " + options.id));
        v4l2_capability cap{};
        if (!usableNode(fd_, cap)) throw std::runtime_error(options.id + " is not a camera this build can read");
        name_ = reinterpret_cast<const char*>(cap.card);

        const auto modes = enumerateModes(fd_, options.width, options.height, options.fps);
        const int pick = linux_detail::pickCameraMode(modes, options.width, options.height, options.fps);
        if (pick < 0) throw std::runtime_error(name_ + ": no usable video mode");
        const CameraModeCandidate& m = modes[static_cast<std::size_t>(pick)];

        v4l2_format fmt{};
        fmt.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
        fmt.fmt.pix.width = static_cast<std::uint32_t>(m.width);
        fmt.fmt.pix.height = static_cast<std::uint32_t>(m.height);
        fmt.fmt.pix.pixelformat = fourccOf(m.pixel);
        fmt.fmt.pix.field = V4L2_FIELD_ANY;
        if (xioctl(fd_, VIDIOC_S_FMT, &fmt) != 0) throw std::runtime_error(errnoText(name_ + ": set format"));
        CameraPixel got{};
        if (!pixelOf(fmt.fmt.pix.pixelformat, got)) throw std::runtime_error(name_ + ": the driver chose a format we cannot read");
        pixel_ = got;
        width_ = static_cast<int>(fmt.fmt.pix.width);
        height_ = static_cast<int>(fmt.fmt.pix.height);
        stride_ = static_cast<int>(fmt.fmt.pix.bytesperline);
        if (stride_ <= 0) stride_ = pixel_ == CameraPixel::NV12 ? width_ : width_ * 2;

        double fps = m.fps;
        v4l2_streamparm parm{};
        parm.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
        if (xioctl(fd_, VIDIOC_G_PARM, &parm) == 0 && (parm.parm.capture.capability & V4L2_CAP_TIMEPERFRAME) != 0) {
            parm.parm.capture.timeperframe.numerator = m.intervalNum;
            parm.parm.capture.timeperframe.denominator = m.intervalDen;
            if (xioctl(fd_, VIDIOC_S_PARM, &parm) == 0 && parm.parm.capture.timeperframe.numerator > 0) {
                fps = static_cast<double>(parm.parm.capture.timeperframe.denominator) / parm.parm.capture.timeperframe.numerator;
            }
        }

        v4l2_requestbuffers req{};
        req.count = 4;
        req.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
        req.memory = V4L2_MEMORY_MMAP;
        if (xioctl(fd_, VIDIOC_REQBUFS, &req) != 0 || req.count < 2) throw std::runtime_error(errnoText(name_ + ": buffers"));
        buffers_.resize(req.count);
        for (std::uint32_t i = 0; i < req.count; ++i) {
            v4l2_buffer b{};
            b.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
            b.memory = V4L2_MEMORY_MMAP;
            b.index = i;
            if (xioctl(fd_, VIDIOC_QUERYBUF, &b) != 0) throw std::runtime_error(errnoText(name_ + ": query buffer"));
            buffers_[i].length = b.length;
            buffers_[i].data = ::mmap(nullptr, b.length, PROT_READ | PROT_WRITE, MAP_SHARED, fd_, b.m.offset);
            if (buffers_[i].data == MAP_FAILED) throw std::runtime_error(errnoText(name_ + ": map buffer"));
        }
        bgrx_.resize(static_cast<std::size_t>(width_) * static_cast<std::size_t>(height_) * 4);
        mode_ = CameraMode{width_, height_, fps, linux_detail::cameraPixelName(pixel_)};
        return mode_;
    }

    void* device() const override { return nullptr; }

    void start(FrameCallback onFrame) override
    {
        if (fd_ < 0) throw std::logic_error("camera not open");
        for (std::uint32_t i = 0; i < buffers_.size(); ++i) {
            v4l2_buffer b{};
            b.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
            b.memory = V4L2_MEMORY_MMAP;
            b.index = i;
            if (xioctl(fd_, VIDIOC_QBUF, &b) != 0) throw std::runtime_error(errnoText(name_ + ": queue buffer"));
        }
        int type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
        if (xioctl(fd_, VIDIOC_STREAMON, &type) != 0) throw std::runtime_error(errnoText(name_ + ": start streaming"));
        streaming_ = true;
        wake_ = ::eventfd(0, EFD_CLOEXEC | EFD_NONBLOCK);
        onFrame_ = std::move(onFrame);
        thread_ = std::thread([this] { run(); });
    }

    void stop() override
    {
        if (thread_.joinable()) {
            const std::uint64_t one = 1;
            [[maybe_unused]] const auto n = ::write(wake_, &one, sizeof one);
            thread_.join();
        }
        if (streaming_) {
            int type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
            xioctl(fd_, VIDIOC_STREAMOFF, &type);
            streaming_ = false;
        }
        onFrame_ = nullptr;
    }

    CameraStats stats() const override
    {
        std::lock_guard lock(statsMutex_);
        return stats_;
    }

private:
    struct Buffer {
        void* data = nullptr;
        std::size_t length = 0;
    };

    void run()
    {
        std::uint64_t index = 0;
        bool haveSequence = false;
        std::uint32_t lastSequence = 0;
        int failures = 0;
        for (;;) {
            pollfd fds[2] = {{fd_, POLLIN, 0}, {wake_, POLLIN, 0}};
            const int r = ::poll(fds, 2, 1000);
            if (r < 0 && errno == EINTR) continue;
            if (r < 0 || (fds[1].revents & POLLIN) != 0) return;
            if ((fds[0].revents & (POLLERR | POLLHUP)) != 0) {
                std::lock_guard lock(statsMutex_);
                ++stats_.readErrors; // unplugged
                return;
            }
            if ((fds[0].revents & POLLIN) == 0) continue;

            v4l2_buffer b{};
            b.type = V4L2_BUF_TYPE_VIDEO_CAPTURE;
            b.memory = V4L2_MEMORY_MMAP;
            if (xioctl(fd_, VIDIOC_DQBUF, &b) != 0) {
                if (errno == EAGAIN) continue;
                std::lock_guard lock(statsMutex_);
                ++stats_.readErrors;
                if (++failures > 50) return;
                continue;
            }
            const std::int64_t arrival = monotonicNowNs();
            deliver(b, arrival, index, haveSequence, lastSequence);
            xioctl(fd_, VIDIOC_QBUF, &b);
        }
    }

    void deliver(const v4l2_buffer& b, std::int64_t arrival, std::uint64_t& index, bool& haveSequence, std::uint32_t& lastSequence)
    {
        std::unique_lock lock(statsMutex_);
        if (haveSequence && b.sequence > lastSequence + 1) ++stats_.gaps;
        haveSequence = true;
        lastSequence = b.sequence;
        if ((b.flags & V4L2_BUF_FLAG_ERROR) != 0 || b.index >= buffers_.size()) {
            ++stats_.readErrors;
            return;
        }
        const auto* src = static_cast<const std::uint8_t*>(buffers_[b.index].data);
        std::string why;
        if (!linux_detail::convertToBgrx(pixel_, src, b.bytesused, width_, height_, stride_, bgrx_.data(), width_ * 4, &why)) {
            ++stats_.readErrors;
            return;
        }
        // UVC stamps buffers on CLOCK_MONOTONIC when the first packet of the frame arrived. A stamp that is
        // not within a second before arrival is on another clock and is not used.
        std::int64_t ts = arrival;
        const char* clock = "arrival";
        stats_.lagMs = 0;
        if ((b.flags & V4L2_BUF_FLAG_TIMESTAMP_MASK) == V4L2_BUF_FLAG_TIMESTAMP_MONOTONIC) {
            const std::int64_t device = timevalNs(b.timestamp);
            if (device > 0 && device <= arrival && arrival - device < 1'000'000'000LL) {
                ts = device;
                clock = "device";
                stats_.lagMs = static_cast<double>(arrival - device) / 1e6;
            }
        }
        VideoFrame frame;
        frame.timestampNs = ts;
        frame.index = index++;
        frame.width = width_;
        frame.height = height_;
        frame.kind = NativeKind::Memory;
        frame.drmFormat = kXR24;
        frame.data = bgrx_.data();
        frame.stride = width_ * 4;
        frame.crop = {0, 0, width_, height_};
        ++stats_.frames;
        stats_.clock = clock;
        lock.unlock();
        if (onFrame_) onFrame_(frame);
    }

    int fd_ = -1;
    int wake_ = -1;
    bool streaming_ = false;
    std::string name_;
    CameraPixel pixel_ = CameraPixel::YUYV;
    int width_ = 0;
    int height_ = 0;
    int stride_ = 0;
    CameraMode mode_;
    std::vector<Buffer> buffers_;
    std::vector<std::uint8_t> bgrx_;
    FrameCallback onFrame_;
    std::thread thread_;
    mutable std::mutex statsMutex_;
    CameraStats stats_;
};

} // namespace

std::vector<CameraInfo> listCameras()
{
    std::vector<std::pair<int, CameraInfo>> found;
    const auto stable = stableNames();
    std::error_code ec;
    for (const auto& e : fs::directory_iterator("/dev", ec)) {
        const std::string name = e.path().filename().string();
        if (name.rfind("video", 0) != 0) continue;
        char* end = nullptr;
        const long n = std::strtol(name.c_str() + 5, &end, 10);
        if (end == name.c_str() + 5 || *end != '\0') continue;
        const int fd = ::open(e.path().c_str(), O_RDWR | O_NONBLOCK | O_CLOEXEC);
        if (fd < 0) continue;
        v4l2_capability cap{};
        const bool ok = usableNode(fd, cap);
        ::close(fd);
        if (!ok) continue;
        const auto s = stable.find(e.path().string());
        CameraInfo info;
        info.id = s != stable.end() ? s->second : e.path().string();
        info.name = reinterpret_cast<const char*>(cap.card);
        found.emplace_back(static_cast<int>(n), std::move(info));
    }
    std::sort(found.begin(), found.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
    std::vector<CameraInfo> out;
    for (auto& f : found) out.push_back(std::move(f.second));
    return out;
}

std::unique_ptr<CameraCapture> createCameraCapture() { return std::make_unique<V4l2Camera>(); }

} // namespace awesomecam::capture
