# SPDX-FileCopyrightText: 2026 Entergalactic LC
# SPDX-License-Identifier: GPL-3.0-or-later
# vision: finding faces in video (ONNX Runtime and YuNet, both MIT), for face effects. Qt-free. Without
# CANAWESOME_WITH_ONNX it builds a stub that says face finding is not in this build.
add_library(canawesome_vision STATIC src/Faces.cpp src/Depth.cpp src/Frames.hpp)
add_library(CanAwesome::vision ALIAS canawesome_vision)
target_include_directories(canawesome_vision PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/include")
target_link_libraries(canawesome_vision PUBLIC CanAwesome::core CanAwesome::media)
canawesome_set_warnings(canawesome_vision)

if(CANAWESOME_WITH_ONNX)
    canawesome_setup_onnx()
    set(CANAWESOME_ONNX_RUNTIME_FILES ${CANAWESOME_ONNX_RUNTIME_FILES} CACHE INTERNAL "")
    set(CANAWESOME_YUNET_MODEL ${CANAWESOME_YUNET_MODEL} CACHE INTERNAL "")
    target_link_libraries(canawesome_vision PRIVATE canawesome_onnxruntime)
    target_compile_definitions(canawesome_vision PRIVATE CANAWESOME_HAVE_ONNX)
    install(FILES ${CANAWESOME_ONNX_RUNTIME_FILES} DESTINATION ${CMAKE_INSTALL_BINDIR})
    install(FILES ${CANAWESOME_YUNET_MODEL} DESTINATION ${CMAKE_INSTALL_BINDIR}/models)
    install(FILES "${CANAWESOME_ONNX_NOTICES}" DESTINATION ${CMAKE_INSTALL_DOCDIR} RENAME onnxruntime-ThirdPartyNotices.txt)
endif()
