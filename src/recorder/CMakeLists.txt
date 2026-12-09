# SPDX-FileCopyrightText: 2026 Entergalactic LC
# SPDX-License-Identifier: GPL-3.0-or-later
# recorder: one recording session (screen, webcam, microphones, system audio) on top of capture and media.
# Used by the app's recorder; the CLI's capture command keeps its own measuring pipeline. Qt-free.
add_library(canawesome_recorder STATIC src/Session.cpp)
add_library(CanAwesome::recorder ALIAS canawesome_recorder)
target_include_directories(canawesome_recorder PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/include")
target_link_libraries(canawesome_recorder PUBLIC CanAwesome::capture CanAwesome::media)
canawesome_set_warnings(canawesome_recorder)
if(WIN32)
    target_compile_definitions(canawesome_recorder PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)
    target_link_libraries(canawesome_recorder PRIVATE dwmapi)
endif()
