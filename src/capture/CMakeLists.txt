# SPDX-FileCopyrightText: 2026 Entergalactic LC
# SPDX-License-Identifier: GPL-3.0-or-later
# capture: screen, window and input capture behind a platform-neutral interface. Qt-free.
add_library(camawesome_capture STATIC src/FrameStats.cpp)
add_library(CamAwesome::capture ALIAS camawesome_capture)

target_include_directories(camawesome_capture PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/include")
target_compile_features(camawesome_capture PUBLIC cxx_std_20)
camawesome_set_warnings(camawesome_capture)

if(WIN32)
    target_sources(camawesome_capture PRIVATE src/win/WgcCapture.cpp src/win/RawInputRecorder.cpp src/win/WasapiCapture.cpp)
    # C++/WinRT ships with the Windows SDK (10.0.26100+ for MinUpdateInterval).
    target_compile_definitions(camawesome_capture PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)
    target_link_libraries(camawesome_capture PRIVATE d3d11 dxgi dwmapi windowsapp ole32 avrt)
else()
    target_sources(camawesome_capture PRIVATE src/Unsupported.cpp)
endif()
