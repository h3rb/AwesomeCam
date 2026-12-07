# SPDX-FileCopyrightText: 2026 Entergalactic LC
# SPDX-License-Identifier: GPL-3.0-or-later
# vision: finding faces in video (ONNX Runtime and YuNet, both MIT), for face effects. Qt-free. Without
# CAMAWESOME_WITH_ONNX it builds a stub that says face finding is not in this build.
add_library(camawesome_vision STATIC src/Faces.cpp src/Depth.cpp src/Frames.hpp)
add_library(CamAwesome::vision ALIAS camawesome_vision)
target_include_directories(camawesome_vision PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/include")
target_link_libraries(camawesome_vision PUBLIC CamAwesome::core CamAwesome::media)
camawesome_set_warnings(camawesome_vision)

if(CAMAWESOME_WITH_ONNX)
    camawesome_setup_onnx()
    set(CAMAWESOME_ONNX_RUNTIME_FILES ${CAMAWESOME_ONNX_RUNTIME_FILES} CACHE INTERNAL "")
    set(CAMAWESOME_YUNET_MODEL ${CAMAWESOME_YUNET_MODEL} CACHE INTERNAL "")
    target_link_libraries(camawesome_vision PRIVATE camawesome_onnxruntime)
    target_compile_definitions(camawesome_vision PRIVATE CAMAWESOME_HAVE_ONNX)
    install(FILES ${CAMAWESOME_ONNX_RUNTIME_FILES} DESTINATION ${CMAKE_INSTALL_BINDIR})
    install(FILES ${CAMAWESOME_YUNET_MODEL} DESTINATION ${CMAKE_INSTALL_BINDIR}/models)
    install(FILES "${CAMAWESOME_ONNX_NOTICES}" DESTINATION ${CMAKE_INSTALL_DOCDIR} RENAME onnxruntime-ThirdPartyNotices.txt)
endif()
