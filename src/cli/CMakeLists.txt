# SPDX-FileCopyrightText: 2026 Entergalactic LC
# SPDX-License-Identifier: GPL-3.0-or-later
add_executable(camawesome-cli main.cpp CallCommand.cpp CaptureCommand.cpp McpCommand.cpp RepairCommand.cpp)
target_link_libraries(camawesome-cli PRIVATE CamAwesome::core CamAwesome::capture CamAwesome::media)
camawesome_set_warnings(camawesome-cli)
if(WIN32)
    target_compile_definitions(camawesome-cli PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)
    target_link_libraries(camawesome-cli PRIVATE d3d11 dxgi dwmapi pdh windowsapp)
endif()
install(TARGETS camawesome-cli RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})

# FFmpeg is linked as shared libraries (LGPL): run and ship its DLLs next to the executable.
if(WIN32 AND CAMAWESOME_WITH_FFMPEG AND FFMPEG_ROOT)
    file(GLOB _ffmpeg_dlls "${FFMPEG_ROOT}/bin/*.dll")
    add_custom_command(TARGET camawesome-cli POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different ${_ffmpeg_dlls} "$<TARGET_FILE_DIR:camawesome-cli>")
    install(FILES ${_ffmpeg_dlls} DESTINATION ${CMAKE_INSTALL_BINDIR})
endif()
if(WIN32)
    target_link_libraries(camawesome-cli PRIVATE shell32) # CommandLineToArgvW: UTF-8 arguments
endif()
