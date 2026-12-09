# SPDX-FileCopyrightText: 2026 Entergalactic LC
# SPDX-License-Identifier: GPL-3.0-or-later
# Portable ZIP launcher (Windows). Not installed: cmake/PortableZip.cmake copies it into the ZIP only.
add_executable(canawesome-launcher WIN32 main.cpp)
configure_file(launcher.rc.in "${CMAKE_CURRENT_BINARY_DIR}/launcher.rc" @ONLY)
target_sources(canawesome-launcher PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/launcher.rc")
target_compile_definitions(canawesome-launcher PRIVATE UNICODE _UNICODE)
target_link_libraries(canawesome-launcher PRIVATE user32)
canawesome_set_warnings(canawesome-launcher)
