// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
// Portable mode: a portable.txt beside the executable, or one folder up (the portable ZIP's top folder),
// keeps settings and caches in a data folder next to it instead of the registry and the user profile.
#pragma once

#include <QString>

namespace canawesome::app {

// Folder that holds portable.txt, or empty for an installed copy.
QString portableRoot();

// Points QSettings and the QML disk cache at <root>/data. Call after the application object exists and
// before anything creates a QSettings or a QML engine. Returns the data folder, or empty when the app
// runs installed (no marker, or the folder cannot be written, e.g. read-only media).
QString enablePortableMode();

// Where older versions kept their settings and data folder, newest first. The app was called AwesomeCam:
// %APPDATA%\AwesomeCam (settings HKCU\Software\AwesomeCam\AwesomeCam). Before that it was CamAwesome:
// %APPDATA%\CamAwesome (settings HKCU\Software\CamAwesome\CamAwesome), and before 0.0.2 under the company's
// name, %APPDATA%\Entergalactic LC\CamAwesome (HKCU\Software\Entergalactic LC\CamAwesome).
struct OldPlace {
    const char* organization; // settings: organization and application
    const char* application;
    const char* folder; // data: relative to the folder that holds this version's data folder
};
inline constexpr OldPlace kOldPlaces[] = {
    {"AwesomeCam", "AwesomeCam", "AwesomeCam"},
    {"CamAwesome", "CamAwesome", "CamAwesome"},
    {"Entergalactic LC", "CamAwesome", "Entergalactic LC/CamAwesome"},
};

// Moves what an older version kept (kOldPlaces) to where this one looks: the data folder (autosaves, speech
// models, plugins, crash reports) and the settings, unless the new place already has them; the newest older
// place wins. Call after enablePortableMode() and before anything reads either. Returns what it moved, for
// the log.
QString moveOldAppData();

} // namespace canawesome::app
