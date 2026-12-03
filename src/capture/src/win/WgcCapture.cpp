// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
// Windows.Graphics.Capture backend. Frames stay on the GPU as D3D11 textures on a device we own, so the
// encoder can share that device and never copy pixels to system memory.
//
// Why WGC over DXGI Desktop Duplication: it captures single windows (Duplication only does whole outputs),
// works across adapters on hybrid-GPU laptops, has no per-output session limit, and on Windows 11 24H2+
// (build 26100) MinUpdateInterval lifts the default pacing so high-refresh displays deliver every frame.
#include "camawesome/capture/Capture.hpp"

#include <windows.h>
#include <d3d11_4.h>
#include <dwmapi.h>
#include <dxgi1_2.h>

#include <winrt/base.h>
#include <winrt/Windows.Foundation.h>
#include <winrt/Windows.Graphics.Capture.h>
#include <winrt/Windows.Graphics.DirectX.h>
#include <winrt/Windows.Graphics.DirectX.Direct3D11.h>

#include <windows.graphics.capture.interop.h>
#include <windows.graphics.directx.direct3d11.interop.h>

#include <algorithm>
#include <mutex>
#include <stdexcept>
#include <string>

namespace camawesome::capture {

namespace wgc = winrt::Windows::Graphics::Capture;
namespace wdx = winrt::Windows::Graphics::DirectX;

namespace {

std::string toUtf8(const wchar_t* text)
{
    const int length = WideCharToMultiByte(CP_UTF8, 0, text, -1, nullptr, 0, nullptr, nullptr);
    if (length <= 1) {
        return {};
    }
    std::string out(static_cast<std::size_t>(length - 1), '\0');
    WideCharToMultiByte(CP_UTF8, 0, text, -1, out.data(), length, nullptr, nullptr);
    return out;
}

void ensureApartment()
{
    static std::once_flag once;
    std::call_once(once, [] {
        // The caller may already own an apartment (Qt initialises STA on the GUI thread); that is fine.
        try {
            winrt::init_apartment(winrt::apartment_type::multi_threaded);
        } catch (const winrt::hresult_error&) {
        }
    });
}

winrt::com_ptr<ID3D11Device> createDevice()
{
    const D3D_FEATURE_LEVEL levels[] = {D3D_FEATURE_LEVEL_11_1, D3D_FEATURE_LEVEL_11_0};
    winrt::com_ptr<ID3D11Device> device;
    // VIDEO_SUPPORT: the encoder converts BGRA to NV12 with the D3D11 video processor on this device.
    const UINT flags = D3D11_CREATE_DEVICE_BGRA_SUPPORT | D3D11_CREATE_DEVICE_VIDEO_SUPPORT;
    winrt::check_hresult(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_HARDWARE, nullptr, flags, levels,
                                           ARRAYSIZE(levels), D3D11_SDK_VERSION, device.put(), nullptr,
                                           nullptr));
    // Capture callbacks, the converter and the encoder thread all touch the immediate context.
    if (auto mt = device.try_as<ID3D11Multithread>()) {
        mt->SetMultithreadProtected(TRUE);
    }
    return device;
}

class WgcCapture final : public ScreenCapture {
public:
    WgcCapture()
    {
        ensureApartment();
        d3dDevice_ = createDevice();
        const auto dxgiDevice = d3dDevice_.as<IDXGIDevice>();
        winrt::com_ptr<::IInspectable> inspectable;
        winrt::check_hresult(CreateDirect3D11DeviceFromDXGIDevice(dxgiDevice.get(), inspectable.put()));
        device_ = inspectable.as<wdx::Direct3D11::IDirect3DDevice>();
    }

    ~WgcCapture() override { stop(); }

    [[nodiscard]] void* device() const override { return d3dDevice_.get(); }

