// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
// Linux screen capture: a screen-cast session (portal or GNOME's API) hands us a PipeWire node; this reads its
// frames. DMA-BUF frames (GPU memory, zero copy into VA-API) when the consumer can import them, else shared
// memory. The cursor arrives as metadata beside the frames and feeds the InputRecorder.
#include "LinuxCapture.hpp"

#include <pipewire/pipewire.h>
#include <spa/buffer/meta.h>
#include <spa/param/video/format-utils.h>
#include <spa/param/video/type-info.h>
#include <spa/pod/builder.h>
#include <spa/utils/result.h>

#include <algorithm>
#include <condition_variable>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <deque>
#include <mutex>
#include <stdexcept>
#include <utility>

namespace camawesome::capture {

namespace detail = linux_detail;

namespace {

// DRM fourccs (drm_fourcc.h), little-endian: XRGB8888 is B, G, R, X in memory, which SPA calls BGRx.
constexpr std::uint32_t fourcc(char a, char b, char c, char d)
{
    return static_cast<std::uint32_t>(a) | (static_cast<std::uint32_t>(b) << 8) | (static_cast<std::uint32_t>(c) << 16) |
           (static_cast<std::uint32_t>(d) << 24);
}
constexpr std::uint64_t kModLinear = 0;
constexpr std::uint64_t kModInvalid = 0x00ffffffffffffffULL; // implicit modifier

std::uint32_t drmFormatOf(spa_video_format f)
{
    switch (f) {
    case SPA_VIDEO_FORMAT_BGRx: return fourcc('X', 'R', '2', '4');
    case SPA_VIDEO_FORMAT_BGRA: return fourcc('A', 'R', '2', '4');
    case SPA_VIDEO_FORMAT_RGBx: return fourcc('X', 'B', '2', '4');
    case SPA_VIDEO_FORMAT_RGBA: return fourcc('A', 'B', '2', '4');
    default: return 0;
    }
}

// Cursor positions from stream metadata, collected for the InputRecorder.
std::mutex gCursorMutex;
bool gCursorActive = false;
std::vector<InputEvent> gCursorEvents;

class PipeWireScreenCapture final : public ScreenCapture {
public:
    PipeWireScreenCapture() { detail::ensurePipeWire(); }
    ~PipeWireScreenCapture() override { stop(); }

    void* device() const override { return nullptr; }

    Rect prepare(const CaptureOptions& options) override
    {
        if (stream_) return area_;
        options_ = options;
        std::string connector;
        const auto displays = listDisplays();
        if (options.displayIndex >= 0 && options.displayIndex < static_cast<int>(displays.size())) {
            connector = displays[static_cast<std::size_t>(options.displayIndex)].connector;
        }
        session_ = detail::openScreenCast(options, connector);
        const auto& s = session_->stream();
        area_ = s.area;

        loop_ = pw_thread_loop_new("camawesome-screen", nullptr);
        if (loop_ == nullptr) throw std::runtime_error("pw_thread_loop_new failed");
        context_ = pw_context_new(pw_thread_loop_get_loop(loop_), nullptr, 0);
        if (pw_thread_loop_start(loop_) < 0) throw std::runtime_error("PipeWire thread failed to start");

        pw_thread_loop_lock(loop_);
        core_ = s.pipewireFd >= 0 ? pw_context_connect_fd(context_, s.pipewireFd, nullptr, 0)
                                  : pw_context_connect(context_, nullptr, 0);
        if (core_ == nullptr) {
            pw_thread_loop_unlock(loop_);
            throw std::runtime_error("cannot connect to PipeWire");
        }
        stream_ = pw_stream_new(core_, "CamAwesome screen",
                                pw_properties_new(PW_KEY_MEDIA_TYPE, "Video", PW_KEY_MEDIA_CATEGORY, "Capture",
                                                  PW_KEY_MEDIA_ROLE, "Screen", nullptr));
        pw_stream_add_listener(stream_, &listener_, &kEvents, this);

        std::uint8_t buffer[2048];
        spa_pod_builder b = SPA_POD_BUILDER_INIT(buffer, sizeof(buffer));
        const spa_pod* params[2];
        std::uint32_t count = 0;
        if (options.allowDmaBuf) params[count++] = buildFormat(&b, true);
        params[count++] = buildFormat(&b, false);
        const int rc = pw_stream_connect(stream_, PW_DIRECTION_INPUT, s.nodeId,
                                         static_cast<pw_stream_flags>(PW_STREAM_FLAG_AUTOCONNECT | PW_STREAM_FLAG_MAP_BUFFERS),
                                         params, count);
        pw_thread_loop_unlock(loop_);
        if (rc < 0) throw std::runtime_error(std::string("pw_stream_connect: ") + spa_strerror(rc));

        // Wait until the format is agreed: that fixes the frame size the encoder must use.
        std::unique_lock lock(mutex_);
        if (!negotiated_.wait_for(lock, std::chrono::seconds(10), [&] { return formatReady_ || !error_.empty(); })) {
            throw std::runtime_error("PipeWire stream never agreed a format (is the compositor sending frames?)");
        }
        if (!error_.empty()) throw std::runtime_error("PipeWire stream: " + error_);
        area_.width = width_;
        area_.height = height_;
        return area_;
    }

