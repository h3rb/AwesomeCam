# SPDX-FileCopyrightText: 2026 Entergalactic LC
# SPDX-License-Identifier: GPL-3.0-or-later
# core: model, commands, journal. Qt-free so the CLI and tests build without Qt.
configure_file(BuildInfo.h.in "${CMAKE_CURRENT_BINARY_DIR}/generated/camawesome/core/BuildInfo.h" @ONLY)

add_library(camawesome_core STATIC
    src/BuildInfo.cpp)
add_library(CamAwesome::core ALIAS camawesome_core)

target_include_directories(camawesome_core PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/include"
    "${CMAKE_CURRENT_BINARY_DIR}/generated")
target_compile_features(camawesome_core PUBLIC cxx_std_20)
camawesome_set_warnings(camawesome_core)
