// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
#include "awesomecam/core/BuildInfo.hpp"

#include "awesomecam/core/BuildInfo.h"

namespace awesomecam::core {

const BuildInfo& buildInfo() noexcept
{
    static constexpr BuildInfo info{
        AWESOMECAM_VERSION,
        AWESOMECAM_CHANNEL,
        AWESOMECAM_COPYRIGHT,
        AWESOMECAM_SELF_UPDATE != 0,
    };
    return info;
}

} // namespace awesomecam::core