    void start(const CaptureOptions& options, FrameCallback onFrame) override
    {
        prepare(options);
        std::lock_guard lock(mutex_);
        onFrame_ = std::move(onFrame);
    }

    void stop() override
    {
        {
            std::lock_guard lock(mutex_);
            onFrame_ = nullptr;
        }
        if (loop_) pw_thread_loop_stop(loop_);
        if (stream_) pw_stream_destroy(stream_);
        if (core_) pw_core_disconnect(core_);
        if (context_) pw_context_destroy(context_);
        if (loop_) pw_thread_loop_destroy(loop_);
        stream_ = nullptr;
        core_ = nullptr;
        context_ = nullptr;
        loop_ = nullptr;
        session_.reset();
    }

private:
    const spa_pod* buildFormat(spa_pod_builder* b, bool dmabuf) const
    {
        const int fps = options_.maxFps > 0 ? options_.maxFps : 120;
        spa_pod_frame f;
        spa_pod_builder_push_object(b, &f, SPA_TYPE_OBJECT_Format, SPA_PARAM_EnumFormat);
        spa_pod_builder_add(b, SPA_FORMAT_mediaType, SPA_POD_Id(SPA_MEDIA_TYPE_video), 0);
        spa_pod_builder_add(b, SPA_FORMAT_mediaSubtype, SPA_POD_Id(SPA_MEDIA_SUBTYPE_raw), 0);
        spa_pod_builder_add(b, SPA_FORMAT_VIDEO_format,
                            SPA_POD_CHOICE_ENUM_Id(5, SPA_VIDEO_FORMAT_BGRx, SPA_VIDEO_FORMAT_BGRx, SPA_VIDEO_FORMAT_BGRA,
                                                   SPA_VIDEO_FORMAT_RGBx, SPA_VIDEO_FORMAT_RGBA),
                            0);
        if (dmabuf) {
            // Linear is the one layout every importer understands; INVALID lets the driver pick an implicit one.
            spa_pod_frame m;
            spa_pod_builder_prop(b, SPA_FORMAT_VIDEO_modifier, SPA_POD_PROP_FLAG_MANDATORY | SPA_POD_PROP_FLAG_DONT_FIXATE);
            spa_pod_builder_push_choice(b, &m, SPA_CHOICE_Enum, 0);
            spa_pod_builder_long(b, static_cast<std::int64_t>(kModLinear));
            spa_pod_builder_long(b, static_cast<std::int64_t>(kModLinear));
            spa_pod_builder_long(b, static_cast<std::int64_t>(kModInvalid));
            spa_pod_builder_pop(b, &m);
        }
        const spa_rectangle defSize{1920, 1080}, minSize{1, 1}, maxSize{16384, 16384};
        spa_pod_builder_add(b, SPA_FORMAT_VIDEO_size, SPA_POD_CHOICE_RANGE_Rectangle(&defSize, &minSize, &maxSize), 0);
        // framerate 0/1: variable, frames come when the screen changes. maxFramerate caps it at what we record.
        const spa_fraction zero{0, 1}, maxRate{static_cast<std::uint32_t>(fps), 1};
        spa_pod_builder_add(b, SPA_FORMAT_VIDEO_framerate, SPA_POD_Fraction(&zero), 0);
        spa_pod_builder_add(b, SPA_FORMAT_VIDEO_maxFramerate, SPA_POD_CHOICE_RANGE_Fraction(&maxRate, &zero, &maxRate), 0);
        return static_cast<const spa_pod*>(spa_pod_builder_pop(b, &f));
    }

    static void onStateChanged(void* data, pw_stream_state, pw_stream_state state, const char* error)
    {
        auto* self = static_cast<PipeWireScreenCapture*>(data);
        if (state == PW_STREAM_STATE_ERROR || state == PW_STREAM_STATE_UNCONNECTED) {
            std::lock_guard lock(self->mutex_);
            self->error_ = error ? error : "stream disconnected";
            self->negotiated_.notify_all();
        }
    }

