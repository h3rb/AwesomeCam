# SPDX-FileCopyrightText: 2026 Entergalactic LC
# SPDX-License-Identifier: GPL-3.0-or-later
# recorder: one recording session (screen, webcam, microphones, system audio) on top of capture and media.
# Used by the app's recorder; the CLI's capture command keeps its own measuring pipeline. Qt-free.
add_library(awesomecam_recorder STATIC src/Session.cpp)
add_library(AwesomeCam::recorder ALIAS awesomecam_recorder)
target_include_directories(awesomecam_recorder PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/include")
target_link_libraries(awesomecam_recorder PUBLIC AwesomeCam::capture AwesomeCam::media)
awesomecam_set_warnings(awesomecam_recorder)
if(WIN32)
    target_compile_definitions(awesomecam_recorder PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)
    target_link_libraries(awesomecam_recorder PRIVATE dwmapi)
endif()
