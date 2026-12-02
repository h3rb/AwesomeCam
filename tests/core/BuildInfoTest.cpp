// SPDX-FileCopyrightText: 2026 Entergalactic LC
// SPDX-License-Identifier: GPL-3.0-or-later
#include "camawesome/core/BuildInfo.hpp"

#include <catch2/catch_test_macros.hpp>

using camawesome::core::buildInfo;

TEST_CASE("build info reports a version")
{
    const auto v = buildInfo().version;
    REQUIRE_FALSE(v.empty());
    REQUIRE(v.find('.') != std::string_view::npos);
}

TEST_CASE("store channels never self-update")
{
    const auto& info = buildInfo();
    if (info.channel != "github" && info.channel != "winget") {
        REQUIRE_FALSE(info.selfUpdate);
    }
}
