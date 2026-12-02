# SPDX-FileCopyrightText: 2026 Entergalactic LC
# SPDX-License-Identifier: GPL-3.0-or-later
qt_add_executable(camawesome WIN32 MACOSX_BUNDLE main.cpp)

if(WIN32)
    configure_file(camawesome.rc.in "${CMAKE_CURRENT_BINARY_DIR}/camawesome.rc" @ONLY)
    target_sources(camawesome PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/camawesome.rc")
endif()

qt_add_qml_module(camawesome
    URI CamAwesome
    VERSION 1.0
    QML_FILES qml/Main.qml)

target_link_libraries(camawesome PRIVATE CamAwesome::core Qt6::Core Qt6::Gui Qt6::Qml Qt6::Quick)
camawesome_set_warnings(camawesome)

install(TARGETS camawesome
    BUNDLE  DESTINATION .
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})

# Deploys Qt shared libraries and QML imports next to the app (windeployqt on Windows).
# Dynamic linking is an LGPLv3 requirement: never switch Qt to static.
qt_generate_deploy_qml_app_script(
    TARGET camawesome
    OUTPUT_SCRIPT deploy_script
    NO_UNSUPPORTED_PLATFORM_ERROR)
install(SCRIPT ${deploy_script})
