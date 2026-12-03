// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
// Linux audio capture through PipeWire: one stream per device so each lands on its own track. Microphones are
// Audio/Source nodes; system audio is an Audio/Sink captured through its monitor (stream.capture.sink).
// PipeWire's own graph already resamples and drift-corrects devices against its driver clock; we take
// samples at the device's rate and channel count and timestamp them on CLOCK_MONOTONIC, as on Windows.
#include "camawesome/capture/Audio.hpp"
#include "LinuxCapture.hpp"

#include <pipewire/extensions/metadata.h>
#include <pipewire/pipewire.h>
#include <spa/param/audio/format-utils.h>
#include <spa/pod/builder.h>
#include <spa/utils/json.h>
#include <spa/utils/result.h>

#include <algorithm>
#include <condition_variable>
#include <cstdlib>
#include <cstring>
#include <mutex>
#include <stdexcept>
#include <vector>

namespace camawesome::capture {

namespace detail = linux_detail;

namespace {

struct Node {
    std::uint32_t id = 0;
    AudioDeviceInfo info;
};

// One pass over the PipeWire registry: audio nodes and the default devices.
class Registry {
public:
    Registry()
    {
        detail::ensurePipeWire();
        loop_ = pw_main_loop_new(nullptr);
        context_ = pw_context_new(pw_main_loop_get_loop(loop_), nullptr, 0);
        core_ = pw_context_connect(context_, nullptr, 0);
        if (core_ == nullptr) return; // no PipeWire daemon: no devices
        registry_ = pw_core_get_registry(core_, PW_VERSION_REGISTRY, 0);
        static constexpr pw_registry_events kEvents = [] {
            pw_registry_events e{};
            e.version = PW_VERSION_REGISTRY_EVENTS;
            e.global = onGlobal;
            return e;
        }();
        pw_registry_add_listener(registry_, &registryHook_, &kEvents, this);
        roundtrip();
        roundtrip(); // metadata properties arrive after the bind
    }

    ~Registry()
    {
        if (metadata_) pw_proxy_destroy(reinterpret_cast<pw_proxy*>(metadata_));
        if (registry_) pw_proxy_destroy(reinterpret_cast<pw_proxy*>(registry_));
        if (core_) pw_core_disconnect(core_);
        pw_context_destroy(context_);
        pw_main_loop_destroy(loop_);
    }

    std::vector<AudioDeviceInfo> devices() const
    {
        std::vector<AudioDeviceInfo> out;
        for (int pass = 0; pass < 2; ++pass) { // microphones first, then outputs
            for (const auto& n : nodes_) {
                if (n.info.system != (pass == 1)) continue;
                AudioDeviceInfo d = n.info;
                d.isDefault = d.id == (d.system ? defaultSink_ : defaultSource_);
                out.push_back(d);
            }
        }
        return out;
    }

private:
    void roundtrip()
    {
        if (core_ == nullptr) return;
        static constexpr pw_core_events kCore = [] {
            pw_core_events e{};
            e.version = PW_VERSION_CORE_EVENTS;
            e.done = [](void* data, std::uint32_t id, int seq) {
                auto* self = static_cast<Registry*>(data);
                if (id == PW_ID_CORE && seq == self->pending_) pw_main_loop_quit(self->loop_);
            };
            return e;
        }();
        spa_hook hook{};
        pw_core_add_listener(core_, &hook, &kCore, this);
        pending_ = pw_core_sync(core_, PW_ID_CORE, 0);
        pw_main_loop_run(loop_);
        spa_hook_remove(&hook);
    }