    static void onParamChanged(void* data, std::uint32_t id, const spa_pod* param)
    {
        auto* self = static_cast<PipeWireScreenCapture*>(data);
        if (param == nullptr || id != SPA_PARAM_Format) return;
        spa_video_info_raw info{};
        if (spa_format_video_raw_parse(param, &info) < 0) return;
        const bool dmabuf = spa_pod_find_prop(param, nullptr, SPA_FORMAT_VIDEO_modifier) != nullptr;

        std::uint8_t buffer[1024];
        spa_pod_builder b = SPA_POD_BUILDER_INIT(buffer, sizeof(buffer));
        const spa_pod* params[4];
        const int types = dmabuf ? (1 << SPA_DATA_DmaBuf) : ((1 << SPA_DATA_MemFd) | (1 << SPA_DATA_MemPtr));
        params[0] = static_cast<const spa_pod*>(spa_pod_builder_add_object(
            &b, SPA_TYPE_OBJECT_ParamBuffers, SPA_PARAM_Buffers, SPA_PARAM_BUFFERS_buffers,
            SPA_POD_CHOICE_RANGE_Int(8, 2, 16), SPA_PARAM_BUFFERS_dataType, SPA_POD_CHOICE_FLAGS_Int(types)));
        params[1] = static_cast<const spa_pod*>(spa_pod_builder_add_object(
            &b, SPA_TYPE_OBJECT_ParamMeta, SPA_PARAM_Meta, SPA_PARAM_META_type, SPA_POD_Id(SPA_META_Header),
            SPA_PARAM_META_size, SPA_POD_Int(sizeof(spa_meta_header))));
        params[2] = static_cast<const spa_pod*>(spa_pod_builder_add_object(
            &b, SPA_TYPE_OBJECT_ParamMeta, SPA_PARAM_Meta, SPA_PARAM_META_type, SPA_POD_Id(SPA_META_VideoCrop),
            SPA_PARAM_META_size, SPA_POD_Int(sizeof(spa_meta_region))));
        // Room for a 64x64 RGBA cursor bitmap; we only read the position, but producers expect the space.
        constexpr int kCursorMeta = sizeof(spa_meta_cursor) + sizeof(spa_meta_bitmap) + 64 * 64 * 4;
        params[3] = static_cast<const spa_pod*>(spa_pod_builder_add_object(
            &b, SPA_TYPE_OBJECT_ParamMeta, SPA_PARAM_Meta, SPA_PARAM_META_type, SPA_POD_Id(SPA_META_Cursor),
            SPA_PARAM_META_size, SPA_POD_CHOICE_RANGE_Int(kCursorMeta, static_cast<int>(sizeof(spa_meta_cursor)), kCursorMeta)));
        pw_stream_update_params(self->stream_, params, 4);

        std::lock_guard lock(self->mutex_);
        self->width_ = static_cast<int>(info.size.width);
        self->height_ = static_cast<int>(info.size.height);
        self->drmFormat_ = drmFormatOf(info.format);
        self->modifier_ = info.modifier;
        self->dmabuf_ = dmabuf;
        self->formatReady_ = true;
        self->negotiated_.notify_all();
    }

    static void onProcess(void* data)
    {
        auto* self = static_cast<PipeWireScreenCapture*>(data);
        // Take the newest buffer; older ones are stale by now.
        pw_buffer* newest = nullptr;
        while (pw_buffer* b = pw_stream_dequeue_buffer(self->stream_)) {
            if (newest) pw_stream_queue_buffer(self->stream_, newest);
            newest = b;
        }
        if (newest == nullptr) return;
        self->deliver(newest->buffer);
        pw_stream_queue_buffer(self->stream_, newest);
    }

