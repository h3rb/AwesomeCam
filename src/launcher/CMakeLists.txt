# SPDX-FileCopyrightText: 2026 Entergalactic LC
# SPDX-License-Identifier: GPL-3.0-or-later
# Portable ZIP launcher (Windows). Not installed: cmake/PortableZip.cmake copies it into the ZIP only.
add_executable(camawesome-launcher WIN32 main.cpp)
configure_file(launcher.rc.in "${CMAKE_CURRENT_BINARY_DIR}/launcher.rc" @ONLY)
target_sources(camawesome-launcher PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/launcher.rc")
target_compile_definitions(camawesome-launcher PRIVATE UNICODE _UNICODE)
target_link_libraries(camawesome-launcher PRIVATE user32)
camawesome_set_warnings(camawesome-launcher)
