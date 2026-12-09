# SPDX-FileCopyrightText: 2026 Entergalactic LC
# SPDX-License-Identifier: GPL-3.0-or-later
qt_add_executable(awesomecam WIN32 MACOSX_BUNDLE main.cpp CrashReports.cpp CrashReports.hpp FolderMerge.hpp PortableMode.cpp PortableMode.hpp PreviewBench.cpp PreviewBench.hpp)

if(WIN32)
    configure_file(awesomecam.rc.in "${CMAKE_CURRENT_BINARY_DIR}/awesomecam.rc" @ONLY)
    target_sources(awesomecam PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/awesomecam.rc")
endif()

# Pictures for the timeline strip (image://thumbnails).
target_sources(awesomecam PRIVATE Thumbnails.cpp Thumbnails.hpp)

# Ui.qml: preferences and icon paths every page shares.
set_source_files_properties(qml/Ui.qml PROPERTIES QT_QML_SINGLETON_TYPE TRUE)

qt_add_qml_module(awesomecam
    URI AwesomeCam
    VERSION 1.0
    QML_FILES qml/Main.qml qml/AboutDialog.qml qml/ShortcutsDialog.qml qml/RecorderPage.qml qml/RegionPicker.qml qml/RecordMarks.qml qml/Countdown.qml qml/TimelineStrip.qml qml/Ui.qml qml/FilterInspector.qml qml/FilterSlider.qml qml/Sidebar.qml qml/PaletteDrag.qml qml/TemplateEditor.qml qml/ModifierInspector.qml qml/PluginDialog.qml
    SOURCES GlobalShortcut.cpp GlobalShortcut.hpp RecordTray.cpp RecordTray.hpp PreviewItem.cpp PreviewItem.hpp ProjectController.cpp ProjectController.hpp ProjectModifiers.cpp StripTest.cpp StripTest.hpp SidebarTest.cpp SidebarTest.hpp AgentServer.cpp AgentServer.hpp ExportController.cpp ExportController.hpp PluginPackage.cpp PluginPackage.hpp PluginStore.cpp PluginStore.hpp TaskbarProgress.cpp TaskbarProgress.hpp RecorderController.cpp RecorderController.hpp Waveforms.cpp Waveforms.hpp Transcription.cpp Transcription.hpp SpeechModels.cpp SpeechModels.hpp UserShaders.cpp UserShaders.hpp ShaderHighlighter.cpp ShaderHighlighter.hpp ScreenMarks.cpp ScreenMarks.hpp MarksTest.cpp MarksTest.hpp)

target_link_libraries(awesomecam PRIVATE AwesomeCam::core AwesomeCam::media AwesomeCam::render AwesomeCam::recorder AwesomeCam::transcribe AwesomeCam::vision
    Qt6::Core Qt6::CorePrivate Qt6::Gui Qt6::Network Qt6::Widgets Qt6::Qml Qt6::Quick Qt6::QuickControls2)
awesomecam_set_warnings(awesomecam)
target_sources(awesomecam PRIVATE WindowPlacement.hpp)
if(WIN32)
    # MiniDumpWriteDump, for crash reports.
    target_link_libraries(awesomecam PRIVATE Dbghelp)
    # DwmGetWindowAttribute, for the outline round a window to record.
    target_link_libraries(awesomecam PRIVATE Dwmapi)
elseif(CMAKE_SYSTEM_NAME STREQUAL "Linux")
    # Global shortcuts through the desktop's GlobalShortcuts portal, over D-Bus.
    find_package(Qt6 REQUIRED COMPONENTS DBus)
    target_sources(awesomecam PRIVATE PortalShortcuts.cpp PortalShortcuts.hpp)
    target_link_libraries(awesomecam PRIVATE Qt6::DBus)
    target_compile_definitions(awesomecam PRIVATE AWESOMECAM_PORTAL_SHORTCUTS)
endif()

# The app icon for the window (qrc:/icon/...). awesomecam.rc.in puts it in the executable too, for Explorer, the
# Start menu and the taskbar. scripts/make-icon.py draws it.
qt_add_resources(awesomecam "icon" PREFIX "/icon" BASE "icon" FILES icon/awesomecam-256.png)

# The toolbar and inspector icons (qrc:/icons/<name>.svg): one colour, which the style tints to the text's.
file(GLOB awesomecam_icons CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/icons/*.svg")
qt_add_resources(awesomecam "icons" PREFIX "/icons" BASE "icons" FILES ${awesomecam_icons})

# The license, notices and third-party license texts, for the About dialog (qrc:/notices/...).
qt_add_resources(awesomecam "notices"
    PREFIX "/notices"
    BASE "${PROJECT_SOURCE_DIR}"
    FILES "${PROJECT_SOURCE_DIR}/LICENSE" "${PROJECT_SOURCE_DIR}/NOTICE.md" "${PROJECT_SOURCE_DIR}/THIRD_PARTY_NOTICES.md"
          "${PROJECT_SOURCE_DIR}/licenses/LGPL-3.0.txt" "${PROJECT_SOURCE_DIR}/licenses/MIT-quickjs-ng.txt"
          "${PROJECT_SOURCE_DIR}/licenses/MIT-whisper.cpp.txt" "${PROJECT_SOURCE_DIR}/licenses/MIT-nlohmann-json.txt"
          "${PROJECT_SOURCE_DIR}/licenses/MIT-onnxruntime.txt" "${PROJECT_SOURCE_DIR}/licenses/MIT-yunet.txt")
# qmlcachegen's C++ for RegionPicker.qml trips C4702 (unreachable code) inside Qt's templates.
if(MSVC)
    target_compile_options(awesomecam PRIVATE /wd4702)
endif()

install(TARGETS awesomecam
    BUNDLE  DESTINATION .
    RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})

# FFmpeg is linked as shared libraries (LGPL): run with its DLLs next to the executable.
awesomecam_copy_ffmpeg_dlls(awesomecam)
awesomecam_copy_onnx(awesomecam)

# Built-in plugins load from plugins/ next to the executable.
add_custom_command(TARGET awesomecam POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory "${AWESOMECAM_BUILTIN_PLUGINS}" "$<TARGET_FILE_DIR:awesomecam>/plugins")

# Deploys Qt shared libraries and QML imports next to the app (windeployqt on Windows).
# Dynamic linking is an LGPLv3 requirement: never switch Qt to static.
# Leaves out Microsoft's shader compilers (d3dcompiler_47.dll ships with Windows; dxcompiler.dll and dxil.dll are
# for Direct3D 12, which AwesomeCam doesn't use) and Mesa's software OpenGL: none is needed, and none is in
# THIRD_PARTY_NOTICES.md.
qt_generate_deploy_qml_app_script(
    TARGET awesomecam
    OUTPUT_SCRIPT deploy_script
    NO_UNSUPPORTED_PLATFORM_ERROR
    DEPLOY_TOOL_OPTIONS --no-system-d3d-compiler --no-system-dxc-compiler --no-opengl-sw)
install(SCRIPT ${deploy_script})

# So the built app runs by double-click from the build folder too, not only from an install: copy Qt's DLLs,
# plugins and QML imports next to it after each build (windeployqt skips files that are already current).
option(AWESOMECAM_DEPLOY_QT_IN_BUILD "Copy Qt's runtime next to the app after building (Windows)" ON)
if(WIN32 AND AWESOMECAM_DEPLOY_QT_IN_BUILD AND TARGET Qt6::windeployqt)
    add_custom_command(TARGET awesomecam POST_BUILD
        COMMAND Qt6::windeployqt --no-translations --no-compiler-runtime --no-system-d3d-compiler --no-system-dxc-compiler --no-opengl-sw
                --qmldir "${CMAKE_CURRENT_SOURCE_DIR}/qml" "$<TARGET_FILE:awesomecam>"
        COMMENT "Copying Qt's runtime next to awesomecam.exe"
        VERBATIM)
endif()