    void deliver(spa_buffer* buffer)
    {
        const std::int64_t arrival = monotonicNowNs();
        std::int64_t pts = arrival;
        if (auto* h = static_cast<spa_meta_header*>(spa_buffer_find_meta_data(buffer, SPA_META_Header, sizeof(spa_meta_header)))) {
            if (h->flags & SPA_META_HEADER_FLAG_CORRUPTED) return;
            // Producers stamp frames with CLOCK_MONOTONIC (GNOME does). Anything far from now is another clock.
            if (h->pts > 0 && std::llabs(arrival - h->pts) < 1'000'000'000LL) pts = h->pts;
        }
        const Rect streamArea = area_;
        if (auto* c = static_cast<spa_meta_cursor*>(spa_buffer_find_meta_data(buffer, SPA_META_Cursor, sizeof(spa_meta_cursor)))) {
            if (spa_meta_cursor_is_valid(c)) {
                detail::publishCursor(pts, streamArea.x + c->position.x, streamArea.y + c->position.y);
            }
        }
        spa_data& d = buffer->datas[0];
        // Cursor-only updates carry no picture.
        if (d.chunk == nullptr || d.chunk->size == 0) return;

        VideoFrame frame;
        {
            std::lock_guard lock(mutex_);
            if (!onFrame_) return;
            frame.width = width_;
            frame.height = height_;
            frame.drmFormat = drmFormat_;
            frame.modifier = modifier_;
        }
        frame.timestampNs = pts;
        frame.index = index_++;
        Rect crop{0, 0, frame.width, frame.height};
        if (auto* r = static_cast<spa_meta_region*>(spa_buffer_find_meta_data(buffer, SPA_META_VideoCrop, sizeof(spa_meta_region)))) {
            if (spa_meta_region_is_valid(r)) {
                crop = {r->region.position.x, r->region.position.y, static_cast<int>(r->region.size.width),
                        static_cast<int>(r->region.size.height)};
            }
        }
        if (!options_.region.empty()) {
            // The region is in desktop coordinates; the stream starts at area_.x/y.
            const int x0 = std::max(crop.x, crop.x + options_.region.x - streamArea.x);
            const int y0 = std::max(crop.y, crop.y + options_.region.y - streamArea.y);
            const int x1 = std::min(crop.x + crop.width, x0 + options_.region.width);
            const int y1 = std::min(crop.y + crop.height, y0 + options_.region.height);
            crop = {x0, y0, std::max(0, x1 - x0), std::max(0, y1 - y0)};
        }
        frame.crop = crop;

        if (d.type == SPA_DATA_DmaBuf) {
            frame.kind = NativeKind::DmaBuf;
            frame.planeCount = static_cast<int>(std::min<std::uint32_t>(buffer->n_datas, 4));
            for (int i = 0; i < frame.planeCount; ++i) {
                const spa_data& p = buffer->datas[i];
                frame.planes[i] = {static_cast<int>(p.fd), p.chunk->offset, static_cast<std::uint32_t>(p.chunk->stride)};
            }
        } else if (d.data != nullptr) {
            frame.kind = NativeKind::Memory;
            frame.data = static_cast<const std::uint8_t*>(d.data) + d.chunk->offset;
            frame.stride = d.chunk->stride;
        } else {
            return;
        }
        std::lock_guard lock(mutex_);
        if (onFrame_) onFrame_(frame);
    }

    static constexpr pw_stream_events kEvents = [] {
        pw_stream_events e{};
        e.version = PW_VERSION_STREAM_EVENTS;
        e.state_changed = onStateChanged;
        e.param_changed = onParamChanged;
        e.process = onProcess;
        return e;
    }();

    CaptureOptions options_;
    std::unique_ptr<detail::ScreenCastSession> session_;
    pw_thread_loop* loop_ = nullptr;
    pw_context* context_ = nullptr;
    pw_core* core_ = nullptr;
    pw_stream* stream_ = nullptr;
    spa_hook listener_{};
    Rect area_;
    std::uint64_t index_ = 0;

    std::mutex mutex_;
    std::condition_variable negotiated_;
    bool formatReady_ = false;
    std::string error_;
    int width_ = 0;
    int height_ = 0;
    std::uint32_t drmFormat_ = 0;
    std::uint64_t modifier_ = 0;
    bool dmabuf_ = false;
    FrameCallback onFrame_;
};

// Wayland gives applications no global pointer position or clicks. The screen-cast stream's cursor metadata
// gives positions while recording; clicks would need an input-device helper (dev plan: opt-in, later).
class CursorMetaRecorder final : public InputRecorder {
public:
    void start() override
    {
        std::lock_guard lock(gCursorMutex);
        gCursorActive = true;
        gCursorEvents.clear();
    }
    void stop() override
    {
        std::lock_guard lock(gCursorMutex);
        gCursorActive = false;
    }
    std::vector<InputEvent> drain() override
    {
        std::lock_guard lock(gCursorMutex);
        return std::exchange(gCursorEvents, {});
    }
};

} // namespace

namespace linux_detail {

void ensurePipeWire()
{
    static std::once_flag once;
    std::call_once(once, [] { pw_init(nullptr, nullptr); });
}

void publishCursor(std::int64_t timestampNs, int x, int y)
{
    std::lock_guard lock(gCursorMutex);
    if (!gCursorActive) return;
    if (!gCursorEvents.empty() && gCursorEvents.back().x == x && gCursorEvents.back().y == y) return;
    InputEvent e;
    e.type = InputEvent::Type::Move;
    e.timestampNs = timestampNs;
    e.x = x;
    e.y = y;
    gCursorEvents.push_back(e);
}

} // namespace linux_detail

bool captureSupported()
{
    // A Wayland session; the portal itself is checked when a capture starts.
    return std::getenv("WAYLAND_DISPLAY") != nullptr;
}

std::unique_ptr<ScreenCapture> createScreenCapture() { return std::make_unique<PipeWireScreenCapture>(); }
std::unique_ptr<InputRecorder> createInputRecorder() { return std::make_unique<CursorMetaRecorder>(); }

std::int64_t monotonicNowNs()
{
    timespec ts{};
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return static_cast<std::int64_t>(ts.tv_sec) * 1'000'000'000LL + ts.tv_nsec;
}

} // namespace camawesome::capture
