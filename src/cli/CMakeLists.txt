# SPDX-FileCopyrightText: 2026 Entergalactic LC
# SPDX-License-Identifier: GPL-3.0-or-later
add_executable(camawesome-cli main.cpp CallCommand.cpp CaptureCommand.cpp McpCommand.cpp RepairCommand.cpp)
target_link_libraries(camawesome-cli PRIVATE CamAwesome::core CamAwesome::capture CamAwesome::media CamAwesome::recorder)
camawesome_set_warnings(camawesome-cli)
if(WIN32)
    target_compile_definitions(camawesome-cli PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)
    target_link_libraries(camawesome-cli PRIVATE d3d11 dxgi dwmapi pdh windowsapp)
endif()
install(TARGETS camawesome-cli RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
camawesome_copy_ffmpeg_dlls(camawesome-cli)

# FFmpeg is linked as shared libraries (LGPL): run and ship its DLLs next to the executable. Only the libraries
# CamAwesome links (the ones THIRD_PARTY_NOTICES.md lists), not avdevice and avfilter.
if(WIN32 AND CAMAWESOME_WITH_FFMPEG AND FFMPEG_ROOT)
    file(GLOB _ffmpeg_dlls "${FFMPEG_ROOT}/bin/avcodec-*.dll" "${FFMPEG_ROOT}/bin/avformat-*.dll" "${FFMPEG_ROOT}/bin/avutil-*.dll"
                           "${FFMPEG_ROOT}/bin/swresample-*.dll" "${FFMPEG_ROOT}/bin/swscale-*.dll")
    install(FILES ${_ffmpeg_dlls} DESTINATION ${CMAKE_INSTALL_BINDIR})
endif()
if(WIN32)
    target_link_libraries(camawesome-cli PRIVATE shell32) # CommandLineToArgvW: UTF-8 arguments
endif()
