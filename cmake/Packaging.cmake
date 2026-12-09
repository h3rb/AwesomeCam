# SPDX-FileCopyrightText: 2026 Entergalactic LC
# SPDX-License-Identifier: GPL-3.0-or-later
# CPack: NSIS installer and portable ZIP on Windows, TGZ and .deb on Linux.
# The ZIP runs in portable mode: see cmake/PortableZip.cmake and src/app/PortableMode.hpp.
# Per-generator file names are set in cmake/CPackProjectConfig.cmake.in.

install(FILES
    "${PROJECT_SOURCE_DIR}/LICENSE"
    "${PROJECT_SOURCE_DIR}/README.md"
    "${PROJECT_SOURCE_DIR}/NOTICE.md"
    "${PROJECT_SOURCE_DIR}/THIRD_PARTY_NOTICES.md"
    DESTINATION "${CMAKE_INSTALL_DOCDIR}")
install(DIRECTORY "${PROJECT_SOURCE_DIR}/licenses" DESTINATION "${CMAKE_INSTALL_DOCDIR}")

set(CPACK_PACKAGE_NAME "CanAwesome")
set(CPACK_PACKAGE_VENDOR "${CANAWESOME_COMPANY}")
set(CPACK_PACKAGE_VERSION "${CANAWESOME_VERSION_FULL}")
set(CPACK_PACKAGE_DESCRIPTION_SUMMARY "${PROJECT_DESCRIPTION}")
set(CPACK_PACKAGE_HOMEPAGE_URL "${PROJECT_HOMEPAGE_URL}")
set(CPACK_PACKAGE_CONTACT "${CANAWESOME_TEAM}")
set(CPACK_PACKAGE_INSTALL_DIRECTORY "CanAwesome")
set(CPACK_RESOURCE_FILE_LICENSE "${PROJECT_SOURCE_DIR}/LICENSE")
set(CPACK_STRIP_FILES ON)

configure_file("${PROJECT_SOURCE_DIR}/cmake/CPackProjectConfig.cmake.in"
               "${PROJECT_BINARY_DIR}/CPackProjectConfig.cmake" @ONLY)
set(CPACK_PROJECT_CONFIG_FILE "${PROJECT_BINARY_DIR}/CPackProjectConfig.cmake")

if(WIN32)
    set(CPACK_GENERATOR "NSIS;ZIP")

    # Fixed uninstall registry key: never changes. It is how upgrades and winget (ProductCode) find the app.
    # CPack's default includes the version, which would make every release a separate install.
    set(CPACK_PACKAGE_INSTALL_REGISTRY_KEY "CanAwesome")
    set(CPACK_NSIS_PACKAGE_NAME "CanAwesome")
    set(CPACK_NSIS_DISPLAY_NAME "CanAwesome")
    set(CPACK_NSIS_INSTALL_ROOT "$PROGRAMFILES64")
    set(CPACK_NSIS_ENABLE_UNINSTALL_BEFORE_INSTALL ON)
    set(CPACK_NSIS_IGNORE_LICENSE_PAGE ON)   # GPL needs no click-through acceptance
    set(CPACK_NSIS_MODIFY_PATH OFF)
    set(CPACK_NSIS_EXECUTABLES_DIRECTORY "bin")
    set(CPACK_PACKAGE_EXECUTABLES "canawesome" "CanAwesome")
    set(CPACK_NSIS_INSTALLED_ICON_NAME "bin\\\\canawesome.exe")
    set(CPACK_NSIS_MUI_FINISHPAGE_RUN "canawesome.exe")
    set(CPACK_NSIS_URL_INFO_ABOUT "${PROJECT_HOMEPAGE_URL}")
    set(CPACK_NSIS_HELP_LINK "${PROJECT_HOMEPAGE_URL}/issues")
    set(CPACK_NSIS_CONTACT "${CANAWESOME_TEAM}")
    set(CPACK_NSIS_COMPRESSOR "/SOLID lzma")
    # The setup and uninstall programs carry the app icon too (scripts/make-icon.py draws it).
    set(CPACK_NSIS_MUI_ICON "${PROJECT_SOURCE_DIR}/src/app/icon/canawesome.ico")
    set(CPACK_NSIS_MUI_UNIICON "${PROJECT_SOURCE_DIR}/src/app/icon/canawesome.ico")

    # Portable ZIP: portable.txt and the top-level CanAwesome.exe launcher (cmake/PortableZip.cmake).
    if(TARGET canawesome-launcher)
        set(CPACK_CANAWESOME_LAUNCHER_INFO "${PROJECT_BINARY_DIR}/CPackLauncher.cmake")
        file(GENERATE OUTPUT "${CPACK_CANAWESOME_LAUNCHER_INFO}"
             CONTENT "set(CANAWESOME_LAUNCHER \"$<TARGET_FILE:canawesome-launcher>\")\n")
        set(CPACK_PRE_BUILD_SCRIPTS "${PROJECT_SOURCE_DIR}/cmake/PortableZip.cmake")
    endif()
else()
    set(CPACK_GENERATOR "TGZ;DEB")
    set(CPACK_DEBIAN_PACKAGE_MAINTAINER "${CANAWESOME_TEAM}")
    set(CPACK_DEBIAN_PACKAGE_SECTION "video")
    set(CPACK_DEBIAN_PACKAGE_SHLIBDEPS ON)
endif()

include(CPack)
