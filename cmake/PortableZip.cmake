# SPDX-FileCopyrightText: 2026 Entergalactic LC
# SPDX-License-Identifier: GPL-3.0-or-later
# CPack pre-build script (CPACK_PRE_BUILD_SCRIPTS). Runs once per generator on the staged files; only the
# Windows ZIP changes: it gains portable.txt (settings stay in the folder) and CanAwesome.exe at the top.
if(CPACK_GENERATOR STREQUAL "ZIP")
    set(_root "${CPACK_TEMPORARY_INSTALL_DIRECTORY}")
    file(WRITE "${_root}/portable.txt"
"This file turns on portable mode.

While it sits here, CanAwesome keeps its settings and caches in the data folder beside it, so the whole
folder can live on a USB stick and leaves nothing in the registry. Recordings still go to the folder you
choose on the Record tab.

Delete this file to keep settings in your Windows user profile instead.
")
    include("${CPACK_CANAWESOME_LAUNCHER_INFO}")
    file(COPY_FILE "${CANAWESOME_LAUNCHER}" "${_root}/CanAwesome.exe" ONLY_IF_DIFFERENT)
endif()
