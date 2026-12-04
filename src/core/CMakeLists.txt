# SPDX-FileCopyrightText: 2026 Entergalactic LC
# SPDX-License-Identifier: GPL-3.0-or-later
# core: model, commands, journal. Qt-free so the CLI and tests build without Qt.
configure_file(BuildInfo.h.in "${CMAKE_CURRENT_BINARY_DIR}/generated/camawesome/core/BuildInfo.h" @ONLY)

# JSON for command params and results (MIT, header-only). A system package is used when present.
include(FetchContent)
FetchContent_Declare(nlohmann_json
    GIT_REPOSITORY https://github.com/nlohmann/json.git
    GIT_TAG        v3.12.0
    GIT_SHALLOW    TRUE
    SYSTEM
    FIND_PACKAGE_ARGS 3.11)
FetchContent_MakeAvailable(nlohmann_json)

add_library(camawesome_core STATIC
    src/BuildInfo.cpp
    src/CommandBus.cpp
    src/Journal.cpp
    src/Rpc.cpp
    src/Timeline.cpp)
add_library(CamAwesome::core ALIAS camawesome_core)

target_include_directories(camawesome_core PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/include"
    "${CMAKE_CURRENT_BINARY_DIR}/generated")
target_link_libraries(camawesome_core PUBLIC nlohmann_json::nlohmann_json)
target_compile_features(camawesome_core PUBLIC cxx_std_20)
camawesome_set_warnings(camawesome_core)