    static void onGlobal(void* data, std::uint32_t id, std::uint32_t, const char* type, std::uint32_t,
                         const spa_dict* props)
    {
        auto* self = static_cast<Registry*>(data);
        if (props == nullptr) return;
        if (std::strcmp(type, PW_TYPE_INTERFACE_Metadata) == 0) {
            const char* name = spa_dict_lookup(props, PW_KEY_METADATA_NAME);
            if (name && std::strcmp(name, "default") == 0 && self->metadata_ == nullptr) {
                self->metadata_ = static_cast<pw_metadata*>(
                    pw_registry_bind(self->registry_, id, PW_TYPE_INTERFACE_Metadata, PW_VERSION_METADATA, 0));
                static constexpr pw_metadata_events kMeta = [] {
                    pw_metadata_events e{};
                    e.version = PW_VERSION_METADATA_EVENTS;
                    e.property = onMetadata;
                    return e;
                }();
                pw_metadata_add_listener(self->metadata_, &self->metadataHook_, &kMeta, self);
            }
            return;
        }
        if (std::strcmp(type, PW_TYPE_INTERFACE_Node) != 0) return;
        const char* cls = spa_dict_lookup(props, PW_KEY_MEDIA_CLASS);
        if (cls == nullptr) return;
        const bool source = std::strcmp(cls, "Audio/Source") == 0;
        const bool sink = std::strcmp(cls, "Audio/Sink") == 0;
        if (!source && !sink) return;
        Node n;
        n.id = id;
        const char* name = spa_dict_lookup(props, PW_KEY_NODE_NAME);
        const char* desc = spa_dict_lookup(props, PW_KEY_NODE_DESCRIPTION);
        n.info.id = name ? name : std::to_string(id);
        n.info.name = desc ? desc : n.info.id;
        n.info.system = sink;
        if (const char* rate = spa_dict_lookup(props, "audio.rate")) n.info.sampleRate = std::atoi(rate);
        if (const char* ch = spa_dict_lookup(props, PW_KEY_AUDIO_CHANNELS)) n.info.channels = std::atoi(ch);
        self->nodes_.push_back(n);
    }

    static int onMetadata(void* data, std::uint32_t, const char* key, const char*, const char* value)
    {
        auto* self = static_cast<Registry*>(data);
        if (key == nullptr || value == nullptr) return 0;
        std::string* target = nullptr;
        if (std::strcmp(key, "default.audio.sink") == 0) target = &self->defaultSink_;
        else if (std::strcmp(key, "default.audio.source") == 0) target = &self->defaultSource_;
        if (target == nullptr) return 0;
        // value is JSON: {"name":"alsa_output..."}
        spa_json it[2];
        spa_json_init(&it[0], value, std::strlen(value));
        if (spa_json_enter_object(&it[0], &it[1]) <= 0) return 0;
        char k[64];
        while (spa_json_get_string(&it[1], k, sizeof(k)) > 0) {
            char v[512];
            if (std::strcmp(k, "name") == 0 && spa_json_get_string(&it[1], v, sizeof(v)) > 0) {
                *target = v;
                break;
            }
            const char* skip = nullptr;
            if (spa_json_next(&it[1], &skip) <= 0) break;
        }
        return 0;
    }

