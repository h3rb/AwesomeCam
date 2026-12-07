// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <string_view>

namespace awesomecam::core {

// The app was called CamAwesome before; files written then carry that name in their format and still open.
inline bool isProjectFormat(std::string_view f) { return f == "awesomecam-project/0" || f == "camawesome-project/0"; }
inline bool isJournalFormat(std::string_view f) { return f == "awesomecam-journal/0" || f == "camawesome-journal/0"; }
inline bool isInputLogFormat(std::string_view f) { return f == "awesomecam-input/0" || f == "camawesome-input/0"; }

} // namespace awesomecam::core
