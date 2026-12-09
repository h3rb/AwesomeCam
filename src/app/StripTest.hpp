// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QString>

class QQuickWindow;

namespace canawesome::app {

// Smoke test for the timeline strip (canawesome --strip-test FILE a.mp4 b.mp4): drives it with synthetic
// mouse input the way a person would (select, split, trim, move, a refused move, delete, undo), prints
// the project after each step, saves the window to FILE and exits with 0 when every step did what it
// should.
void startStripTest(QQuickWindow* window, const QString& grabFile);

} // namespace canawesome::app
