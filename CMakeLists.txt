# SPDX-FileCopyrightText: 2026 Entergalactic LC
# SPDX-License-Identifier: GPL-3.0-or-later
cmake_minimum_required(VERSION 3.28)

# The version here is the single source of truth. Release tags must match it (vX.Y.Z[-pre]).
project(AwesomeCam
    VERSION 0.0.1
    DESCRIPTION "Screen recorder and linear video editor"
    HOMEPAGE_URL "https://github.com/h3rb/AwesomeCam"
    LANGUAGES CXX)

set(AWESOMECAM_VERSION_SUFFIX "" CACHE STRING "Pre-release suffix, e.g. -beta.1 or -rc.1. Empty for stable.")
set(AWESOMECAM_VERSION_FULL "${PROJECT_VERSION}${AWESOMECAM_VERSION_SUFFIX}")

set(AWESOMECAM_COMPANY   "Entergalactic LC")
set(AWESOMECAM_TEAM      "AwesomeCam Team")
set(AWESOMECAM_COPYRIGHT "Copyright (C) 2026 Entergalactic LC")

# Distribution channel decides whether the in-app updater is compiled in.
# Store channels must not self-update; the store does it. See docs/dev/standards.md.
set(AWESOMECAM_CHANNEL "dev" CACHE STRING "Distribution channel")
set_property(CACHE AWESOMECAM_CHANNEL PROPERTY STRINGS
    dev github winget steam msstore epic gog itch)

if(AWESOMECAM_CHANNEL MATCHES "^(github|winget)$")
    set(AWESOMECAM_SELF_UPDATE ON)
else()
    set(AWESOMECAM_SELF_UPDATE OFF)
endif()

option(AWESOMECAM_BUILD_APP   "Build the Qt Quick application (needs Qt 6)" ON)
option(AWESOMECAM_BUILD_TESTS "Build unit tests" ON)
option(AWESOMECAM_WITH_FFMPEG "Link FFmpeg (LGPL shared build) for hardware encoding" OFF)
option(AWESOMECAM_WITH_WHISPER "Build whisper.cpp (MIT) for on-device speech to text (captions)" OFF)
option(AWESOMECAM_WITH_ONNX "ONNX Runtime (MIT) and the YuNet model (MIT) for finding faces" OFF)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
# No C++20 modules yet. Scanning needs clang-scan-deps, which plain clang installs lack.
set(CMAKE_CXX_SCAN_FOR_MODULES OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

list(APPEND CMAKE_MODULE_PATH "${PROJECT_SOURCE_DIR}/cmake")
include(CompilerWarnings)
include(FFmpegRuntime)
include(OnnxRuntime)
include(GNUInstallDirs)

if(AWESOMECAM_WITH_FFMPEG)
    # Windows default: the LGPL shared build unpacked to third_party/ffmpeg (see docs/dev/building.md).
    if(WIN32 AND NOT FFMPEG_ROOT AND EXISTS "${PROJECT_SOURCE_DIR}/third_party/ffmpeg/include")
        set(FFMPEG_ROOT "${PROJECT_SOURCE_DIR}/third_party/ffmpeg" CACHE PATH "FFmpeg shared build")
    endif()
    find_package(FFmpeg REQUIRED COMPONENTS avcodec avformat avutil swresample swscale)
endif()

add_subdirectory(src/core)
add_subdirectory(src/capture)
add_subdirectory(src/media)
add_subdirectory(src/plugins)
add_subdirectory(src/recorder)
add_subdirectory(src/transcribe)
add_subdirectory(src/vision)
add_subdirectory(src/cli)

if(AWESOMECAM_BUILD_APP)
    # Shader Tools compiles the compositor's shaders. scripts/install-qt.py installs it into the Qt kit
    # (module qtshadertools); a copy in third_party/qt-addons/<version>/<kit> is picked up too.
    if(WIN32)
        file(GLOB _qt_addons "${PROJECT_SOURCE_DIR}/third_party/qt-addons/*/msvc*")
    else()
        file(GLOB _qt_addons "${PROJECT_SOURCE_DIR}/third_party/qt-addons/*/gcc_64")
    endif()
    list(APPEND QT_ADDITIONAL_PACKAGES_PREFIX_PATH ${_qt_addons})
    # QRhi's headers come with GuiPrivate. The app ships with the exact Qt it was built against, which is
    # what that module's warning asks for.
    set(QT_NO_PRIVATE_MODULE_WARNING ON)
    find_package(Qt6 6.8 REQUIRED COMPONENTS Core Gui Network Widgets Qml Quick QuickControls2 ShaderTools ShaderToolsPrivate GuiPrivate CorePrivate)
    qt_standard_project_setup(REQUIRES 6.8)
    add_subdirectory(src/render)
    add_subdirectory(src/app)
    if(WIN32)
        add_subdirectory(src/launcher)
    endif()
endif()

if(AWESOMECAM_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()

include(Packaging)
