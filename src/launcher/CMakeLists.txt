# SPDX-FileCopyrightText: 2026 Entergalactic LC
# SPDX-License-Identifier: GPL-3.0-or-later
# Portable ZIP launcher (Windows). Not installed: cmake/PortableZip.cmake copies it into the ZIP only.
add_executable(awesomecam-launcher WIN32 main.cpp)
configure_file(launcher.rc.in "${CMAKE_CURRENT_BINARY_DIR}/launcher.rc" @ONLY)
target_sources(awesomecam-launcher PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/launcher.rc")
target_compile_definitions(awesomecam-launcher PRIVATE UNICODE _UNICODE)
target_link_libraries(awesomecam-launcher PRIVATE user32)
awesomecam_set_warnings(awesomecam-launcher)
