# SPDX-FileCopyrightText: 2026 Entergalactic LC
# SPDX-License-Identifier: GPL-3.0-or-later
# Finds FFmpeg shared libraries. LGPL build by default; a GPL build needs a decision note. Never --enable-nonfree.
#
# Linux: pkg-config (libavcodec-dev etc., or a custom build on PKG_CONFIG_PATH).
# Windows: set FFMPEG_ROOT to an LGPL *shared* build with include/, lib/ and bin/.
#
# Creates FFmpeg::<component> imported targets.

set(_ffmpeg_components ${FFmpeg_FIND_COMPONENTS})
if(NOT _ffmpeg_components)
    set(_ffmpeg_components avcodec avformat avutil)
endif()

find_package(PkgConfig QUIET)

foreach(_c IN LISTS _ffmpeg_components)
    if(TARGET FFmpeg::${_c})
        continue()
    endif()
    if(PKG_CONFIG_FOUND AND NOT FFMPEG_ROOT)
        pkg_check_modules(PC_${_c} QUIET IMPORTED_TARGET lib${_c})
        if(PC_${_c}_FOUND)
            add_library(FFmpeg::${_c} ALIAS PkgConfig::PC_${_c})
            set(FFmpeg_${_c}_FOUND TRUE)
            continue()
        endif()
    endif()
    find_path(FFmpeg_${_c}_INCLUDE_DIR lib${_c}/${_c}.h HINTS "${FFMPEG_ROOT}" PATH_SUFFIXES include)
    find_library(FFmpeg_${_c}_LIBRARY ${_c} HINTS "${FFMPEG_ROOT}" PATH_SUFFIXES lib)
    if(FFmpeg_${_c}_INCLUDE_DIR AND FFmpeg_${_c}_LIBRARY)
        add_library(FFmpeg::${_c} UNKNOWN IMPORTED)
        set_target_properties(FFmpeg::${_c} PROPERTIES
            IMPORTED_LOCATION "${FFmpeg_${_c}_LIBRARY}"
            INTERFACE_INCLUDE_DIRECTORIES "${FFmpeg_${_c}_INCLUDE_DIR}")
        set(FFmpeg_${_c}_FOUND TRUE)
    endif()
endforeach()

include(FindPackageHandleStandardArgs)
find_package_handle_standard_args(FFmpeg HANDLE_COMPONENTS REQUIRED_VARS _ffmpeg_components)
