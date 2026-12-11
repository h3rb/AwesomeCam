// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
#include "ScreenMarks.hpp"

#include <QCursor>
#include <QGuiApplication>
#include <QScreen>
#include <QWindow>

#include <cstdint>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <dwmapi.h>
#endif

namespace canawesome::app {

namespace {

// A screen's rectangle in physical pixels.
QRectF physical(const QScreen* s)
{
    const QRect g = s->geometry();
#ifdef _WIN32
    // Windows: the origin is already physical, the size logical.
    return {QPointF(g.topLeft()), QSizeF(g.size()) * s->devicePixelRatio()};
#else
    return {QPointF(g.topLeft()) * s->devicePixelRatio(), QSizeF(g.size()) * s->devicePixelRatio()};
#endif
}

} // namespace

int ScreenMarks::screenAt(int x, int y) const
{
    const auto screens = QGuiApplication::screens();
    const QPointF p(x, y);
    for (int i = 0; i < screens.size(); ++i)
        if (physical(screens[i]).contains(p)) return i;
    return -1;
}

QPoint ScreenMarks::cursorPos() const
{
#ifdef _WIN32
    // Qt makes the process per-monitor DPI aware, so this is physical on every display.
    POINT p{};
    if (GetCursorPos(&p)) return {p.x, p.y};
#endif
    const QPoint logical = QCursor::pos();
    for (const QScreen* s : QGuiApplication::screens()) {
        const QRect g = s->geometry();
        if (!g.contains(logical)) continue;
        const QRectF phys = physical(s);
        return (phys.topLeft() + QPointF(logical - g.topLeft()) * s->devicePixelRatio()).toPoint();
    }
    return logical;
}

QRectF ScreenMarks::toLogical(int x, int y, int width, int height) const
{
    const QRectF r(x, y, width, height);
    const auto screens = QGuiApplication::screens();
    const QScreen* on = QGuiApplication::primaryScreen();
    for (const QScreen* s : screens)
        if (physical(s).contains(r.center())) on = s;
    if (on == nullptr) return r;
    const QRectF p = physical(on);
    const qreal dpr = on->devicePixelRatio();
    const QPointF origin = QPointF(on->geometry().topLeft());
    return {origin + (r.topLeft() - p.topLeft()) / dpr, r.size() / dpr};
}

QRectF ScreenMarks::windowBounds(const QString& handle) const
{
#ifdef _WIN32
    bool ok = false;
    const auto value = handle.toULongLong(&ok);
    auto* hwnd = reinterpret_cast<HWND>(static_cast<std::uintptr_t>(value));
    if (!ok || hwnd == nullptr || !IsWindow(hwnd) || !IsWindowVisible(hwnd) || IsIconic(hwnd)) return {};
    RECT r{};
    if (FAILED(DwmGetWindowAttribute(hwnd, DWMWA_EXTENDED_FRAME_BOUNDS, &r, sizeof(r))) && !GetWindowRect(hwnd, &r)) return {};
    if (r.right <= r.left || r.bottom <= r.top) return {};
    return toLogical(r.left, r.top, r.right - r.left, r.bottom - r.top);
#else
    (void)handle;
    return {};
#endif
}

bool ScreenMarks::place(QWindow* mark, QWindow* owner) const
{
    if (mark == nullptr) return false;
#ifdef _WIN32
    auto* hwnd = reinterpret_cast<HWND>(mark->winId());
    const bool kept = SetWindowDisplayAffinity(hwnd, WDA_EXCLUDEFROMCAPTURE) != FALSE;
    if (owner != nullptr && owner->isVisible() && owner->visibility() != QWindow::Minimized)
        SetWindowPos(hwnd, reinterpret_cast<HWND>(owner->winId()), 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_NOOWNERZORDER);
    return kept;
#else
    (void)owner;
    return false;
#endif
}

} // namespace canawesome::app
