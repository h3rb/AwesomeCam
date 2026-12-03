// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
// Cursor and click recorder on Raw Input. No global hooks: low-level hooks slow every input event on the
// system and are what anti-cheat software flags. Raw Input with RIDEV_INPUTSINK is read-only and per-process.
#include "camawesome/capture/Capture.hpp"

#include <windows.h>

#include <climits>
#include <condition_variable>
#include <mutex>
#include <thread>

namespace camawesome::capture {

namespace {

class RawInputRecorder final : public InputRecorder {
public:
    ~RawInputRecorder() override { stop(); }

    void start() override
    {
        if (thread_.joinable()) {
            return;
        }
        std::mutex readyMutex;
        std::condition_variable ready;
        bool started = false;
        thread_ = std::thread([&] {
            run([&] {
                std::lock_guard lock(readyMutex);
                started = true;
                ready.notify_one();
            });
        });
        std::unique_lock lock(readyMutex);
        ready.wait(lock, [&] { return started; });
    }

    void stop() override
    {
        if (!thread_.joinable()) {
            return;
        }
        PostThreadMessageW(threadId_, WM_QUIT, 0, 0);
        thread_.join();
    }

    std::vector<InputEvent> drain() override
    {
        std::lock_guard lock(mutex_);
        std::vector<InputEvent> out;
        out.swap(events_);
        return out;
    }

private:
    template <typename Ready>
    void run(Ready&& signalReady)
    {
        threadId_ = GetCurrentThreadId();
        const HINSTANCE instance = GetModuleHandleW(nullptr);
        WNDCLASSW wc{};
        wc.lpfnWndProc = &RawInputRecorder::windowProc;
        wc.hInstance = instance;
        wc.lpszClassName = L"CamAwesomeRawInput";
        RegisterClassW(&wc);
        const HWND hwnd = CreateWindowExW(0, wc.lpszClassName, L"", 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr,
                                          instance, nullptr);
        SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(this));

        RAWINPUTDEVICE mouse{};
        mouse.usUsagePage = 0x01; // generic desktop
        mouse.usUsage = 0x02;     // mouse
        mouse.dwFlags = RIDEV_INPUTSINK; // receive input while another app has focus
        mouse.hwndTarget = hwnd;
        RegisterRawInputDevices(&mouse, 1, sizeof(mouse));

        MSG msg;
        PeekMessageW(&msg, nullptr, 0, 0, PM_NOREMOVE); // create the queue before signalling
        signalReady();
        while (GetMessageW(&msg, nullptr, 0, 0) > 0) {
            DispatchMessageW(&msg);
        }
        mouse.dwFlags = RIDEV_REMOVE;
        mouse.hwndTarget = nullptr;
        RegisterRawInputDevices(&mouse, 1, sizeof(mouse));
        DestroyWindow(hwnd);
    }

    static LRESULT CALLBACK windowProc(HWND hwnd, UINT message, WPARAM wParam, LPARAM lParam)
    {
        if (message == WM_INPUT) {
            auto* self = reinterpret_cast<RawInputRecorder*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
            if (self != nullptr) {
                self->onInput(reinterpret_cast<HRAWINPUT>(lParam));
            }
        }
        return DefWindowProcW(hwnd, message, wParam, lParam);
    }

    void onInput(HRAWINPUT handle)
    {
        RAWINPUT input{};
        UINT size = sizeof(input);
        if (GetRawInputData(handle, RID_INPUT, &input, &size, sizeof(RAWINPUTHEADER)) == static_cast<UINT>(-1) ||
            input.header.dwType != RIM_TYPEMOUSE) {
            return;
        }
        const auto now = monotonicNowNs();
        // Raw Input reports device deltas; the cursor position after ballistics is what the video shows.
        POINT pos{};
        GetCursorPos(&pos);
        const auto& m = input.data.mouse;

        std::lock_guard lock(mutex_);
        if (pos.x != lastPos_.x || pos.y != lastPos_.y) {
            events_.push_back({InputEvent::Type::Move, now, pos.x, pos.y, 0, 0});
            lastPos_ = pos;
        }
        const USHORT flags = m.usButtonFlags;
        static constexpr struct { USHORT down, up; int button; } kButtons[] = {
            {RI_MOUSE_LEFT_BUTTON_DOWN, RI_MOUSE_LEFT_BUTTON_UP, 1},
            {RI_MOUSE_RIGHT_BUTTON_DOWN, RI_MOUSE_RIGHT_BUTTON_UP, 2},
            {RI_MOUSE_MIDDLE_BUTTON_DOWN, RI_MOUSE_MIDDLE_BUTTON_UP, 3},
            {RI_MOUSE_BUTTON_4_DOWN, RI_MOUSE_BUTTON_4_UP, 4},
            {RI_MOUSE_BUTTON_5_DOWN, RI_MOUSE_BUTTON_5_UP, 5},
        };
        for (const auto& b : kButtons) {
            if (flags & b.down) {
                events_.push_back({InputEvent::Type::ButtonDown, now, pos.x, pos.y, b.button, 0});
            }
            if (flags & b.up) {
                events_.push_back({InputEvent::Type::ButtonUp, now, pos.x, pos.y, b.button, 0});
            }
        }
        if (flags & RI_MOUSE_WHEEL) {
            events_.push_back({InputEvent::Type::Wheel, now, pos.x, pos.y, 0,
                               static_cast<int>(static_cast<SHORT>(m.usButtonData))});
        }
    }

    std::thread thread_;
    DWORD threadId_ = 0;
    std::mutex mutex_;
    std::vector<InputEvent> events_;
    POINT lastPos_{LONG_MIN, LONG_MIN};
};

} // namespace

std::unique_ptr<InputRecorder> createInputRecorder()
{
    return std::make_unique<RawInputRecorder>();
}

} // namespace camawesome::capture
