// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <string_view>

namespace canawesome::core {

struct BuildInfo {
    std::string_view version;   // SemVer, e.g. "0.1.0" or "0.2.0-beta.1"
    std::string_view channel;   // dev, github, winget, steam, msstore, epic, gog, itch
    std::string_view copyright;
    bool selfUpdate;            // true only where the app may update itself
};

const BuildInfo& buildInfo() noexcept;

} // namespace canawesome::core
