// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QRectF>
#include <QSizeF>

#include <algorithm>
#include <cmath>

namespace camawesome::render {

// How the 16:9 canvas goes into an export of another shape (9:16 for phones, 1:1 for feeds).
enum class Framing {
    Fit,  // the whole canvas, as large as fits, centred, with bars on the sides that are left over
    Fill, // the canvas covers the frame; the part that does not fit is cut off, centred on `focus`
};

// Where the 1920 x 1080 canvas lands in an `output` frame, in output pixels. `focus` (0 left to 1 right,
// 0 top to 1 bottom) is the point of the canvas that stays in view when Fill cuts some of it off.
inline QRectF stageRect(QSizeF output, Framing framing, double focusX = 0.5, double focusY = 0.5)
{
    constexpr double kAspect = 16.0 / 9.0;
    const double byWidth = output.width() / kAspect; // canvas height if it took the whole width
    const bool widthLimits = byWidth <= output.height();
    QSizeF size = (framing == Framing::Fit) == widthLimits ? QSizeF(output.width(), byWidth)
                                                            : QSizeF(output.height() * kAspect, output.height());
    // Within a pixel of the frame's own shape: the frame, so a 16:9 export is exactly as it was.
    if (std::abs(size.width() - output.width()) < 1 && std::abs(size.height() - output.height()) < 1) return QRectF(QPointF(0, 0), output);
    const auto place = [](double room, double length, double focus) {
        if (length <= room) return (room - length) / 2;                        // Fit: centred
        return std::clamp(room / 2 - focus * length, room - length, 0.0);      // Fill: focus in the middle, edges kept
    };
    return QRectF(place(output.width(), size.width(), focusX), place(output.height(), size.height(), focusY), size.width(), size.height());
}

// Where caption text goes (its shapes are laid out for a 1920 x 1080 canvas, centred near the bottom). In
// a frame taller than 16:9 the canvas is half as wide again as the frame, so captions read at phone size
// (a full caption line still fits), and its bottom edge sits a little above the frame's, clear of a phone
// app's own buttons.
inline QRectF captionRect(QSizeF output)
{
    if (output.width() * 9.0 / 16.0 >= output.height() - 1) return QRectF(QPointF(0, 0), output);
    const double w = output.width() * 1.5;
    const double h = w * 9.0 / 16.0;
    const double bottom = output.height() - output.height() * 0.12;
    return QRectF((output.width() - w) / 2, std::min(bottom - h, output.height() - h), w, h);
}

} // namespace camawesome::render
