// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
// Sound playback on the default render device: WASAPI shared mode, event driven, 32-bit float at our own
// rate and channel count (the audio engine converts to the device's).
#include "awesomecam/media/AudioOutput.hpp"

#include <windows.h>
#include <audioclient.h>
#include <avrt.h>
#include <ksmedia.h>
#include <mmdeviceapi.h>
#include <propidl.h>
#include <initguid.h>
#include <propkeydef.h>
#include <functiondiscoverykeys_devpkey.h>

#include <winrt/base.h>

#include <atomic>
#include <stdexcept>
#include <thread>

namespace awesomecam::media {

namespace {

constexpr REFERENCE_TIME kBufferDuration = 400'000; // 40 ms: short enough for the picture, long enough not to starve

std::string narrow(const wchar_t* s)
{
    if (s == nullptr) return {};
    const int n = WideCharToMultiByte(CP_UTF8, 0, s, -1, nullptr, 0, nullptr, nullptr);
    std::string out(static_cast<std::size_t>(std::max(n, 1)) - 1, '\0');
    if (n > 1) WideCharToMultiByte(CP_UTF8, 0, s, -1, out.data(), n, nullptr, nullptr);
    return out;
}

class WasapiOutput final : public AudioOutput {
public:
    WasapiOutput(int sampleRate, int channels, Pull pull) : channels_(channels), pull_(std::move(pull))
    {
        // COM is initialised (or already is) on the calling thread for as long as the client lives there.
        com_ = SUCCEEDED(CoInitializeEx(nullptr, COINIT_MULTITHREADED));
        winrt::com_ptr<IMMDeviceEnumerator> e;
        winrt::check_hresult(CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, IID_PPV_ARGS(e.put())));
        winrt::com_ptr<IMMDevice> device;
        if (FAILED(e->GetDefaultAudioEndpoint(eRender, eConsole, device.put()))) throw std::runtime_error("no sound output device");
        winrt::com_ptr<IPropertyStore> props;
        if (SUCCEEDED(device->OpenPropertyStore(STGM_READ, props.put()))) {
            PROPVARIANT v;
            PropVariantInit(&v);
            if (SUCCEEDED(props->GetValue(PKEY_Device_FriendlyName, &v)) && v.vt == VT_LPWSTR) name_ = narrow(v.pwszVal);
            PropVariantClear(&v);
        }
        winrt::check_hresult(device->Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr, client_.put_void()));

        WAVEFORMATEXTENSIBLE want{};
        want.Format.wFormatTag = WAVE_FORMAT_EXTENSIBLE;
        want.Format.nChannels = static_cast<WORD>(channels);
        want.Format.nSamplesPerSec = static_cast<DWORD>(sampleRate);
        want.Format.wBitsPerSample = 32;
        want.Format.nBlockAlign = static_cast<WORD>(channels * 4);
        want.Format.nAvgBytesPerSec = want.Format.nSamplesPerSec * want.Format.nBlockAlign;
        want.Format.cbSize = sizeof(WAVEFORMATEXTENSIBLE) - sizeof(WAVEFORMATEX);
        want.Samples.wValidBitsPerSample = 32;
        want.dwChannelMask = channels == 1 ? KSAUDIO_SPEAKER_MONO : KSAUDIO_SPEAKER_STEREO;
        want.SubFormat = KSDATAFORMAT_SUBTYPE_IEEE_FLOAT;
        const DWORD flags = AUDCLNT_STREAMFLAGS_EVENTCALLBACK | AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM |
                            AUDCLNT_STREAMFLAGS_SRC_DEFAULT_QUALITY;
        winrt::check_hresult(client_->Initialize(AUDCLNT_SHAREMODE_SHARED, flags, kBufferDuration, 0, &want.Format, nullptr));
        winrt::check_hresult(client_->GetBufferSize(&bufferFrames_));
        REFERENCE_TIME stream = 0;
        client_->GetStreamLatency(&stream);
        latencyNs_ = static_cast<std::int64_t>(bufferFrames_) * 1'000'000'000 / sampleRate + stream * 100;
        event_.attach(CreateEventW(nullptr, FALSE, FALSE, nullptr));
        winrt::check_hresult(client_->SetEventHandle(event_.get()));
        winrt::check_hresult(client_->GetService(IID_PPV_ARGS(render_.put())));
        fill(); // a full buffer before it starts, so the first period does not play silence
        winrt::check_hresult(client_->Start());
        thread_ = std::thread([this] { loop(); });
    }

    ~WasapiOutput() override
    {
        stopping_ = true;
        SetEvent(event_.get());
        if (thread_.joinable()) thread_.join();
        client_->Stop();
        render_ = nullptr;
        client_ = nullptr;
        if (com_) CoUninitialize();
    }

    [[nodiscard]] std::string name() const override { return name_; }
    [[nodiscard]] std::int64_t latencyNs() const override { return latencyNs_; }

private:
    // Tops the device's buffer up. False when the device is gone.
    bool fill()
    {
        UINT32 padding = 0;
        if (FAILED(client_->GetCurrentPadding(&padding))) return false;
        const UINT32 room = bufferFrames_ - padding;
        if (room == 0) return true;
        BYTE* data = nullptr;
        if (FAILED(render_->GetBuffer(room, &data))) return false;
        pull_(reinterpret_cast<float*>(data), static_cast<int>(room));
        render_->ReleaseBuffer(room, 0);
        return true;
    }

    void loop()
    {
        const bool com = SUCCEEDED(CoInitializeEx(nullptr, COINIT_MULTITHREADED));
        DWORD task = 0;
        const HANDLE mmcss = AvSetMmThreadCharacteristicsW(L"Playback", &task);
        while (!stopping_) {
            WaitForSingleObject(event_.get(), 100);
            if (stopping_) break;
            if (!fill()) break; // device unplugged or changed: playback stops here
        }
        if (mmcss) AvRevertMmThreadCharacteristics(mmcss);
        if (com) CoUninitialize();
    }

    int channels_;
    Pull pull_;
    bool com_ = false;
    std::string name_ = "Speakers";
    winrt::com_ptr<IAudioClient> client_;
    winrt::com_ptr<IAudioRenderClient> render_;
    winrt::handle event_;
    UINT32 bufferFrames_ = 0;
    std::int64_t latencyNs_ = 0;
    std::atomic<bool> stopping_{false};
    std::thread thread_;
};

} // namespace

std::unique_ptr<AudioOutput> AudioOutput::open(int sampleRate, int channels, Pull pull)
{
    try {
        return std::make_unique<WasapiOutput>(sampleRate, channels, std::move(pull));
    } catch (const winrt::hresult_error& e) {
        throw std::runtime_error("cannot open the sound output: " + winrt::to_string(e.message()));
    }
}

} // namespace awesomecam::media