    void start(const CaptureOptions& options, FrameCallback onFrame) override
    {
        stop();
        options_ = options;
        onFrame_ = std::move(onFrame);
        item_ = createItem(options);
        size_ = item_.Size();

        pool_ = wgc::Direct3D11CaptureFramePool::CreateFreeThreaded(
            device_, wdx::DirectXPixelFormat::B8G8R8A8UIntNormalized, kBuffers, size_);
        frameArrived_ = pool_.FrameArrived(winrt::auto_revoke, {this, &WgcCapture::onFrameArrived});
        session_ = pool_.CreateCaptureSession(item_);
        session_.IsCursorCaptureEnabled(options.drawCursor);
        try {
            session_.IsBorderRequired(false); // Windows 11; older builds keep the yellow border
        } catch (const winrt::hresult_error&) {
        }
        try {
            // Default pacing holds delivery below high refresh rates. 1 ms lets every vsync through;
            // FrameStats skips anything faster than the requested rate. Needs build 26100.
            session_.MinUpdateInterval(winrt::Windows::Foundation::TimeSpan{std::chrono::milliseconds(1)});
        } catch (const winrt::hresult_error&) {
        }
        session_.StartCapture();
    }

    void stop() override
    {
        frameArrived_.revoke();
        if (session_) {
            session_.Close();
            session_ = nullptr;
        }
        if (pool_) {
            pool_.Close();
            pool_ = nullptr;
        }
        item_ = nullptr;
    }

private:
    static constexpr int kBuffers = 3; // 4 measured no better at 120 Hz

    wgc::GraphicsCaptureItem createItem(const CaptureOptions& options) const
    {
        const auto interop = winrt::get_activation_factory<wgc::GraphicsCaptureItem, IGraphicsCaptureItemInterop>();
        wgc::GraphicsCaptureItem item{nullptr};
        if (options.kind == TargetKind::Window) {
            winrt::check_hresult(interop->CreateForWindow(reinterpret_cast<HWND>(options.window),
                                                          winrt::guid_of<wgc::GraphicsCaptureItem>(),
                                                          winrt::put_abi(item)));
            return item;
        }
        const auto displays = listDisplays();
        const auto it = std::find_if(displays.begin(), displays.end(),
                                     [&](const DisplayInfo& d) { return d.index == options.displayIndex; });
        if (it == displays.end()) {
            throw std::runtime_error("no display with index " + std::to_string(options.displayIndex));
        }
        winrt::check_hresult(interop->CreateForMonitor(reinterpret_cast<HMONITOR>(it->nativeHandle),
                                                       winrt::guid_of<wgc::GraphicsCaptureItem>(),
                                                       winrt::put_abi(item)));
        return item;
    }

    void onFrameArrived(const wgc::Direct3D11CaptureFramePool& pool, const winrt::Windows::Foundation::IInspectable&)
    {
        const auto frame = pool.TryGetNextFrame();
        if (!frame) {
            return;
        }
        const auto contentSize = frame.ContentSize();
        if (contentSize.Width != size_.Width || contentSize.Height != size_.Height) {
            // A captured window was resized. New buffers take effect from the next frame.
            size_ = contentSize;
            pool.Recreate(device_, wdx::DirectXPixelFormat::B8G8R8A8UIntNormalized, kBuffers, size_);
        }

        winrt::com_ptr<ID3D11Texture2D> texture;
        const auto access = frame.Surface().as<::Windows::Graphics::DirectX::Direct3D11::IDirect3DDxgiInterfaceAccess>();
        winrt::check_hresult(access->GetInterface(IID_PPV_ARGS(texture.put())));
        D3D11_TEXTURE2D_DESC desc{};
        texture->GetDesc(&desc);

        VideoFrame out;
        // SystemRelativeTime is QPC expressed in 100 ns ticks: the same clock as monotonicNowNs().
        out.timestampNs = frame.SystemRelativeTime().count() * 100;
        out.index = index_++;
        out.width = std::min(contentSize.Width, static_cast<int>(desc.Width));
        out.height = std::min(contentSize.Height, static_cast<int>(desc.Height));
        out.kind = NativeKind::D3D11Texture;
        out.texture = texture.get();
        out.crop = Rect{0, 0, out.width, out.height};
        if (!options_.region.empty()) {
            const int x0 = std::clamp(options_.region.x, 0, out.width);
            const int y0 = std::clamp(options_.region.y, 0, out.height);
            const int x1 = std::clamp(options_.region.x + options_.region.width, x0, out.width);
            const int y1 = std::clamp(options_.region.y + options_.region.height, y0, out.height);
            out.crop = Rect{x0, y0, x1 - x0, y1 - y0};
        }
        onFrame_(out);
    }

