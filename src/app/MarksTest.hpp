// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

class QQuickWindow;

namespace awesomecam::app {

// Smoke test for the Record tab's marks (awesomecam --marks-test): for each display, opens the region picker
// and checks it covers that display; picks a region and checks the dimmer covers the same display; then picks
// a window and checks the outline sits round it. Reads window places only (no screen capture). Exits with 0
// when every step did what it should.
void startMarksTest(QQuickWindow* window);

} // namespace awesomecam::app
