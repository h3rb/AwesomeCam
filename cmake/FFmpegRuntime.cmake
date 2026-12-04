# SPDX-FileCopyrightText: 2026 Entergalactic LC
# SPDX-License-Identifier: GPL-3.0-or-later

# FFmpeg is linked as shared libraries (LGPL). On Windows an executable only finds the DLLs next to it,
# so every target that links FFmpeg copies them beside itself after each build. Call this before
# anything else that adds a POST_BUILD step running the executable (catch_discover_tests does).
function(camawesome_copy_ffmpeg_dlls target)
    if(NOT (WIN32 AND CAMAWESOME_WITH_FFMPEG AND FFMPEG_ROOT))
        return()
    endif()
    file(GLOB _dlls "${FFMPEG_ROOT}/bin/*.dll")
    if(_dlls)
        add_custom_command(TARGET ${target} POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E copy_if_different ${_dlls} "$<TARGET_FILE_DIR:${target}>")
    endif()
endfunction()