    winrt::com_ptr<ID3D11Device> d3dDevice_;
    wdx::Direct3D11::IDirect3DDevice device_{nullptr};
    wgc::GraphicsCaptureItem item_{nullptr};
    wgc::Direct3D11CaptureFramePool pool_{nullptr};
    wgc::GraphicsCaptureSession session_{nullptr};
    wgc::Direct3D11CaptureFramePool::FrameArrived_revoker frameArrived_;
    winrt::Windows::Graphics::SizeInt32 size_{};
    CaptureOptions options_;
    FrameCallback onFrame_;
    std::uint64_t index_ = 0;
};

BOOL CALLBACK collectMonitor(HMONITOR monitor, HDC, LPRECT, LPARAM user)
{
    auto& out = *reinterpret_cast<std::vector<DisplayInfo>*>(user);
    MONITORINFOEXW info{};
    info.cbSize = sizeof(info);
    if (!GetMonitorInfoW(monitor, &info)) {
        return TRUE;
    }
    DEVMODEW mode{};
    mode.dmSize = sizeof(mode);
    EnumDisplaySettingsW(info.szDevice, ENUM_CURRENT_SETTINGS, &mode);

    DisplayInfo d;
    d.index = static_cast<int>(out.size());
    d.name = toUtf8(info.szDevice);
    d.bounds = Rect{info.rcMonitor.left, info.rcMonitor.top, info.rcMonitor.right - info.rcMonitor.left,
                    info.rcMonitor.bottom - info.rcMonitor.top};
    d.refreshHz = static_cast<double>(mode.dmDisplayFrequency);
    d.primary = (info.dwFlags & MONITORINFOF_PRIMARY) != 0;
    d.nativeHandle = reinterpret_cast<std::uintptr_t>(monitor);
    out.push_back(std::move(d));
    return TRUE;
}

BOOL CALLBACK collectWindow(HWND hwnd, LPARAM user)
{
    auto& out = *reinterpret_cast<std::vector<WindowInfo>*>(user);
    if (!IsWindowVisible(hwnd) || GetWindow(hwnd, GW_OWNER) != nullptr ||
        (GetWindowLongW(hwnd, GWL_EXSTYLE) & WS_EX_TOOLWINDOW) != 0) {
        return TRUE;
    }
    DWORD cloaked = 0;
    DwmGetWindowAttribute(hwnd, DWMWA_CLOAKED, &cloaked, sizeof(cloaked));
    wchar_t title[512]{};
    if (cloaked != 0 || GetWindowTextW(hwnd, title, ARRAYSIZE(title)) == 0) {
        return TRUE;
    }
    out.push_back(WindowInfo{reinterpret_cast<std::uintptr_t>(hwnd), toUtf8(title)});
    return TRUE;
}

} // namespace

std::vector<DisplayInfo> listDisplays()
{
    std::vector<DisplayInfo> out;
    EnumDisplayMonitors(nullptr, nullptr, collectMonitor, reinterpret_cast<LPARAM>(&out));
    return out;
}

std::vector<WindowInfo> listWindows()
{
    std::vector<WindowInfo> out;
    EnumWindows(collectWindow, reinterpret_cast<LPARAM>(&out));
    return out;
}

bool captureSupported()
{
    ensureApartment();
    try {
        return wgc::GraphicsCaptureSession::IsSupported();
    } catch (const winrt::hresult_error&) {
        return false;
    }
}

std::unique_ptr<ScreenCapture> createScreenCapture()
{
    if (!captureSupported()) {
        return nullptr;
    }
    return std::make_unique<WgcCapture>();
}

std::int64_t monotonicNowNs()
{
    static const std::int64_t frequency = [] {
        LARGE_INTEGER f;
        QueryPerformanceFrequency(&f);
        return f.QuadPart;
    }();
    LARGE_INTEGER counter;
    QueryPerformanceCounter(&counter);
    const std::int64_t c = counter.QuadPart;
    return (c / frequency) * 1'000'000'000 + (c % frequency) * 1'000'000'000 / frequency;
}

} // namespace camawesome::capture
