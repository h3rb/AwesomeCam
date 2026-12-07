# SPDX-FileCopyrightText: 2026 Entergalactic LC
# SPDX-License-Identifier: GPL-3.0-or-later
add_executable(awesomecam-cli main.cpp CallCommand.cpp CaptureCommand.cpp McpCommand.cpp RepairCommand.cpp)
target_link_libraries(awesomecam-cli PRIVATE AwesomeCam::core AwesomeCam::capture AwesomeCam::media AwesomeCam::recorder)
awesomecam_set_warnings(awesomecam-cli)
if(WIN32)
    target_compile_definitions(awesomecam-cli PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)
    target_link_libraries(awesomecam-cli PRIVATE d3d11 dxgi dwmapi pdh windowsapp)
endif()
install(TARGETS awesomecam-cli RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
awesomecam_copy_ffmpeg_dlls(awesomecam-cli)

# FFmpeg is linked as shared libraries (LGPL): run and ship its DLLs next to the executable. Only the libraries
# AwesomeCam links (the ones THIRD_PARTY_NOTICES.md lists), not avdevice and avfilter.
if(WIN32 AND AWESOMECAM_WITH_FFMPEG AND FFMPEG_ROOT)
    file(GLOB _ffmpeg_dlls "${FFMPEG_ROOT}/bin/avcodec-*.dll" "${FFMPEG_ROOT}/bin/avformat-*.dll" "${FFMPEG_ROOT}/bin/avutil-*.dll"
                           "${FFMPEG_ROOT}/bin/swresample-*.dll" "${FFMPEG_ROOT}/bin/swscale-*.dll")
    install(FILES ${_ffmpeg_dlls} DESTINATION ${CMAKE_INSTALL_BINDIR})
endif()
if(WIN32)
    target_link_libraries(awesomecam-cli PRIVATE shell32) # CommandLineToArgvW: UTF-8 arguments
endif()
