// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QObject>
#include <QPoint>
#include <QRectF>
#include <QString>
#include <QtQml/qqmlregistration.h>

#include <QWindow>

namespace canawesome::app {

// Helpers for the marks the Record tab draws on the desktop: the dimmer round a chosen region and the outline
// round a chosen window. Capture speaks physical pixels; Qt places windows in logical ones, with each screen's
// origin in physical pixels (Windows) and its size in logical ones.
class ScreenMarks : public QObject {
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON
public:
    using QObject::QObject;

    // The index in Qt.application.screens of the screen holding the physical point (x, y), or -1.
    Q_INVOKABLE int screenAt(int x, int y) const;
    // The mouse pointer in physical virtual-desktop pixels, the space capture and the region picker speak.
    Q_INVOKABLE QPoint cursorPos() const;
    // A physical rectangle in logical pixels, by the screen holding its centre.
    Q_INVOKABLE QRectF toLogical(int x, int y, int width, int height) const;
    // A window's outer edge (without its invisible resize border) in logical pixels; empty when the window is
    // gone, hidden or minimized.
    Q_INVOKABLE QRectF windowBounds(const QString& handle) const;
    // Keeps `mark` out of recordings and screenshots, and puts it just under `owner` so the app's own window is
    // never covered. False when the system cannot keep it out of recordings (Windows before 10 2004).
    Q_INVOKABLE bool place(QWindow* mark, QWindow* owner) const;
};

} // namespace canawesome::app
