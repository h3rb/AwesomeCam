// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
#include "TaskbarProgress.hpp"

#include <QGuiApplication>
#include <QWindow>

#ifdef _WIN32
#include <windows.h>
#include <shobjidl.h>
#endif

namespace camawesome::app::taskbar {

#ifdef _WIN32
namespace {

// The main window: the first visible top-level window that is not a popup or a tool window.
HWND mainWindow()
{
    for (QWindow* w : QGuiApplication::topLevelWindows()) {
        if (!w->isVisible() || w->transientParent() != nullptr) continue;
        const Qt::WindowType type = w->type();
        if (type != Qt::Window && type != Qt::Dialog) continue;
        return reinterpret_cast<HWND>(w->winId());
    }
    return nullptr;
}

// The shell's taskbar, made once on the GUI thread (Qt has COM initialised there).
ITaskbarList3* list()
{
    static ITaskbarList3* taskbar = [] {
        ITaskbarList3* t = nullptr;
        if (FAILED(CoCreateInstance(CLSID_TaskbarList, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&t)))) return static_cast<ITaskbarList3*>(nullptr);
        if (FAILED(t->HrInit())) {
            t->Release();
            return static_cast<ITaskbarList3*>(nullptr);
        }
        return t;
    }();
    return taskbar;
}

} // namespace

void setProgress(double fraction)
{
    ITaskbarList3* t = list();
    const HWND w = mainWindow();
    if (t == nullptr || w == nullptr) return;
    constexpr ULONGLONG kTotal = 1000;
    const double f = fraction < 0 ? 0 : fraction > 1 ? 1 : fraction;
    t->SetProgressState(w, TBPF_NORMAL);
    t->SetProgressValue(w, static_cast<ULONGLONG>(f * kTotal), kTotal);
}

void clear()
{
    ITaskbarList3* t = list();
    const HWND w = mainWindow();
    if (t == nullptr || w == nullptr) return;
    t->SetProgressState(w, TBPF_NOPROGRESS);
}

void flashIfInBack()
{
    const HWND w = mainWindow();
    if (w == nullptr || GetForegroundWindow() == w) return;
    FLASHWINFO f{};
    f.cbSize = sizeof(f);
    f.hwnd = w;
    f.dwFlags = FLASHW_TRAY | FLASHW_TIMERNOFG;
    FlashWindowEx(&f);
}

#else

void setProgress(double) {}
void clear() {}
void flashIfInBack() {}

#endif

} // namespace camawesome::app::taskbar