    pw_main_loop* loop_ = nullptr;
    pw_context* context_ = nullptr;
    pw_core* core_ = nullptr;
    pw_registry* registry_ = nullptr;
    pw_metadata* metadata_ = nullptr;
    spa_hook registryHook_{};
    spa_hook metadataHook_{};
    int pending_ = 0;
    std::vector<Node> nodes_;
    std::string defaultSink_;
    std::string defaultSource_;
};

class PipeWireAudioCapture final : public AudioCapture {
public:
    PipeWireAudioCapture(AudioDeviceInfo device, bool useDefault)
        : device_(std::move(device))
    {
        loop_ = pw_thread_loop_new("camawesome-audio", nullptr);
        context_ = pw_context_new(pw_thread_loop_get_loop(loop_), nullptr, 0);
        if (pw_thread_loop_start(loop_) < 0) throw std::runtime_error("PipeWire audio thread failed to start");
        pw_thread_loop_lock(loop_);
        core_ = pw_context_connect(context_, nullptr, 0);
        if (core_ == nullptr) {
            pw_thread_loop_unlock(loop_);
            throw std::runtime_error("cannot connect to PipeWire");
        }
        pw_properties* props = pw_properties_new(PW_KEY_MEDIA_TYPE, "Audio", PW_KEY_MEDIA_CATEGORY, "Capture",
                                                 PW_KEY_MEDIA_ROLE, "Production", PW_KEY_NODE_LATENCY, "480/48000",
                                                 nullptr);
        if (!useDefault) pw_properties_set(props, PW_KEY_TARGET_OBJECT, device_.id.c_str());
        if (device_.system) pw_properties_set(props, PW_KEY_STREAM_CAPTURE_SINK, "true");
        stream_ = pw_stream_new(core_, ("CamAwesome " + device_.name).c_str(), props);
        static constexpr pw_stream_events kEvents = [] {
            pw_stream_events e{};
            e.version = PW_VERSION_STREAM_EVENTS;
            e.state_changed = onStateChanged;
            e.param_changed = onParamChanged;
            e.process = onProcess;
            return e;
        }();
        pw_stream_add_listener(stream_, &hook_, &kEvents, this);

        // F32 interleaved; rate and channels left open so we get the device's own (no resampling here).
        std::uint8_t buffer[512];
        spa_pod_builder b = SPA_POD_BUILDER_INIT(buffer, sizeof(buffer));
        spa_audio_info_raw want{};
        want.format = SPA_AUDIO_FORMAT_F32;
        const spa_pod* params[1] = {spa_format_audio_raw_build(&b, SPA_PARAM_EnumFormat, &want)};
        const int rc = pw_stream_connect(
            stream_, PW_DIRECTION_INPUT, PW_ID_ANY,
            static_cast<pw_stream_flags>(PW_STREAM_FLAG_AUTOCONNECT | PW_STREAM_FLAG_MAP_BUFFERS | PW_STREAM_FLAG_RT_PROCESS),
            params, 1);
        pw_thread_loop_unlock(loop_);
        if (rc < 0) throw std::runtime_error(std::string("audio pw_stream_connect: ") + spa_strerror(rc));

        std::unique_lock lock(mutex_);
        if (!ready_.wait_for(lock, std::chrono::seconds(5), [&] { return formatReady_ || !error_.empty(); })) {
            throw std::runtime_error("audio device '" + device_.name + "' never agreed a format");
        }
        if (!error_.empty()) throw std::runtime_error("audio device '" + device_.name + "': " + error_);
    }

    ~PipeWireAudioCapture() override
    {
        stop();
        if (loop_) pw_thread_loop_stop(loop_);
        if (stream_) pw_stream_destroy(stream_);
        if (core_) pw_core_disconnect(core_);
        if (context_) pw_context_destroy(context_);
        if (loop_) pw_thread_loop_destroy(loop_);
    }

    AudioFormat format() const override
    {
        std::lock_guard lock(mutex_);
        return format_;
    }
    const AudioDeviceInfo& device() const override { return device_; }

    void start(AudioCallback onPacket) override
    {
        std::lock_guard lock(mutex_);
        position_ = 0;
        onPacket_ = std::move(onPacket);
    }

    void stop() override
    {
        std::lock_guard lock(mutex_);
        onPacket_ = nullptr;
    }

private:
    static void onStateChanged(void* data, pw_stream_state, pw_stream_state state, const char* error)
    {
        auto* self = static_cast<PipeWireAudioCapture*>(data);
        if (state == PW_STREAM_STATE_ERROR) {
            std::lock_guard lock(self->mutex_);
            self->error_ = error ? error : "stream error";
            self->ready_.notify_all();
        }
    }

    static void onParamChanged(void* data, std::uint32_t id, const spa_pod* param)
    {
        auto* self = static_cast<PipeWireAudioCapture*>(data);
        if (param == nullptr || id != SPA_PARAM_Format) return;
        spa_audio_info_raw info{};
        if (spa_format_audio_raw_parse(param, &info) < 0) return;
        std::lock_guard lock(self->mutex_);
        self->format_.sampleRate = static_cast<int>(info.rate);
        self->format_.channels = static_cast<int>(info.channels);
        self->device_.sampleRate = self->format_.sampleRate;
        self->device_.channels = self->format_.channels;
        self->formatReady_ = true;
        self->ready_.notify_all();
    }

