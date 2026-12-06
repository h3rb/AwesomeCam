// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

namespace camawesome::app {

// The app's taskbar button as a progress bar (Windows; nothing elsewhere): an export fills it, so it can be
// followed from another app, and the button flashes when a long export ends while the app is in the back.
namespace taskbar {

// Shows `fraction` (0 to 1) of the bar on the main window's button.
void setProgress(double fraction);
// Takes the bar away.
void clear();
// Flashes the button until the app is brought forward, unless it already is.
void flashIfInBack();

} // namespace taskbar
} // namespace camawesome::app
