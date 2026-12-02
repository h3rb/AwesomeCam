# SPDX-FileCopyrightText: 2026 Entergalactic LC
# SPDX-License-Identifier: GPL-3.0-or-later
add_executable(camawesome-cli main.cpp)
target_link_libraries(camawesome-cli PRIVATE CamAwesome::core)
camawesome_set_warnings(camawesome-cli)
install(TARGETS camawesome-cli RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