    static void onProcess(void* data)
    {
        auto* self = static_cast<PipeWireAudioCapture*>(data);
        // Take every waiting buffer: after a late wake-up, older ones queue up behind the newest.
        pw_buffer* buffers[16];
        int count = 0;
        while (count < 16) {
            pw_buffer* b = pw_stream_dequeue_buffer(self->stream_);
            if (b == nullptr) break;
            buffers[count++] = b;
        }
        if (count == 0) return;
        const std::int64_t arrival = monotonicNowNs();
        pw_time t{};
        pw_stream_get_time_n(self->stream_, &t, sizeof(t));
        {
            std::lock_guard lock(self->mutex_);
            const int channels = std::max(1, self->format_.channels);
            const double rate = self->format_.sampleRate > 0 ? self->format_.sampleRate : 48000.0;
            int frames[16] = {};
            std::int64_t framesTotal = 0;
            for (int i = 0; i < count; ++i) {
                const spa_data& d = buffers[i]->buffer->datas[0];
                if (d.data != nullptr && d.chunk != nullptr) {
                    frames[i] = static_cast<int>(d.chunk->size / (sizeof(float) * static_cast<unsigned>(channels)));
                    framesTotal += frames[i];
                }
            }
            // t.now: when this graph cycle started (CLOCK_MONOTONIC). t.delay: how long ago, in t.rate ticks,
            // the newest samples were captured (device and graph latency). Older buffers end where the next starts.
            std::int64_t delayNs = 0;
            if (t.rate.denom > 0) {
                delayNs = t.delay * 1'000'000'000LL * static_cast<std::int64_t>(t.rate.num) /
                          static_cast<std::int64_t>(t.rate.denom);
            }
            const std::int64_t newestStart = (t.now > 0 ? t.now : arrival) - delayNs;
            std::int64_t framesBefore = 0;
            for (int i = 0; i < count; ++i) {
                const spa_data& d = buffers[i]->buffer->datas[0];
                if (self->onPacket_ && frames[i] > 0) {
                    const std::int64_t framesFromEnd = framesTotal - framesBefore - frames[count - 1];
                    AudioPacket p;
                    p.samples = reinterpret_cast<const float*>(static_cast<const std::uint8_t*>(d.data) + d.chunk->offset);
                    p.frames = frames[i];
                    p.timestampNs = newestStart - static_cast<std::int64_t>(static_cast<double>(framesFromEnd) * 1e9 / rate);
                    p.arrivalNs = arrival;
                    p.devicePosition = self->position_;
                    self->position_ += static_cast<std::uint64_t>(frames[i]);
                    self->onPacket_(p);
                }
                framesBefore += frames[i];
            }
        }
        for (int i = 0; i < count; ++i) pw_stream_queue_buffer(self->stream_, buffers[i]);
    }

    AudioDeviceInfo device_;
    pw_thread_loop* loop_ = nullptr;
    pw_context* context_ = nullptr;
    pw_core* core_ = nullptr;
    pw_stream* stream_ = nullptr;
    spa_hook hook_{};
    mutable std::mutex mutex_;
    std::condition_variable ready_;
    bool formatReady_ = false;
    std::string error_;
    AudioFormat format_;
    AudioCallback onPacket_;
    std::uint64_t position_ = 0;
};

} // namespace

std::vector<AudioDeviceInfo> listAudioDevices()
{
    return Registry().devices();
}

std::unique_ptr<AudioCapture> createAudioCapture(const std::string& id)
{
    detail::ensurePipeWire();
    const auto devices = listAudioDevices();
    if (id == "default-mic" || id == "default-system") {
        const bool system = id == "default-system";
        AudioDeviceInfo info;
        info.id = id;
        info.system = system;
        info.isDefault = true;
        info.name = system ? "System audio" : "Microphone";
        for (const auto& d : devices) {
            if (d.system == system && d.isDefault) info.name = d.name;
        }
        return std::make_unique<PipeWireAudioCapture>(info, true);
    }
    for (const auto& d : devices) {
        if (d.id == id) return std::make_unique<PipeWireAudioCapture>(d, false);
    }
    for (const auto& d : devices) {
        if (d.name.find(id) != std::string::npos) return std::make_unique<PipeWireAudioCapture>(d, false);
    }
    throw std::runtime_error("no audio device matches '" + id + "' (see capture --list)");
}

} // namespace camawesome::capture
