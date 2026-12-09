// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <QString>

class QQuickWindow;

namespace canawesome::app {

// Smoke test for the sidebar (canawesome --sidebar-test FOLDER a.mp4 b.mp4 model.obj): drags media and
// modifiers to the timeline and the picture with synthetic mouse input (a new track between two, a "no"
// drop back on the sidebar, a transition, the composite divider and a fade under it, a template and its
// shared edge, a 3D model), collapses the sidebar, prints each step, saves pictures of the window in
// FOLDER and exits with 0 when every step did what it should.
void startSidebarTest(QQuickWindow* window, const QString& grabFolder);

} // namespace canawesome::app
