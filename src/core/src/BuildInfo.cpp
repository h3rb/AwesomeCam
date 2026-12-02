// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
#include "camawesome/core/BuildInfo.hpp"

#include "camawesome/core/BuildInfo.h"

namespace camawesome::core {

const BuildInfo& buildInfo() noexcept
{
    static constexpr BuildInfo info{
        CAMAWESOME_VERSION,
        CAMAWESOME_CHANNEL,
        CAMAWESOME_COPYRIGHT,
        CAMAWESOME_SELF_UPDATE != 0,
    };
    return info;
}

} // namespace camawesome::core
