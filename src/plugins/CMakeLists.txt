# SPDX-FileCopyrightText: 2026 Entergalactic LC
# SPDX-License-Identifier: GPL-3.0-or-later
# plugins: the JavaScript plugin host (QuickJS-ng) and the first-party plugins in builtin/. Qt-free.
include(FetchContent)
set(QJS_ENABLE_INSTALL OFF CACHE BOOL "" FORCE)
set(QJS_BUILD_LIBC OFF CACHE BOOL "" FORCE) # std and os modules give file access; plugins must not have them
set(QJS_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
FetchContent_Declare(quickjs
    GIT_REPOSITORY https://github.com/quickjs-ng/quickjs.git
    GIT_TAG        v0.18.0
    GIT_SHALLOW    TRUE
    SYSTEM
    EXCLUDE_FROM_ALL)
FetchContent_MakeAvailable(quickjs)

add_library(camawesome_plugins STATIC src/Plugin.cpp)
add_library(CamAwesome::plugins ALIAS camawesome_plugins)
target_include_directories(camawesome_plugins PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/include")
target_link_libraries(camawesome_plugins PRIVATE qjs)
camawesome_set_warnings(camawesome_plugins)

# First-party plugins ship next to the executables in plugins/<name>/.
set(CAMAWESOME_BUILTIN_PLUGINS "${CMAKE_CURRENT_SOURCE_DIR}/builtin" CACHE INTERNAL "")
install(DIRECTORY builtin/ DESTINATION ${CMAKE_INSTALL_BINDIR}/plugins)
