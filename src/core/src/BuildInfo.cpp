// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
#include "canawesome/core/BuildInfo.hpp"

#include "canawesome/core/BuildInfo.h"

namespace canawesome::core {

const BuildInfo& buildInfo() noexcept
{
    static constexpr BuildInfo info{
        CANAWESOME_VERSION,
        CANAWESOME_CHANNEL,
        CANAWESOME_COPYRIGHT,
        CANAWESOME_SELF_UPDATE != 0,
    };
    return info;
}

} // namespace canawesome::core
