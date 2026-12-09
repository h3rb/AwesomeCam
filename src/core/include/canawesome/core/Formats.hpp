// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
#pragma once

#include <string_view>

namespace canawesome::core {

// The app was called AwesomeCam, and CamAwesome before that; files written then carry that name in their
// format and still open.
inline bool isProjectFormat(std::string_view f)
{
    return f == "canawesome-project/0" || f == "awesomecam-project/0" || f == "camawesome-project/0";
}
inline bool isJournalFormat(std::string_view f)
{
    return f == "canawesome-journal/0" || f == "awesomecam-journal/0" || f == "camawesome-journal/0";
}
inline bool isInputLogFormat(std::string_view f)
{
    return f == "canawesome-input/0" || f == "awesomecam-input/0" || f == "camawesome-input/0";
}

} // namespace canawesome::core
