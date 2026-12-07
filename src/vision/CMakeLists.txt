# SPDX-FileCopyrightText: 2026 Entergalactic LC
# SPDX-License-Identifier: GPL-3.0-or-later
# vision: finding faces in video (ONNX Runtime and YuNet, both MIT), for face effects. Qt-free. Without
# AWESOMECAM_WITH_ONNX it builds a stub that says face finding is not in this build.
add_library(awesomecam_vision STATIC src/Faces.cpp src/Depth.cpp src/Frames.hpp)
add_library(AwesomeCam::vision ALIAS awesomecam_vision)
target_include_directories(awesomecam_vision PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/include")
target_link_libraries(awesomecam_vision PUBLIC AwesomeCam::core AwesomeCam::media)
awesomecam_set_warnings(awesomecam_vision)

if(AWESOMECAM_WITH_ONNX)
    awesomecam_setup_onnx()
    set(AWESOMECAM_ONNX_RUNTIME_FILES ${AWESOMECAM_ONNX_RUNTIME_FILES} CACHE INTERNAL "")
    set(AWESOMECAM_YUNET_MODEL ${AWESOMECAM_YUNET_MODEL} CACHE INTERNAL "")
    target_link_libraries(awesomecam_vision PRIVATE awesomecam_onnxruntime)
    target_compile_definitions(awesomecam_vision PRIVATE AWESOMECAM_HAVE_ONNX)
    install(FILES ${AWESOMECAM_ONNX_RUNTIME_FILES} DESTINATION ${CMAKE_INSTALL_BINDIR})
    install(FILES ${AWESOMECAM_YUNET_MODEL} DESTINATION ${CMAKE_INSTALL_BINDIR}/models)
    install(FILES "${AWESOMECAM_ONNX_NOTICES}" DESTINATION ${CMAKE_INSTALL_DOCDIR} RENAME onnxruntime-ThirdPartyNotices.txt)
endif()
